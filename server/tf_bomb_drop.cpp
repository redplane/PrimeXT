/*
tf_bomb_drop.cpp - Tactical Force P15cf.1: the drop of the C4 as one event (see tf_bomb_drop.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "tf_bomb_drop.h"
#include "tf_bomb_vis.h"
#include "tf_teams.h"

#ifdef TF_DEV_TESTS
void TF_BombDropTestFrame( void );		// tf_bot_bombdrop_test.cpp
#endif

namespace
{
tf_bomb_drop::Drop g = { 0, false, Vector( 0, 0, 0 ), 0.0f, false, 0, false };
Vector g_anchor = Vector( 0, 0, 0 );		// where the drop began (the "moved" test)
EHANDLE g_ent;					// the weaponbox / map C4 of the drop
int g_lastCarrier = 0;				// the last frame's carrier (the "by=" of the log)
int g_lastKind = -1;				// -1 none, else tf_bomb_vis::Kind of the last frame

void End( const char *why )
{
	if( !g.active )
		return;
	ALERT( at_console, "TFBOMBDROP end seq=%d why=%s\n", g.seq, why );
	g.active = false;
	g.sfKnows = false;
	g.seenBy = 0;
	g.gaveUp = false;
	g_ent = nullptr;
}

// the centre text of the Rebel team: alive or dead, humans only (a bot reads the server's knowledge); never to Special Force or a client without a team
void TellRebels( int seq )
{
	char who[96] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || FBitSet( p->pev->flags, FL_FAKECLIENT ) || p->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		ClientPrint( p->pev, HUD_PRINTCENTER, "The bomb has been dropped!" );
		snprintf( who + strlen( who ), sizeof( who ) - strlen( who ), "%d ", i );
	}
	ALERT( at_console, "TFBOMBDROP text seq=%d team=rebel to=%s\n", seq, who[0] ? who : "-" );
}
}

namespace tf_bomb_drop
{
void Reset( void )
{
	if( g.active )
		End( "round-reset" );
	g_ent = nullptr;
	g_lastCarrier = 0;
	g_lastKind = -1;
	g.active = false;
	g.sfKnows = g.gaveUp = false;
	g.seenBy = 0;
	// seq keeps counting through the map: a log line names its drop
}

const Drop &Current( void ) { return g; }
bool SpecialForceKnows( void ) { return g.active && g.sfKnows; }

void GiveUp( const char *why )
{
	if( !g.active || g.gaveUp )
		return;
	g.gaveUp = true;
	ALERT( at_console, "TFBOMBDROP end seq=%d why=gave-up reason=%s (the drop stays known)\n", g.seq, why ? why : "?" );
}

void Think( void )
{
#ifdef TF_DEV_TESTS
	TF_BombDropTestFrame();
#endif
	CBaseEntity *ent = nullptr;
	tf_bomb_vis::Kind kind = tf_bomb_vis::Kind::Carried;
	CBasePlayer *carrier = nullptr;
	const bool have = tf_bomb_vis::Current( ent, kind, carrier );
	const int k = have ? (int)kind : -1;
	if( have && kind == tf_bomb_vis::Kind::Dropped && ent )
	{
		const Vector at = ent->pev->origin;
		const bool resting = ent->pev->velocity.Length() < 20.0f;
		CBaseEntity *old = g_ent;
		if( g.active && !resting )
			g_anchor = at;		// still sliding or falling: where it settles is where the drop lies, not a second drop
		if( g.active && ( old != ent || ( resting && ( at - g_anchor ).Length() > kDropMovedU )))
			End( old != ent ? "replaced" : "moved" );
		if( !g.active )
		{
			g.seq++;
			g.active = true;
			g.pos = at;
			g_anchor = at;
			g.since = gpGlobals->time;
			g.sfKnows = false;
			g.seenBy = 0;
			g.gaveUp = false;
			g_ent = ent;
			ALERT( at_console, "TFBOMBDROP drop seq=%d pos=%.0f %.0f %.0f by=%d\n", g.seq, at.x, at.y, at.z, g_lastKind == (int)tf_bomb_vis::Kind::Carried ? g_lastCarrier : 0 );
			TellRebels( g.seq );
		}
		g.pos = at;
		if( !g.sfKnows && tf_bomb_vis::SpecialForceSees( tf_bomb_vis::Kind::Dropped ))
		{
			g.sfKnows = true;
			g.seenBy = tf_bomb_vis::SeenBy( tf_bomb_vis::Kind::Dropped );
			ALERT( at_console, "TFBOMBDROP seen seq=%d by=%d team=sf pos=%.0f %.0f %.0f\n", g.seq, g.seenBy, at.x, at.y, at.z );
		}
	}
	else if( g.active )
		End( k == (int)tf_bomb_vis::Kind::Planted ? "planted" : ( k == (int)tf_bomb_vis::Kind::Carried ? "picked-up" : "gone" ));
	g_lastKind = k;
	g_lastCarrier = ( have && kind == tf_bomb_vis::Kind::Carried && carrier ) ? carrier->entindex() : g_lastCarrier;
}
}
