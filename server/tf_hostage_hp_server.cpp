/*
tf_hostage_hp_server.cpp - Tactical Force P15cu.1: the server side of the hostage health bar (see the header and TACTICAL_FORCE.md "Hostage HP bar (P15cu.1)")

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
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_hostage_server.h"
#include "npc/npc_hostage.h"
#include "tf_hostage_hp_server.h"
#include "tf_name_tags.h"
#include "tf_teams.h"
#include <string.h>
#include <stdio.h>

using namespace tf_hostage_hp;

namespace
{
constexpr int kMaxRx = 32;
struct Receiver
{
	bool valid = false;	// a list was sent since the receiver joined / the map started
	List sent;
	float lastSent = 0.0f, lastLog = -10.0f;
	int sends = 0;
};
Receiver g_rx[kMaxRx + 1];

CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	if( !e || !e->IsPlayer() || !FBitSet( e->pev->flags, FL_CLIENT )) return nullptr;
	return (CBasePlayer *)e;
}

// viewer: tf_name_tags::Viewer as int
int BuildFrom( int viewer, int team, List &out )
{
	out.n = 0;
	if( viewer == 0 ) return 0;
	CBaseEntity *ents[kMaxHostages];
	const int n = tf_hostage_server::HostageEntities( ents, kMaxHostages );
	for( int i = 0; i < n && out.n < kMaxHostages; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h || h->Dying() || h->Rescued() || h->Cowering() || ents[i]->pev->deadflag != DEAD_NO ) continue;
		const LedTeam led = LedTeamOf( (int)h->ControlNow(), h->Following());
		if( !Shows( viewer, team, led )) continue;
		Entry &e = out.e[out.n++];
		e.ent = (unsigned short)h->entindex();
		e.health = (unsigned char)tf_name_tags::HealthPercent( h->pev->health, h->pev->max_health );
	}
	return out.n;
}

int ViewerFor( int team )
{
	if( !g_pGameRules ) return 0;
	const bool mp = g_pGameRules->IsMultiplayer();
	return (int)tf_name_tags::ViewerOf( g_pGameRules->Mode()->Kind(), mp, team );
}

const char *TeamName( int team ) { return team == 1 ? "rebel" : team == 2 ? "sf" : "none"; }

void Send( int rx, CBasePlayer *pl, const List &l, int change, int team )
{
	unsigned char buf[1 + 3 * kMaxHostages];
	const int len = Encode( l, buf, sizeof( buf ));
	MESSAGE_BEGIN( MSG_ONE, gmsgTFHostHP, nullptr, pl->pev );
	for( int i = 0; i < len; i++ ) WRITE_BYTE( buf[i] );
	MESSAGE_END();
	Receiver &r = g_rx[rx];
	const bool wasValid = r.valid;
	r.sent = l; r.valid = true; r.sends++;
	const float now = gpGlobals->time;
	if( change != 1 || now - r.lastLog >= 1.0f || !wasValid )	// a change of health only logs at most once a second
	{
		char list[160];
		int at = 0;
		list[0] = 0;
		for( int i = 0; i < l.n && at < (int)sizeof( list ) - 16; i++ )
			at += snprintf( list + at, sizeof( list ) - at, "%s%d:%d", i ? "," : "", (int)l.e[i].ent, (int)l.e[i].health );
		ALERT( at_console, "TFHOSTHP send client=%d team=%s n=%d list=%s change=%s\n", rx, TeamName( team ), l.n, list[0] ? list : "-", change == 1 ? "values" : "set" );
		r.lastLog = now;
	}
	r.lastSent = now;
}
}

namespace tf_hostage_hp_server
{
void Reset( void )
{
	for( Receiver &r : g_rx ) r = Receiver();
}

void OnPutInServer( int index )
{
	if( index >= 1 && index <= kMaxRx ) g_rx[index] = Receiver();
}

void OnDisconnect( int index )
{
	OnPutInServer( index );
}

int BuildForTeam( int team, List &out )
{
	return BuildFrom( ViewerFor( team ), team, out );
}

int BuildFor( int receiver, List &out )
{
	out.n = 0;
	CBasePlayer *pl = PlayerAt( receiver );
	if( !pl || FBitSet( pl->pev->flags, FL_FAKECLIENT )) return 0;
	return BuildForTeam( (int)pl->m_tfTeam, out );
}

void Frame( void )
{
	if( !g_pGameRules ) return;
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxRx; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		if( !pl || FBitSet( pl->pev->flags, FL_FAKECLIENT )) { g_rx[i].valid = false; continue; }
		List now;
		BuildFor( i, now );
		int change;
		if( !g_rx[i].valid )
		{
			if( now.n == 0 ) { g_rx[i].valid = true; g_rx[i].sent.n = 0; continue; }	// nothing to show and nothing shown: no traffic (the client store is empty after a map start)
			change = 2;
		}
		else change = Compare( g_rx[i].sent, now );
		if( change == 0 ) continue;
		if( change == 1 && gpGlobals->time - g_rx[i].lastSent < tf_name_tags::kValueResendGap && gpGlobals->time >= g_rx[i].lastSent ) continue;
		Send( i, pl, now, change, (int)pl->m_tfTeam );
	}
}

#ifdef TF_DEV_TESTS
bool DevSent( int receiver, List &out, float *sentAt )
{
	out.n = 0;
	if( receiver < 1 || receiver > kMaxRx || g_rx[receiver].sends == 0 ) return false;
	out = g_rx[receiver].sent;
	if( sentAt ) *sentAt = g_rx[receiver].lastSent;
	return true;
}

int DevSends( int receiver )
{
	return receiver >= 1 && receiver <= kMaxRx ? g_rx[receiver].sends : 0;
}
#endif
}
