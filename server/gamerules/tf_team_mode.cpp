/*
tf_team_mode.cpp - Tactical Force P15s: the team machinery shared by bomb defuse and team deathmatch (see tf_team_mode.h)
The code moved here unchanged from CBombDefuseMode (P15c, P15f, P15h, P15j); bomb defuse behaviour and its log lines stay as they were.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "user_messages.h"
#include "tf_team_mode.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_bomb.h"
#include <math.h>
#include <string.h>

using tf_teams::Team;

namespace tf_team_mode
{
const char *LogName( Team t )
{
	return t == Team::Rebel ? "rebel" : ( t == Team::SpecialForce ? "sf" : "none" );
}

Team TeamOf( CBaseEntity *e )
{
	if( e && e->IsPlayer() )
		return ((CBasePlayer *)e)->m_tfTeam;
	return Team::Unassigned;
}
}

CTeamModeBase::CTeamModeBase()
{
}

CTeamModeBase::~CTeamModeBase()
{
}

int CTeamModeBase::GetTeamIndex( const char *teamName )
{
	const Team t = tf_teams::FromDisplayName( teamName );
	return t == Team::Unassigned ? -1 : (int)t - 1;
}

const char *CTeamModeBase::PlayerModelKey( CBasePlayer *pl ) const
{
	return ( pl && pl->m_tfTeam == Team::SpecialForce && tf_mode::SpecialForceModelInstalled()) ? tf_teams::ModelKey( Team::SpecialForce ) : nullptr;
}

const char *CTeamModeBase::PlayerModelPath( CBasePlayer *pl ) const
{
	return ( pl && pl->m_tfTeam == Team::SpecialForce && tf_mode::SpecialForceModelInstalled()) ? tf_teams::ModelPath( Team::SpecialForce ) : nullptr;
}

void CTeamModeBase::AssignTeam( CBasePlayer *pl )
{
	if( !pl || pl->m_tfTeam != Team::Unassigned )
		return;
	int counts[3] = { 0, 0, 0 };
	CountTeams( pl, counts );
	ApplyTeam( pl, tf_teams::AutoAssign( counts[1], counts[2] ), "auto", false );
	if( pl->entindex() > 0 && pl->entindex() < 33 )
		m_joined[pl->entindex()] = true;	// P15f: a late joiner is looked at in the next Think
}

bool CTeamModeBase::ClientCommand( CBasePlayer *pl, const char *cmd )
{
	if( !pl || !cmd || Q_stricmp( cmd, "jointeam" ))
		return false;
	Team want = Team::Unassigned;
	bool autoPick = false;
	if( !tf_teams::FromJoinArg( CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : nullptr, want, autoPick ))
	{
		ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: use 0 (auto), 1 (Rebel) or 2 (Special Force)\n" );
		return true;
	}
	return RequestTeam( pl, autoPick ? 0 : (int)want, "command" );
}

// P15o: the body of jointeam, shared with the bots (arg 0 auto, 1 Rebel, 2 Special Force; the Team enum values). A "bot" request is silent.
bool CTeamModeBase::RequestTeam( CBasePlayer *pl, int arg, const char *why )
{
	if( !pl )
		return false;
	const bool quiet = why && !strcmp( why, "bot" );
	Team want = arg == 1 ? Team::Rebel : ( arg == 2 ? Team::SpecialForce : Team::Unassigned );
	if( arg == 0 || want == Team::Unassigned )
	{
		int counts[3] = { 0, 0, 0 };
		CountTeams( pl, counts );
		want = tf_teams::AutoAssign( counts[1], counts[2] );
	}
	if( want == pl->m_tfTeam )
	{
		if( !quiet )
			ClientPrint( pl->pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "jointeam: already on %s\n", tf_teams::DisplayName( want )));
		return true;
	}
	const bool first = pl->m_tfTeam == Team::Unassigned;
	const bool alive = pl->IsAlive();
	const float frags = pl->pev->frags;
	const int deaths = pl->m_iDeaths;
	if( alive )
	{
		pl->pev->health = 0;
		pl->Killed( pl->pev, GIB_NEVER );
		pl->pev->frags = frags;		// a team change is not a suicide: no frag or death change
		pl->m_iDeaths = deaths;
	}
	ApplyTeam( pl, want, why ? why : "command", alive );
	if( first && !alive && pl->entindex() > 0 && pl->entindex() < 33 )
		m_joined[pl->entindex()] = true;	// like AssignTeam: a late joiner is looked at in the next Think
	return true;
}

void CTeamModeBase::InitHUD( CBasePlayer *pl )
{
	ITfGameMode::InitHUD( pl );
	SendAllTeamInfo( pl );
	SendTeamInfo( pl, nullptr );
	SendModeState( pl );
	SendRound( pl );	// P15f: the phase, the clock and the team wins (P15s: the team kills)
}

void CTeamModeBase::Think()
{
	CMatchModeBase::Think();	// the dev pump and RoundThink
	if( gpGlobals->time < m_nextTeamInfo )
		return;
	m_nextTeamInfo = gpGlobals->time + 3.0f;	// a client that did not know a name yet when TeamInfo arrived gets it again
	SendAllTeamInfo( nullptr );
}

void CTeamModeBase::ClientDisconnected( CBasePlayer *pl )
{
	if( !pl )
		return;
	if( pl->entindex() > 0 && pl->entindex() < 33 )
		m_joined[pl->entindex()] = false;
	pl->m_tfTeam = Team::Unassigned;
	pl->m_szTeamName[0] = 0;
	pl->pev->team = 0;
}

bool CTeamModeBase::GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot )
{
	if( !pl || pl->m_tfTeam == Team::Unassigned )
		return false;
	const Team team = pl->m_tfTeam;
	const Team other = team == Team::Rebel ? Team::SpecialForce : Team::Rebel;
	spot = PickSpot( pl, team, tf_teams::SpawnClass( team ));
	if( !spot )
	{
		spot = PickSpot( pl, team, tf_teams::SpawnClass( other ));
		if( spot && !m_fallbackLogged[(int)team] )
		{
			m_fallbackLogged[(int)team] = true;
			ALERT( at_console, "TFTEAM spawn fallback team=%s class=%s\n", tf_team_mode::LogName( team ), tf_teams::SpawnClass( other ));
		}
	}
	if( spot )
		ALERT( at_aiconsole, "TFTEAM spawn player=%d team=%s class=%s origin=(%.0f %.0f %.0f)\n", pl->entindex(), tf_team_mode::LogName( team ), STRING( spot->pev->classname ),
			spot->GetAbsOrigin().x, spot->GetAbsOrigin().y, spot->GetAbsOrigin().z );
	return spot != nullptr;
}

int CTeamModeBase::PlayerRelationship( CBaseEntity *pl, CBaseEntity *target, int defaultAnswer )
{
	if( !pl || !target || !pl->IsPlayer() || !target->IsPlayer() )
		return defaultAnswer;
	return tf_teams::SameTeam( tf_team_mode::TeamOf( pl ), tf_team_mode::TeamOf( target )) ? GR_TEAMMATE : GR_NOTTEAMMATE;
}

bool CTeamModeBase::FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer )
{
	if( !defaultAnswer || !attacker || !attacker->IsPlayer() || TeamDamageExempt())
		return defaultAnswer;	// world, falls, trigger_hurt, NPCs and the bomb blast (CS: it hurts everyone) are not team damage
	const bool can = tf_teams::CanDamage( tf_team_mode::TeamOf( attacker ), pl ? pl->m_tfTeam : Team::Unassigned, mp_friendlyfire_cvar.value != 0.0f, attacker == pl );
	if( !can )
		ALERT( at_aiconsole, "TFTEAM damage blocked attacker=%d victim=%d (teammates, mp_friendlyfire 0)\n", attacker->entindex(), pl ? pl->entindex() : 0 );
	return can;
}

int CTeamModeBase::PlayersOnTeams( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->m_tfTeam != Team::Unassigned )
			n++;
	}
	return n;
}

// P15h M1: the mission-result image, decided per player as the human's TFM_MissionMessage plugin did: the winning team sees success, the losing team failed (dead
// players included: the team decides, not the life), a player on no team nothing, bots nothing. A draw shows no image (the plugin's ROUND_DRAW file does not exist).
void CTeamModeBase::SendMissionResults( int round, Winner w )
{
	if( w != Winner::Rebel && w != Winner::SpecialForce )
		return;
	int success = 0, failed = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || ( p->pev->flags & FL_FAKECLIENT ))
			continue;
		const tf_mission_result::Result r = tf_mission_result::ResultFor( (int)p->m_tfTeam, (int)w );
		if( r == tf_mission_result::Result::None )
			continue;
		SendMission( p, r );
		( r == tf_mission_result::Result::Success ? success : failed )++;
	}
	ALERT( at_console, "TFMISSION round=%d winner=%s success=%d failed=%d\n", round, tf_round_rules::WinnerName( w ), success, failed );
}

void CTeamModeBase::RoundBytes( int &b5, int &b6, int &b7 ) const
{
	b5 = m_score[(int)Team::Rebel];
	b6 = m_score[(int)Team::SpecialForce];
	b7 = KillLimitByte();	// P15s
}

// the players on each team, `except` not counted (it is being assigned)
void CTeamModeBase::CountTeams( CBasePlayer *except, int counts[3] )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || p == except || !p->IsPlayer() )
			continue;
		const int t = (int)p->m_tfTeam;
		if( t >= 1 && t <= 2 )
			counts[t]++;
	}
}

// a free spot of the class, round-robin; null when the map has none. When every spot is occupied the next one is taken and the occupant killed (the classic telefrag rule)
CBaseEntity *CTeamModeBase::PickSpot( CBasePlayer *pl, Team team, const char *cls )
{
	if( !cls )
		return nullptr;
	CBaseEntity *spots[64];
	int n = 0;
	CBaseEntity *e = nullptr;
	while( n < 64 && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
	{
		if( e->GetAbsOrigin() == g_vecZero )
			continue;
		spots[n++] = e;
	}
	if( n == 0 )
		return nullptr;
	const int start = m_cursor[(int)team] % n;
	for( int k = 0; k < n; k++ )
	{
		CBaseEntity *s = spots[( start + k ) % n];
		if( IsSpawnPointValid( pl, s ))
		{
			m_cursor[(int)team] = ( start + k + 1 ) % n;
			return s;
		}
	}
	CBaseEntity *s = spots[start];
	m_cursor[(int)team] = ( start + 1 ) % n;
	CBaseEntity *ent = nullptr;
	while(( ent = UTIL_FindEntityInSphere( ent, s->GetAbsOrigin(), 128 )) != nullptr )
		if( ent->IsPlayer() && ent != pl )
			ent->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 300, DMG_GENERIC );
	return s;
}

void CTeamModeBase::ApplyTeam( CBasePlayer *pl, Team team, const char *reason, bool killed )
{
	const Team from = pl->m_tfTeam;
	pl->m_tfTeam = team;
	strncpy( pl->m_szTeamName, tf_teams::DisplayName( team ), TEAM_NAME_LENGTH - 1 );
	pl->m_szTeamName[TEAM_NAME_LENGTH - 1] = 0;
	pl->pev->team = (int)team;
	if( from == Team::Unassigned )
		ALERT( at_console, "TFTEAM join player=%d team=%s reason=%s\n", pl->entindex(), tf_team_mode::LogName( team ), reason );
	else
		ALERT( at_console, "TFTEAM change player=%d from=%s to=%s reason=%s killed=%d\n", pl->entindex(), tf_team_mode::LogName( from ), tf_team_mode::LogName( team ), reason, killed ? 1 : 0 );
	SendTeamInfo( pl, nullptr );
	MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
		WRITE_BYTE( pl->entindex() );
		WRITE_SHORT( (int)pl->pev->frags );
		WRITE_SHORT( pl->m_iDeaths );
		WRITE_SHORT( 0 );
		WRITE_SHORT( GetTeamIndex( pl->m_szTeamName ) + 1 );
	MESSAGE_END();
}

// TeamInfo( index, name ) of one player: to `to` only, or to everybody when `to` is null
void CTeamModeBase::SendTeamInfo( CBasePlayer *p, CBasePlayer *to )
{
	if( !p )
		return;
	MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTeamInfo, NULL, to ? to->edict() : NULL );
		WRITE_BYTE( p->entindex() );
		WRITE_STRING( p->m_szTeamName );
	MESSAGE_END();
}

// every assigned player's TeamInfo, to `to` (a new client), or to everybody when `to` is null
void CTeamModeBase::SendAllTeamInfo( CBasePlayer *to )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->m_tfTeam != Team::Unassigned )
			SendTeamInfo( p, to );
	}
}
