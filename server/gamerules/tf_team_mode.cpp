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
#include "tf_spawn_pick.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_bomb.h"
#include "tf_team_choice.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_chat_server.h"
#include "tf_team_vote_server.h"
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

#ifdef TF_DEV_TESTS
static cvar_t tf_dev_team_change = { "tf_dev_team_change", "0", FCVAR_SERVER };	// P15ca.16, test build only: 1 lets a human change team with jointeam again
static int g_refusedJoins = 0;	// jointeam refusals since the map started (tf_test_teamchoice)
#endif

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
	// P15ca.16: a human's chosen team (the hidden user-info key _tfteam, set by Create server / Join server); Auto, no key or a bot: today's balance
	const bool human = !FBitSet( pl->pev->flags, FL_FAKECLIENT );
	const char *raw = human ? g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pl->edict()), tf_team_choice::kUserInfoKey ) : nullptr;
	const tf_team_choice::Choice pref = tf_team_choice::FromUserInfo( raw );
	Team team = tf_teams::AutoAssign( counts[1], counts[2] );
	const char *why = "auto";
	// P15cn.2: a human who took part in the end-of-match vote gets the team decided for him (voted map only; a late joiner or a new player has none and is placed as today)
	tf_team_vote::Why voteWhy = tf_team_vote::Why::Voted;
	Team planned = Team::Unassigned;
	const bool fromVote = human && tf_team_vote_server::PlannedTeam( pl, planned, voteWhy );
	if( fromVote ) { team = planned; why = tf_team_vote::AssignWhy( voteWhy ); }
	else if( pref == tf_team_choice::Choice::Rebel ) { team = Team::Rebel; why = "choice"; }
	else if( pref == tf_team_choice::Choice::SpecialForce ) { team = Team::SpecialForce; why = "choice"; }
	ALERT( at_console, "TFTEAM assign player=%d team=%s why=%s pref=%s\n", pl->entindex(), tf_team_mode::LogName( team ), why, human && raw && raw[0] ? ( pref == tf_team_choice::Choice::Auto ? "0" : tf_team_choice::UserInfoValue( pref )) : "none" );
	ApplyTeam( pl, team, why, false );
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
	// P15ca.16: no team change in game for a human who has a team (a future task allows it); a human who never spawned yet may still pick one
	bool dev = false;
#ifdef TF_DEV_TESTS
	dev = tf_dev_team_change.value != 0.0f;
#endif
	if( !tf_team_choice::JoinTeamAllowed( FBitSet( pl->pev->flags, FL_FAKECLIENT ) != 0, pl->m_tfTeam != Team::Unassigned, dev ))
	{
		ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: changing team is not allowed\n" );
		ALERT( at_console, "TFTEAM refuse cmd=jointeam player=%d\n", pl->entindex());
#ifdef TF_DEV_TESTS
		g_refusedJoins++;
#endif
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
	spot = PickSpot( pl, team, SpawnClassFor( team ));
	if( !spot )
	{
		spot = PickSpot( pl, team, SpawnClassFor( other ));
		if( spot && !m_fallbackLogged[(int)team] )
		{
			m_fallbackLogged[(int)team] = true;
			ALERT( at_console, "TFTEAM spawn fallback team=%s class=%s\n", tf_team_mode::LogName( team ), SpawnClassFor( other ));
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
	tf_bot_chat_server::OnRoundResult( w == Winner::Rebel ? (int)Team::Rebel : (int)Team::SpecialForce );	// P15co.5: the bots of the winning / losing team may react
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
	tf_team_vote_server::AddReserved( except, counts );	// P15cn.2: the humans of the vote who are not back yet count on their decided team
}

// a free spot of the class, round-robin; null when the map has none. P15cg.5: a spot is taken only while a living other player is within
// tf_spawn_pick::kTakenRadius (dead players never block); every spot taken: the least crowded one, nobody is ever damaged (the engine's player-stuck push separates them)
CBaseEntity *CTeamModeBase::PickSpot( CBasePlayer *pl, Team team, const char *cls )
{
	if( !cls )
		return nullptr;
	CBaseEntity *spots[64];
	float nearest[64];
	int n = 0;
	CBaseEntity *e = nullptr;
	while( n < 64 && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
	{
		if( e->GetAbsOrigin() == g_vecZero )
			continue;
		float d = tf_spawn_pick::kNoPlayer;
		if( pl && !e->IsTriggered( pl ))
			d = 0.0f;	// a spot a trigger switched off is taken
		else
			for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
			{
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( !p || !p->IsPlayer() || p == pl || !p->IsAlive())
					continue;
				const float dist = ( p->GetAbsOrigin() - e->GetAbsOrigin()).Length();
				if( dist < d )
					d = dist;
			}
		nearest[n] = d;
		spots[n++] = e;
	}
	if( n == 0 )
		return nullptr;
	bool fallback = false;
	const int pick = tf_spawn_pick::Pick( nearest, n, SpotStart( team, n, m_cursor[(int)team] % n ), fallback );
	m_cursor[(int)team] = ( pick + 1 ) % n;
	if( fallback )
		ALERT( at_console, "TFTEAM spawn crowded player=%d team=%s class=%s spots=%d nearest=%.0f (least crowded spot, nobody damaged)\n", pl ? pl->entindex() : 0,
			tf_team_mode::LogName( team ), cls, n, nearest[pick] );
	return spots[pick];
}

void CTeamModeBase::ApplyTeam( CBasePlayer *pl, Team team, const char *reason, bool killed )
{
	const Team from = pl->m_tfTeam;
	pl->m_tfTeam = team;
	strncpy( pl->m_szTeamName, SideName( team ), TEAM_NAME_LENGTH - 1 );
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
// tf_test_teamchoice <pref|jointeam|quota> [client#]: P15ca.16 evidence stages, print "TFTEAMCHOICETEST <stage>: ok|FAIL <what>"
//   pref [n]: the client's _tfteam and team (a chosen team must be the one he is on)
//   jointeam [n] snap: records team, frags, deaths and the refusal count, then makes the client run "jointeam <the other team>"
//   jointeam [n] check: the refusal count went up by one and team, frags, deaths did not change
//   quota: the teams of all players (humans and bots) differ by at most one
static void Cmd_TestTeamChoice_f( void )
{
	static float s_frags = 0; static int s_deaths = 0, s_refused = 0; static Team s_team = Team::Unassigned;
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	const int idx = CMD_ARGC() > 2 && isdigit( (unsigned char)CMD_ARGV( 2 )[0] ) ? atoi( CMD_ARGV( 2 )) : 1;
	CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( idx );
	if( !strcmp( stage, "quota" ))
	{
		int c[3] = { 0, 0, 0 };
		tf_bot_manager::TeamPlayers( c[1], c[2] );	// the counts the bot quota uses (humans + bots; a kicked bot is gone)
		const int d = c[1] > c[2] ? c[1] - c[2] : c[2] - c[1];
		ALERT( at_console, "TFTEAMCHOICETEST quota: %s rebel=%d sf=%d unassigned=%d\n", d <= 1 ? "ok" : "FAIL difference", c[1], c[2], c[0] );
		return;
	}
	if( !pl || !pl->IsPlayer())
	{
		ALERT( at_console, "TFTEAMCHOICETEST %s: FAIL no-client\n", stage );
		return;
	}
	if( !strcmp( stage, "pref" ))
	{
		const char *raw = g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pl->edict()), tf_team_choice::kUserInfoKey );
		const tf_team_choice::Choice pref = tf_team_choice::FromUserInfo( raw );
		const bool ok = pl->m_tfTeam != Team::Unassigned && ( pref == tf_team_choice::Choice::Auto || (int)pl->m_tfTeam == (int)pref );
		ALERT( at_console, "TFTEAMCHOICETEST userinfo player=%d buf=%s\n", idx, g_engfuncs.pfnGetInfoKeyBuffer( pl->edict()));
		ALERT( at_console, "TFTEAMCHOICETEST pref: %s player=%d pref=%s team=%s\n", ok ? "ok" : "FAIL mismatch", idx, tf_team_choice::LogName( pref ), tf_team_mode::LogName( pl->m_tfTeam ));
		return;
	}
	if( !strcmp( stage, "jointeam" ))
	{
		const char *sub = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : ( CMD_ARGC() > 2 && !isdigit( (unsigned char)CMD_ARGV( 2 )[0] ) ? CMD_ARGV( 2 ) : "" );
		if( !strcmp( sub, "snap" ))
		{
			s_team = pl->m_tfTeam; s_frags = pl->pev->frags; s_deaths = pl->m_iDeaths; s_refused = g_refusedJoins;
			CLIENT_COMMAND( pl->edict(), UTIL_VarArgs( "jointeam %d\n", s_team == Team::Rebel ? 2 : 1 ));
			ALERT( at_console, "TFTEAMCHOICETEST jointeam: snap team=%s frags=%g deaths=%d\n", tf_team_mode::LogName( s_team ), s_frags, s_deaths );
		}
		else
		{
			const bool ok = g_refusedJoins == s_refused + 1 && pl->m_tfTeam == s_team && pl->pev->frags == s_frags && pl->m_iDeaths == s_deaths;
			ALERT( at_console, "TFTEAMCHOICETEST jointeam: %s refused=%d team=%s frags=%g deaths=%d\n", ok ? "ok" : "FAIL changed-or-not-refused", g_refusedJoins - s_refused, tf_team_mode::LogName( pl->m_tfTeam ), pl->pev->frags, pl->m_iDeaths );
		}
		return;
	}
	ALERT( at_console, "usage: tf_test_teamchoice <pref|jointeam|quota> [client#] [snap|check]\n" );
}

void tf_team_mode::RegisterDev( void )
{
	CVAR_REGISTER( &tf_dev_team_change );
	g_engfuncs.pfnAddServerCommand( "tf_test_teamchoice", Cmd_TestTeamChoice_f );
}
#endif
