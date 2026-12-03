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
#include "tf_bomb_vis.h"
#include "tf_map_reset.h"
#include "entities/armoury_entity.h"
#include <math.h>
#include <string.h>

extern DLL_GLOBAL BOOL g_fGameOver;
extern void respawn( CBaseEntity *pClient, BOOL fCopyCorpse );

using tf_teams::Team;

static CTeamModeBase *g_activeTeamMode = nullptr;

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
	g_activeTeamMode = this;
}

CTeamModeBase::~CTeamModeBase()
{
	if( g_activeTeamMode == this )
		g_activeTeamMode = nullptr;
}

CTeamModeBase *CTeamModeBase::Active( void )
{
	return g_activeTeamMode;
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
#ifdef TF_DEV_TESTS
	DevPump();	// also in the intermission after the match end
#endif
	if( !g_fGameOver )
		RoundThink();	// P15f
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

void CTeamModeBase::SendMission( CBasePlayer *to, tf_mission_result::Result r )
{
	MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFMission, NULL, to ? to->edict() : NULL );
		WRITE_BYTE( (int)r );
	MESSAGE_END();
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

void CTeamModeBase::SendRound( CBasePlayer *to )
{
	const float now = gpGlobals->time;
	float left = 0.0f;
	if( m_phase == Phase::Freeze || m_phase == Phase::Ended )
		left = m_phaseEnd - now;
	else if( m_phase == Phase::Live )
		left = m_liveEnd - now;
	left = left < 0.0f ? 0.0f : ( left > 32000.0f ? 32000.0f : left );
	MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFRound, NULL, to ? to->edict() : NULL );
		WRITE_BYTE( (int)m_phase );
		WRITE_SHORT( (int)ceilf( left - 0.01f ));	// 150.00002 must not read as 151
		WRITE_BYTE( m_round > 255 ? 255 : m_round );
		WRITE_BYTE( (int)m_winner );
		WRITE_BYTE( m_score[(int)Team::Rebel] > 255 ? 255 : m_score[(int)Team::Rebel] );
		WRITE_BYTE( m_score[(int)Team::SpecialForce] > 255 ? 255 : m_score[(int)Team::SpecialForce] );
		WRITE_BYTE( KillLimitByte() > 255 ? 255 : KillLimitByte() );	// P15s
	MESSAGE_END();
}

// R3: the map back to a fresh round (Q-F5): the dropped weapons and the C4 on the floor go, the armouries come back, the corpses are hidden
void CTeamModeBase::CleanUpMapCommon( int &boxes, int &armouries, int &bodies )
{
	boxes = armouries = bodies = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
	{
		static_cast<CWeaponBox *>( e )->Kill();
		boxes++;
	}
	e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weapon_c4" )) != nullptr )
	{
		if( e->pev->movetype == MOVETYPE_FOLLOW || ( e->pev->flags & FL_KILLME ))
			continue;	// carried (stripped from the carrier later), or already going
		UTIL_Remove( e );
		boxes++;
	}
	e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "armoury_entity" )) != nullptr )
		if( static_cast<CArmoury *>( e )->ResetForRound())
			armouries++;
	e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "bodyque" )) != nullptr )
	{
		e->pev->effects |= EF_NODRAW;	// the corpses of the last round
		bodies++;
	}
	tf_bomb_vis::Reset();

	// P15j: Counter-Strike CleanUpMap: breakables, doors, trains and buttons back at their start, gibs and grenades gone, decals and temporary entities cleared on the clients
	const tf_map_reset::Result mr = tf_map_reset::RestoreAll();
	int breakableTotal = 0;
	const int breakableLive = tf_map_reset::CountLive( breakableTotal, "func_breakable" );
	MESSAGE_BEGIN( MSG_ALL, gmsgTFMapReset );
	MESSAGE_END();
	ALERT( at_console, "TFMAPRESET records=%d restored=%d skipped=%d debris=%d breakables=%d/%d\n", mr.records, mr.restored, mr.skipped, mr.debris, breakableLive, breakableTotal );
}

// the dead (and, in team deathmatch, the living) get the USP loadout of every spawn (Q-F3)
void CTeamModeBase::RespawnDead( CBasePlayer *p )
{
	p->RemoveAllItems( FALSE );	// a body that was not packed yet keeps nothing
	respawn( p, FALSE );
	p->pev->nextthink = -1;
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

#ifdef TF_DEV_TESTS
void CTeamModeBase::DevEndRound( void )
{
	if( m_phase != Phase::Live && m_phase != Phase::Freeze )
		return;
	EndRoundDev();
}

void CTeamModeBase::DevSetClock( float seconds )
{
	if( m_phase != Phase::Live )
		return;
	m_liveEnd = gpGlobals->time + ( seconds < 0.0f ? 0.0f : seconds );
	SendRound( nullptr );
}

void CTeamModeBase::DevPump( void )
{
	while( m_stepHead < m_nSteps )
	{
		const DevStep &s = m_steps[m_stepHead];
		if( m_round > s.round || ( m_round == s.round && (int)m_phase > (int)s.phase ))
		{
			ALERT( at_console, "TFROUND dev step missed round=%d cmd=%s\n", s.round, s.cmd );
			m_stepHead++;
			continue;
		}
		if( m_round != s.round || m_phase != s.phase )
			break;
		if( gpGlobals->time < ( s.phase == Phase::Ended ? m_endStart : ( s.phase == Phase::Freeze ? m_freezeStart : m_liveStart )) + s.delay )
			break;
		m_stepHead++;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( s.target == 2 ? 2 : 1 );
		ALERT( at_console, "TFROUND dev step round=%d %s +%.1f %s: %s t=%.1f\n", s.round, s.phase == Phase::Ended ? "ended" : ( s.phase == Phase::Freeze ? "freeze" : "live" ), s.delay, s.target == 2 ? "p2" : ( s.target ? "host" : "server" ), s.cmd, gpGlobals->time );
		if( s.target )
		{
			if( p && p->IsPlayer())
				g_engfuncs.pfnClientCommand( p->edict(), UTIL_VarArgs( "%s\n", s.cmd ));
		}
		else
			SERVER_COMMAND( UTIL_VarArgs( "%s\n", s.cmd ));
	}
}

bool CTeamModeBase::DevAddStep( int round, Phase phase, float delay, int target, const char *cmd )
{
	if( m_nSteps >= 64 || !cmd )
		return false;
	DevStep &s = m_steps[m_nSteps++];
	s.round = round;
	s.phase = phase;
	s.delay = delay;
	s.target = target;
	strncpy( s.cmd, cmd, sizeof( s.cmd ) - 1 );
	s.cmd[sizeof( s.cmd ) - 1] = 0;
	return true;
}
#endif
