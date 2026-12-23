/*
tf_player_marks_server.cpp - Tactical Force P15ch.1: the server side of the player marks (see the header and TACTICAL_FORCE.md "Player marks and the DEAD tag (P15ch.1)")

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
#include "tf_spectate.h"
#include "tf_player_marks.h"
#include "tf_player_marks_server.h"
#include "tf_build.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

using namespace tf_player_marks;

namespace
{
struct Receiver { bool valid = false; List sent; };
Receiver g_rx[kMaxSubjects + 1];
bool g_gone[kMaxSubjects + 1];	// disconnected: not a subject and not a receiver until he is put in the server again
Places g_places;
bool g_placesInit = false;

CBasePlayer *PlayerAt( int i )
{
	if( i < 1 || i > kMaxSubjects ) return nullptr;
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	if( !e || !e->IsPlayer() || !FBitSet( e->pev->flags, FL_CLIENT ) || g_gone[i] ) return nullptr;
	return (CBasePlayer *)e;
}

bool AppliesNow( void )
{
	return g_pGameRules && Applies( g_pGameRules->Mode()->Kind(), g_pGameRules->IsMultiplayer());
}

// the stable places follow every slot's team; then the list in place order (Special Force first, then the Rebels)
void UpdateAndBuild( List &out )
{
	if( !g_placesInit ) { ResetPlaces( g_places ); g_placesInit = true; }
	for( int i = 1; i <= kMaxSubjects; i++ )
	{
		CBasePlayer *p = i <= gpGlobals->maxClients ? PlayerAt( i ) : nullptr;
		UpdatePlace( g_places, i, p ? (int)p->m_tfTeam : 0, p != nullptr );
	}
	out.n = 0;
	if( !AppliesNow()) return;
	for( int team = 2; team >= 1; team-- )
	{
		unsigned char order[kMaxSubjects];
		const int n = PlaceOrder( g_places, team, order, kMaxSubjects );
		for( int k = 0; k < n && out.n < kMaxSubjects; k++ )
		{
			CBasePlayer *p = PlayerAt( order[k] );
			if( !p ) continue;
			Entry &e = out.e[out.n++];
			e.index = order[k];
			e.team = (unsigned char)team;
			e.alive = AliveOf( p->IsAlive(), tf_spectate::IsSpectating( p ), p->pev->iuser1 );
		}
	}
}

void Send( int rx, CBasePlayer *pl, const List &l )
{
	unsigned char buf[1 + 2 * kMaxSubjects];
	const int len = Encode( l, buf, sizeof( buf ));
	MESSAGE_BEGIN( MSG_ONE, gmsgTFMarks, nullptr, pl->pev );
	for( int i = 0; i < len; i++ ) WRITE_BYTE( buf[i] );
	MESSAGE_END();
	g_rx[rx].sent = l;
	g_rx[rx].valid = true;
}
}

namespace tf_player_marks_server
{
void Reset( void )
{
	ResetPlaces( g_places );
	g_placesInit = true;
	for( Receiver &r : g_rx ) { r.valid = false; r.sent.n = 0; }
	memset( g_gone, 0, sizeof( g_gone ));
}

void OnPutInServer( int index )
{
	if( index >= 1 && index <= kMaxSubjects ) { g_rx[index].valid = false; g_rx[index].sent.n = 0; g_gone[index] = false; }
}

void OnDisconnect( int index )
{
	OnPutInServer( index );
	if( index >= 1 && index <= kMaxSubjects )
	{
		g_gone[index] = true;
		if( !g_placesInit ) { ResetPlaces( g_places ); g_placesInit = true; }
		UpdatePlace( g_places, index, 0, false );	// the gap closes at once
	}
}

void Frame( void )
{
	if( !g_pGameRules ) return;
	List now;
	UpdateAndBuild( now );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		if( !pl || FBitSet( pl->pev->flags, FL_FAKECLIENT )) { g_rx[i].valid = false; continue; }
		if( g_rx[i].valid && Same( g_rx[i].sent, now )) continue;
		Send( i, pl, now );
		Side sf, reb;
		Split( now, sf, reb );
		ALERT( at_aiconsole, "TFMARKS send client=%d n=%d sf=%d/%d reb=%d/%d\n", i, now.n, sf.alive, sf.n, reb.alive, reb.n );
	}
}
}

#ifdef TF_DEV_TESTS
namespace
{
void Result( const char *name, bool pass, const char *what )
{
	ALERT( at_console, "TFMARKSTEST %s %s %s\n", name, pass ? "PASS" : "FAIL", what );
}

void OrderText( char *out, int size )
{
	out[0] = 0;
	for( int team = 2; team >= 1; team-- )
	{
		unsigned char order[kMaxSubjects];
		const int n = PlaceOrder( g_places, team, order, kMaxSubjects );
		char part[200];
		int len = snprintf( part, sizeof( part ), "%s ", team == 2 ? "SF" : "REB" );
		for( int k = 0; k < n && len < (int)sizeof( part ) - 6; k++ ) len += snprintf( part + len, sizeof( part ) - len, "%s%d", k ? "," : "", order[k] );
		strncat( out, part, size - strlen( out ) - 1 );
		if( team == 2 ) strncat( out, " | ", size - strlen( out ) - 1 );
	}
}

void Cmd_TestPlayerMarks_f( void )
{
	const char *what = CMD_ARGV( 1 );
	const int rx = atoi( CMD_ARGV( 2 ));
	if( !strcmp( what, "order" ))
	{
		List now;
		UpdateAndBuild( now );
		char text[300];
		OrderText( text, sizeof( text ));
		ALERT( at_console, "TFMARKSTEST order %s\n", text );
		return;
	}
	List now;
	UpdateAndBuild( now );
	char msg[200];
	if( !strcmp( what, "modes" ))
	{
		const bool applies = AppliesNow();
		snprintf( msg, sizeof( msg ), "mode=%s n=%d applies=%d", tf_game_mode::Name( g_pGameRules->Mode()->Kind()), now.n, applies ? 1 : 0 );
		Result( "modes", applies ? now.n > 0 : now.n == 0, msg );
	}
	else if( !strcmp( what, "list" ))
	{
		// a direct count: every connected team player exactly once, right team, right alive flag, no team-0 player, in the stored place order
		int expected = 0, wrong = 0;
		bool seen[kMaxSubjects + 1] = {};
		for( int i = 0; i < now.n; i++ )
		{
			CBasePlayer *p = PlayerAt( now.e[i].index );
			if( !p || seen[now.e[i].index] || (int)p->m_tfTeam != now.e[i].team ||
				now.e[i].alive != ( p->IsAlive() && !tf_spectate::IsSpectating( p ) && p->pev->iuser1 == 0 )) wrong++;
			seen[now.e[i].index] = true;
		}
		for( int j = 1; j <= gpGlobals->maxClients; j++ )
		{
			CBasePlayer *p = PlayerAt( j );
			if( p && ( p->m_tfTeam == tf_teams::Team::Rebel || p->m_tfTeam == tf_teams::Team::SpecialForce ) && AppliesNow()) { expected++; if( !seen[j] ) wrong++; }
		}
		bool orderOk = true;
		for( int team = 2; team >= 1; team-- )
		{
			unsigned char order[kMaxSubjects];
			const int n = PlaceOrder( g_places, team, order, kMaxSubjects );
			int at = 0;
			for( int i = 0; i < now.n; i++ ) if( now.e[i].team == team ) { if( at >= n || order[at] != now.e[i].index ) orderOk = false; at++; }
		}
		snprintf( msg, sizeof( msg ), "client=%d n=%d expected=%d wrong=%d order=%d", rx, now.n, expected, wrong, orderOk ? 1 : 0 );
		Result( "list", now.n == expected && wrong == 0 && orderOk, msg );
	}
	else if( !strcmp( what, "sent" ))
	{
		const bool ok = rx >= 1 && rx <= kMaxSubjects && g_rx[rx].valid && Same( g_rx[rx].sent, now );
		snprintf( msg, sizeof( msg ), "client=%d sent n=%d now n=%d", rx, rx >= 1 && rx <= kMaxSubjects ? g_rx[rx].sent.n : -1, now.n );
		Result( "sent", ok, msg );
	}
	else
		ALERT( at_console, "usage: tf_test_playermarks <list|sent> <client#> | modes | order\n" );
}
}

namespace tf_player_marks_server
{
void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_playermarks", Cmd_TestPlayerMarks_f );
}
}
#endif
