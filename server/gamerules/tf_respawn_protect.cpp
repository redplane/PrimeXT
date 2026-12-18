/*
tf_respawn_protect.cpp - Tactical Force P15y: the respawn and spawn-protection bookkeeping (see tf_respawn_protect.h)
Moved from CTeamDeathmatchMode (P15s) with its log lines unchanged apart from the prefix and the optional team field.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_killcam_server.h"
#include "player.h"
#include "tf_respawn_protect.h"
#include "tf_tdm_rules.h"
#include "tf_ffa_rules.h"
#include <string.h>

namespace tf_respawn_protect
{
namespace rules = tf_tdm_rules;

namespace
{
// " team=<name>" (or nothing) for a log line
const char *TeamText( const Style &s, CBasePlayer *pl, char *buf, int size )
{
	buf[0] = 0;
	if( s.teamField )
		Q_snprintf( buf, size, " team=%s", s.teamField( pl ));
	buf[size - 1] = 0;
	return buf;
}
}

Tracker::Tracker( const Style &s ) : m_style( s )
{
	Clear();
}

int Tracker::Slot( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < 33 ) ? i : -1;
}

void Tracker::Clear( void )
{
	for( int i = 0; i < 33; i++ )
	{
		protectUntil[i] = protectStart[i] = deadAt[i] = m_nextBlockLog[i] = 0.0f;
		m_countdown[i] = -1;
	}
}

void Tracker::ClearGlow( CBasePlayer *pl )
{
	pl->pev->renderfx = kRenderFxNone;
	pl->pev->rendermode = kRenderNormal;
	pl->pev->renderamt = 0;
	pl->pev->rendercolor = Vector( 0, 0, 0 );
}

bool Tracker::IsProtected( const CBasePlayer *pl ) const
{
	const int i = Slot( pl );
	return i >= 0 && protectUntil[i] > gpGlobals->time;
}

void Tracker::StartProtect( CBasePlayer *pl, float seconds )
{
	const int i = Slot( pl );
	unsigned char c[3] = { tf_ffa_rules::kGlowWhite.r, tf_ffa_rules::kGlowWhite.g, tf_ffa_rules::kGlowWhite.b };
	if( m_style.glow )
		m_style.glow( pl, c );
	protectStart[i] = gpGlobals->time;
	protectUntil[i] = gpGlobals->time + seconds;
	pl->pev->renderfx = kRenderFxGlowShell;
	pl->pev->rendermode = kRenderNormal;
	pl->pev->renderamt = rules::kGlowAmount;
	pl->pev->rendercolor = Vector( c[0], c[1], c[2] );
	char team[40];
	ALERT( at_console, "%s protect start player=%d%s colour=%d %d %d seconds=%.1f\n", m_style.logPrefix, i, TeamText( m_style, pl, team, sizeof( team )), c[0], c[1], c[2], seconds );
}

void Tracker::EndProtect( CBasePlayer *pl, const char *why )
{
	const int i = Slot( pl );
	if( i < 0 )
		return;
	const float after = gpGlobals->time - protectStart[i];
	protectUntil[i] = 0.0f;
	ClearGlow( pl );
	ALERT( at_console, "%s protect end player=%d after=%.1f why=%s\n", m_style.logPrefix, i, after, why );
}

void Tracker::OnSpawn( CBasePlayer *pl, bool protect, float protectSeconds )
{
	const int i = Slot( pl );
	if( i < 0 )
		return;
	deadAt[i] = 0.0f;
	m_countdown[i] = -1;
	if( protect )
		StartProtect( pl, protectSeconds );
	else
		ClearGlow( pl );
}

void Tracker::OnDeath( CBasePlayer *pl )
{
	const int i = Slot( pl );
	if( i < 0 )
		return;
	if( protectUntil[i] > 0.0f )
		EndProtect( pl, "death" );
	deadAt[i] = gpGlobals->time;
	m_countdown[i] = -1;
}

void Tracker::OnDisconnect( CBasePlayer *pl )
{
	const int i = Slot( pl );
	if( i < 0 )
		return;
	if( protectUntil[i] > 0.0f )
		EndProtect( pl, "disconnect" );
	deadAt[i] = 0.0f;
	m_countdown[i] = -1;
}

void Tracker::EndForRestart( CBasePlayer *pl )
{
	const int i = Slot( pl );
	if( i >= 0 && protectUntil[i] > 0.0f )
		EndProtect( pl, "restart" );
}

void Tracker::Update( float now, float protectSeconds, bool (*inMatch)( CBasePlayer * ), void (*respawn)( CBasePlayer *, void * ), void *ctx )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || ( inMatch && !inMatch( p )))
			continue;
		if( protectUntil[i] > 0.0f && !rules::Protected( now - protectStart[i], protectSeconds ))
			EndProtect( p, "time" );
		if( p->IsAlive())
			continue;
		if( deadAt[i] <= 0.0f )
			deadAt[i] = now;	// died before the match began to count (a late joiner who is dead): wait 7 s from now
		const float dead = now - deadAt[i];
		if( rules::RespawnDue( dead ))
		{
			const bool bot = ( p->pev->flags & FL_FAKECLIENT ) != 0;
			const int body = p->pev->modelindex == 0 ? 1 : 0;	// the finished death animation was copied to the body queue (PlayerDeathThink)
			char team[40];
			ALERT( at_console, "%s respawn player=%d%s after=%.1f bot=%d body=%d\n", m_style.logPrefix, i, TeamText( m_style, p, team, sizeof( team )), dead, bot ? 1 : 0, body );
			respawn( p, ctx );
			if( !bot )
				ClientPrint( p->pev, HUD_PRINTCENTER, " " );	// the "Respawning in N" text goes
			continue;
		}
		if(!( p->pev->flags & FL_FAKECLIENT ))
		{
			const int n = rules::RespawnCountdown( dead );
			if( n > 0 && n != m_countdown[i] && !tf_killcam_server::Holds( p ))	// P15ca.14: a clean replay: no text while a killcam streams or plays
			{
				m_countdown[i] = n;
				ClientPrint( p->pev, HUD_PRINTCENTER, UTIL_VarArgs( "Respawning in %d", n ));
			}
		}
	}
}

#ifdef TF_DEV_TESTS
bool g_devNoBlock = false;	// P15ca.14: tf_test_killcam matchwin kills respawned victims at once
#endif
bool Tracker::BlockDamage( CBasePlayer *victim, CBaseEntity *attacker, bool matchEnded )
{
#ifdef TF_DEV_TESTS
	if( g_devNoBlock )
		return false;
#endif
	const bool byPlayer = attacker && attacker->IsPlayer();
	const rules::Block b = rules::DamageBlock( byPlayer, IsProtected( victim ), matchEnded );
	if( b == rules::Block::None )
		return false;
	const int a = attacker->entindex();
	if( a > 0 && a < 33 && gpGlobals->time >= m_nextBlockLog[a] )
	{
		m_nextBlockLog[a] = gpGlobals->time + 1.0f;
		ALERT( at_console, "%s damage blocked attacker=%d victim=%d why=%s\n", m_style.logPrefix, a, victim ? victim->entindex() : 0, rules::BlockName( b ));
	}
	return true;
}
}
