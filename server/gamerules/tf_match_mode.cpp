/*
tf_match_mode.cpp - Tactical Force P15y: the round / match tools shared by the phase modes (see tf_match_mode.h)
The code moved here unchanged from CTeamModeBase (P15s, which had it from CBombDefuseMode: P15c, P15f, P15h, P15j); its behaviour and log lines are as they were.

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
#include "tf_match_mode.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_bomb_vis.h"
#include "tf_map_reset.h"
#include "entities/armoury_entity.h"
#include <math.h>
#include <string.h>

extern DLL_GLOBAL BOOL g_fGameOver;
extern void respawn( CBaseEntity *pClient, BOOL fCopyCorpse );

static CMatchModeBase *g_activeMatchMode = nullptr;

CMatchModeBase::CMatchModeBase()
{
	g_activeMatchMode = this;
}

CMatchModeBase::~CMatchModeBase()
{
	if( g_activeMatchMode == this )
		g_activeMatchMode = nullptr;
}

CMatchModeBase *CMatchModeBase::Active( void )
{
	return g_activeMatchMode;
}

void CMatchModeBase::InitHUD( CBasePlayer *pl )
{
	ITfGameMode::InitHUD( pl );
	SendModeState( pl );
	SendRound( pl );	// P15f: the phase, the clock and the scores
}

void CMatchModeBase::Think()
{
#ifdef TF_DEV_TESTS
	DevPump();	// also in the intermission after the match end
#endif
	if( !g_fGameOver )
		RoundThink();	// P15f
}

void CMatchModeBase::SendMission( CBasePlayer *to, tf_mission_result::Result r )
{
	MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFMission, NULL, to ? to->edict() : NULL );
		WRITE_BYTE( (int)r );
	MESSAGE_END();
}

void CMatchModeBase::SendRound( CBasePlayer *to )
{
	const float now = gpGlobals->time;
	float left = 0.0f;
	if( m_phase == Phase::Freeze || m_phase == Phase::Ended )
		left = m_phaseEnd - now;
	else if( m_phase == Phase::Live )
		left = m_liveEnd - now;
	left = left < 0.0f ? 0.0f : ( left > 32000.0f ? 32000.0f : left );
	int b5 = 0, b6 = 0, b7 = 0;
	RoundBytes( b5, b6, b7 );
	MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFRound, NULL, to ? to->edict() : NULL );
		WRITE_BYTE( (int)m_phase );
		WRITE_SHORT( (int)ceilf( left - 0.01f ));	// 150.00002 must not read as 151
		WRITE_BYTE( m_round > 255 ? 255 : m_round );
		WRITE_BYTE( (int)m_winner );
		WRITE_BYTE( b5 < 0 ? 0 : ( b5 > 255 ? 255 : b5 ));
		WRITE_BYTE( b6 < 0 ? 0 : ( b6 > 255 ? 255 : b6 ));
		WRITE_BYTE( b7 < 0 ? 0 : ( b7 > 255 ? 255 : b7 ));	// P15s
	MESSAGE_END();
}

// R3: the map back to a fresh round (Q-F5): the dropped weapons and the C4 on the floor go, the armouries come back, the corpses are hidden
void CMatchModeBase::CleanUpMapCommon( int &boxes, int &armouries, int &bodies )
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
void CMatchModeBase::RespawnDead( CBasePlayer *p )
{
	p->RemoveAllItems( FALSE );	// a body that was not packed yet keeps nothing
	respawn( p, FALSE );
	p->pev->nextthink = -1;
}

#ifdef TF_DEV_TESTS
void CMatchModeBase::DevEndRound( void )
{
	if( m_phase != Phase::Live && m_phase != Phase::Freeze )
		return;
	EndRoundDev();
}

void CMatchModeBase::DevSetClock( float seconds )
{
	if( m_phase != Phase::Live )
		return;
	m_liveEnd = gpGlobals->time + ( seconds < 0.0f ? 0.0f : seconds );
	SendRound( nullptr );
}

void CMatchModeBase::DevPump( void )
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

bool CMatchModeBase::DevAddStep( int round, Phase phase, float delay, int target, const char *cmd )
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
