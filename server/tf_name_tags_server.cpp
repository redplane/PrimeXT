/*
tf_name_tags_server.cpp - Tactical Force P15ca.20: the server side of the overhead teammate names (see the header and TACTICAL_FORCE.md "Overhead teammate names (P15ca.20)")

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
#include "tf_name_tags.h"
#include "tf_build.h"
#include "tf_ghost_server.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

using namespace tf_name_tags;

namespace
{
struct Receiver
{
	bool valid = false;	// a list was sent since the receiver joined / the map started
	List sent;
	float lastSent = 0.0f;
	int posSentN = 0;	// P15cg.2: the TFTagPos entries of the last send (an empty message is sent once when it drops to 0)
	float posLastSent = 0.0f;
};
Receiver g_rx[kMaxSubjects + 1];
bool g_gone[kMaxSubjects + 1];	// disconnected: not a receiver and not a subject until he is put in the server again
#ifdef TF_DEV_TESTS
int g_testNoTeamReceiver = 0;	// tf_test_nametags spectator: this receiver is treated as being on no team (a pure Spectator)
#endif

CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	if( !e || !e->IsPlayer() || !FBitSet( e->pev->flags, FL_CLIENT ) || ( i >= 1 && i <= kMaxSubjects && g_gone[i] )) return nullptr;
	return (CBasePlayer *)e;
}

int TeamOf( const CBasePlayer *pl, int index )
{
#ifdef TF_DEV_TESTS
	if( index == g_testNoTeamReceiver ) return 0;
#endif
	(void)index;
	return (int)pl->m_tfTeam;
}

// the pure rule applied to the players: the list this receiver is owed now
Viewer BuildList( int rx, CBasePlayer *viewer, List &out )
{
	out.n = 0;
	const bool mp = g_pGameRules && g_pGameRules->IsMultiplayer();
	const Viewer v = g_pGameRules ? ViewerOf( g_pGameRules->Mode()->Kind(), mp, TeamOf( viewer, rx )) : Viewer::None;
	if( v == Viewer::None ) return v;
	for( int j = 1; j <= gpGlobals->maxClients && out.n < kMaxSubjects; j++ )
	{
		CBasePlayer *s = PlayerAt( j );
		if( !s ) continue;
		const bool observer = tf_spectate::IsSpectating( s ) || s->pev->iuser1 != 0;
		if( tf_ghost_server::IsGhost( s ) && viewer->m_tfTeam != tf_teams::Team::Rebel ) continue;	// P15cf.7 (D7.10): a ghost is never a tag subject for a Special Force (or no-team) viewer
		if( !SubjectOf( v, rx, TeamOf( viewer, rx ), j, TeamOf( s, j ), s->IsAlive(), observer )) continue;
		Entry &e = out.e[out.n++];
		e.index = (unsigned char)j;
		e.health = (unsigned char)HealthPercent( s->pev->health, s->pev->max_health );
		e.armour = (unsigned char)ArmourPercent( s->pev->armorvalue, s->ArmourCap());
	}
	return v;
}

// P15cg.2 (D2.3): the hidden ghost teammates this Rebel receiver gets a position for, nearest first (at most kMaxPos); the list is the receiver's own TFTags list
void BuildPos( int rx, CBasePlayer *viewer, const List &tags, PosList &out )
{
	out.n = 0;
	const bool rebel = viewer->m_tfTeam == tf_teams::Team::Rebel && TeamOf( viewer, rx ) == (int)tf_teams::Team::Rebel;
	const bool bot = FBitSet( viewer->pev->flags, FL_FAKECLIENT ) != 0;
	const int watched = tf_spectate::WatchedPlayer( viewer );
	const Vector eye = viewer->pev->origin + viewer->pev->view_ofs;
	float dist[kMaxPos + 1];
	for( int i = 0; i < tags.n; i++ )
	{
		const int j = tags.e[i].index;
		CBasePlayer *s = PlayerAt( j );
		if( !s ) continue;
		const float d = ( s->pev->origin - eye ).Length();
		if( !HiddenPosFor( tf_ghost_server::MatchOn(), rebel, bot, tf_ghost_server::IsGhost( s ), true, j == rx, j == watched, d )) continue;
		Pos p;
		p.index = (unsigned char)j; p.ducking = ( s->pev->flags & FL_DUCKING ) != 0;
		p.x = s->pev->origin.x; p.y = s->pev->origin.y; p.z = s->pev->origin.z;
		// insertion by distance; the farthest falls off a full list
		int at = out.n < kMaxPos ? out.n : kMaxPos;
		while( at > 0 && dist[at - 1] > d ) at--;
		if( at >= kMaxPos ) continue;
		const int last = out.n < kMaxPos ? out.n : kMaxPos - 1;
		for( int k = last; k > at; k-- ) { out.p[k] = out.p[k - 1]; dist[k] = dist[k - 1]; }
		out.p[at] = p; dist[at] = d;
		if( out.n < kMaxPos ) out.n++;
	}
}

void SendPos( CBasePlayer *pl, const PosList &l )
{
	unsigned char buf[1 + kPosBytes * kMaxPos];
	const int len = EncodePos( l, buf, sizeof( buf ));
	MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgTFTagPos, nullptr, pl->pev );
	for( int i = 0; i < len; i++ ) WRITE_BYTE( buf[i] );
	MESSAGE_END();
}

const char *ViewerName( Viewer v ) { return v == Viewer::Teammates ? "teammates" : v == Viewer::Everyone ? "everyone" : "none"; }

void Send( int rx, CBasePlayer *pl, const List &l )
{
	unsigned char buf[1 + 3 * kMaxSubjects];
	const int len = Encode( l, buf, sizeof( buf ));
	MESSAGE_BEGIN( MSG_ONE, gmsgTFTags, nullptr, pl->pev );
	for( int i = 0; i < len; i++ ) WRITE_BYTE( buf[i] );
	MESSAGE_END();
	g_rx[rx].sent = l;
	g_rx[rx].valid = true;
	g_rx[rx].lastSent = gpGlobals->time;
}
}

namespace tf_name_tags_server
{
void Reset( void )
{
	for( Receiver &r : g_rx ) { r.valid = false; r.sent.n = 0; r.lastSent = 0.0f; r.posSentN = 0; r.posLastSent = 0.0f; }
	memset( g_gone, 0, sizeof( g_gone ));
#ifdef TF_DEV_TESTS
	g_testNoTeamReceiver = 0;
#endif
}

void OnPutInServer( int index )
{
	if( index >= 1 && index <= kMaxSubjects ) { g_rx[index].valid = false; g_rx[index].sent.n = 0; g_rx[index].posSentN = 0; g_rx[index].posLastSent = 0.0f; g_gone[index] = false; }
}

void OnDisconnect( int index )
{
	OnPutInServer( index );
	if( index >= 1 && index <= kMaxSubjects ) g_gone[index] = true;
	// the subject leaves every list this frame: the next Frame() sees FL_CLIENT cleared / the player gone and sends the Set change at once
}

void Frame( void )
{
	if( !g_pGameRules ) return;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		if( !pl || FBitSet( pl->pev->flags, FL_FAKECLIENT )) { g_rx[i].valid = false; continue; }
		List now;
		const Viewer v = BuildList( i, pl, now );
		Change c = g_rx[i].valid ? Compare( g_rx[i].sent, now ) : Change::Set;	// a new receiver gets one full send, an empty list included
		// P15cg.2 (D2.3): the positions of the hidden ghost teammates, Rebel humans only, 20 Hz while there are any, one empty message when the last one goes
		{
			PosList pos;
			BuildPos( i, pl, now, pos );
			Receiver &r = g_rx[i];
			if(( pos.n > 0 && ( gpGlobals->time >= r.posLastSent + kPosGap || gpGlobals->time < r.posLastSent )) || ( pos.n == 0 && r.posSentN > 0 ))
			{
				SendPos( pl, pos );
				if( pos.n != r.posSentN ) ALERT( at_aiconsole, "TFTAGS pos client=%d n=%d\n", i, pos.n );
				r.posSentN = pos.n;
				r.posLastSent = gpGlobals->time;
			}
		}
		if( !SendDue( c, gpGlobals->time, g_rx[i].lastSent )) continue;
		Send( i, pl, now );
		ALERT( at_aiconsole, "TFTAGS send client=%d viewer=%s n=%d change=%s\n", i, ViewerName( v ), now.n, c == Change::Set ? "set" : "values" );
	}
}
}

#ifdef TF_DEV_TESTS
namespace
{
void Result( const char *name, bool pass, const char *what )
{
	ALERT( at_console, "TFTAGSTEST %s %s %s\n", name, pass ? "PASS" : "FAIL", what );
}

int CountTeammates( int rx, CBasePlayer *viewer, bool everyone )
{
	int n = 0;
	for( int j = 1; j <= gpGlobals->maxClients; j++ )
	{
		CBasePlayer *s = PlayerAt( j );
		if( !s || j == rx || !s->IsAlive() || tf_spectate::IsSpectating( s ) || s->pev->iuser1 ) continue;
		const int t = (int)s->m_tfTeam;
		if( t != 1 && t != 2 ) continue;
		if( everyone || t == TeamOf( viewer, rx )) n++;
	}
	return n;
}

void Cmd_TestNameTags_f( void )
{
	const char *what = CMD_ARGV( 1 );
	const int rx = atoi( CMD_ARGV( 2 ));
	if( !strcmp( what, "place" ))
	{
		// place <viewer#> <subject#> <distance u> [side u] [up u]: the subject stands that far in front of the viewer's view (horizontally), for the evidence screenshots
		CBasePlayer *v = PlayerAt( rx ), *s = PlayerAt( atoi( CMD_ARGV( 3 )));
		if( !v || !s ) { ALERT( at_console, "usage: tf_test_nametags place <viewer#> <subject#> <distance> [side] [up]\n" ); return; }
		const float yaw = v->pev->v_angle.y * 0.017453292f;
		const Vector fwd( cosf( yaw ), sinf( yaw ), 0.0f ), right( sinf( yaw ), -cosf( yaw ), 0.0f );
		const float d = atof( CMD_ARGV( 4 )), side = CMD_ARGC() > 5 ? atof( CMD_ARGV( 5 )) : 0.0f, up = CMD_ARGC() > 6 ? atof( CMD_ARGV( 6 )) : 0.0f;
		// the first spot that is free (the player hull fits) and has floor under it: the wanted one, then nearer ones, then the other side
		const float steps[] = { 1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.5f, 0.4f };
		for( float sg : { 1.0f, -1.0f, 0.0f } )
			for( float k : steps )
			{
				Vector pos = v->pev->origin + fwd * ( d * k ) + right * ( side * sg ) + Vector( 0, 0, up );
				TraceResult tr;
				UTIL_TraceLine( pos + Vector( 0, 0, 40 ), pos - Vector( 0, 0, 400 ), ignore_monsters, v->edict(), &tr );
				if( tr.flFraction >= 1.0f || tr.fStartSolid ) continue;
				pos.z = tr.vecEndPos.z + 37.0f;
				UTIL_TraceHull( pos, pos, ignore_monsters, human_hull, s->edict(), &tr );
				if( tr.fStartSolid || tr.fAllSolid ) continue;
				s->SetAbsOrigin( pos );
				s->SetAbsVelocity( g_vecZero );
				ALERT( at_console, "tf_test_nametags: client %d placed %g u in front of client %d (side %g)\n", atoi( CMD_ARGV( 3 )), d * k, rx, side * sg );
				return;
			}
		ALERT( at_console, "tf_test_nametags: place: no free spot\n" );
		return;
	}
	if( !strcmp( what, "set" ))
	{
		// set <client#> <health> <armour>: exact values for the bar screenshots
		CBasePlayer *p = PlayerAt( rx );
		if( !p ) return;
		p->pev->health = atof( CMD_ARGV( 3 ));
		p->pev->armorvalue = atof( CMD_ARGV( 4 ));
		return;
	}
	if( !strcmp( what, "aim" ))
	{
		// aim <viewer#> <yaw> [pitch]
		CBasePlayer *v = PlayerAt( rx );
		if( !v ) return;
		v->pev->angles = v->pev->v_angle = Vector( CMD_ARGC() > 4 ? atof( CMD_ARGV( 4 )) : 0.0f, atof( CMD_ARGV( 3 )), 0.0f );
		v->pev->fixangle = 1;
		return;
	}
	if( !strcmp( what, "view" ))
	{
		// view <viewer#> <subject#> <clear|blocked> <radius u> [radius2 ...]: the viewer (noclip) goes to a spot at that distance (eye to head) from the subject, aims at him, and
		// the line from his eye to the subject's head is clear of the world (clear) or crosses it (blocked); prints the found spot
		CBasePlayer *v = PlayerAt( rx ), *s = PlayerAt( atoi( CMD_ARGV( 3 )));
		if( !v || !s || CMD_ARGC() < 6 ) { ALERT( at_console, "usage: tf_test_nametags view <viewer#> <subject#> <clear|blocked> <radius> ...\n" ); return; }
		const bool wantClear = !strcmp( CMD_ARGV( 4 ), "clear" );
		const Vector head = s->pev->origin + Vector( 0, 0, 30 );
		static const float kRise[] = { 0.0f, 150.0f, 400.0f, 800.0f, 1200.0f };	// the viewer's height above the subject's feet: a long clear line needs open air above the street
		for( int a = 5; a < CMD_ARGC(); a++ )
		{
			const float D = atof( CMD_ARGV( a ));	// the wanted distance from the viewer's eye to the subject's head
			for( float rise : kRise )
			for( int deg = 0; deg < 360; deg += 7 )
			{
				const float dz = rise + v->pev->view_ofs.z - 30.0f, h2 = D * D - dz * dz;
				if( h2 <= 0.0f ) continue;
				const float r = sqrtf( h2 );
				const float rad = deg * 0.017453292f;
				const Vector pos = s->pev->origin + Vector( cosf( rad ) * r, sinf( rad ) * r, rise );
				if( UTIL_PointContents( pos ) != CONTENTS_EMPTY ) continue;
				const Vector eye = pos + v->pev->view_ofs;
				if( UTIL_PointContents( eye ) != CONTENTS_EMPTY ) continue;
				TraceResult tr;
				UTIL_TraceLine( eye, head, ignore_monsters, ignore_glass, v->edict(), &tr );
				const bool clear = tr.flFraction >= 1.0f && !tr.fStartSolid;
				if( clear != wantClear ) continue;
				const Vector d = head - eye;
				v->SetAbsOrigin( pos );
				v->SetAbsVelocity( g_vecZero );
				v->pev->angles = v->pev->v_angle = Vector( -atan2f( d.z, sqrtf( d.x * d.x + d.y * d.y )) * 57.29578f, atan2f( d.y, d.x ) * 57.29578f, 0.0f );
				v->pev->fixangle = 1;
				ALERT( at_console, "tf_test_nametags: viewer %d at %.0f %.0f %.0f, %.1f u from the subject's head, %s\n", rx, pos.x, pos.y, pos.z, d.Length(), wantClear ? "clear" : "blocked" );
				return;
			}
		}
		ALERT( at_console, "tf_test_nametags: view: no spot found\n" );
		return;
	}
	CBasePlayer *pl = PlayerAt( rx );
	if( !pl ) { ALERT( at_console, "usage: tf_test_nametags <list|spectator|modes> <client#>\n" ); return; }
	if( !strcmp( what, "list" ) || !strcmp( what, "modes" ))
	{
		List l;
		const Viewer v = BuildList( rx, pl, l );
		bool enemy = false, self = false, dead = false;
		for( int i = 0; i < l.n; i++ )
		{
			CBasePlayer *s = PlayerAt( l.e[i].index );
			if( !s ) { dead = true; continue; }
			if( l.e[i].index == rx ) self = true;
			if( !s->IsAlive()) dead = true;
			if( v == Viewer::Teammates && (int)s->m_tfTeam != TeamOf( pl, rx )) enemy = true;
		}
		char msg[160];
		if( !strcmp( what, "modes" ))
		{
			const bool teams = tf_game_mode::HasTeams( g_pGameRules->Mode()->Kind()) && g_pGameRules->IsMultiplayer();
			snprintf( msg, sizeof( msg ), "mode=%s viewer=%s n=%d (teams=%d)", tf_game_mode::Name( g_pGameRules->Mode()->Kind()), ViewerName( v ), l.n, teams ? 1 : 0 );
			Result( "modes", teams ? ( v != Viewer::None ) : ( v == Viewer::None && l.n == 0 ), msg );
		}
		else
		{
			snprintf( msg, sizeof( msg ), "viewer=%s n=%d expected=%d enemy=%d self=%d dead=%d", ViewerName( v ), l.n, CountTeammates( rx, pl, false ), enemy ? 1 : 0, self ? 1 : 0, dead ? 1 : 0 );
			Result( "list", v == Viewer::Teammates && l.n == CountTeammates( rx, pl, false ) && !enemy && !self && !dead, msg );
		}
	}
	else if( !strcmp( what, "spectator" ))
	{
		g_testNoTeamReceiver = rx;	// until the map restarts (Reset) or "tf_test_nametags spectator 0"
		List l;
		const Viewer v = BuildList( rx, pl, l );
		char msg[160];
		snprintf( msg, sizeof( msg ), "viewer=%s n=%d expected=%d (the switch stays on for client %d)", ViewerName( v ), l.n, CountTeammates( rx, pl, true ), rx );
		Result( "spectator", ( g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::Classic ) || ( v == Viewer::Everyone && l.n == CountTeammates( rx, pl, true )), msg );
	}
	else if( !strcmp( what, "ghostpos" ))
	{
		// P15cg.2: the hidden-ghost position list this receiver is owed: a Rebel human lists the living ghost teammates within 2304 u (not himself, not the one he watches), never a dead ghost, never a
		// Special Force client; the list is empty outside a Ghost match
		List tags;
		BuildList( rx, pl, tags );
		PosList pos;
		BuildPos( rx, pl, tags, pos );
		const bool rebelHuman = pl->m_tfTeam == tf_teams::Team::Rebel && !FBitSet( pl->pev->flags, FL_FAKECLIENT );
		const Vector eye = pl->pev->origin + pl->pev->view_ofs;
		const int watched = tf_spectate::WatchedPlayer( pl );
		int expected = 0;
		bool allGhosts = true, selfListed = false, farListed = false;
		for( int j = 1; j <= gpGlobals->maxClients; j++ )
		{
			CBasePlayer *s = PlayerAt( j );
			bool inTags = false;
			for( int k = 0; k < tags.n; k++ ) inTags = inTags || tags.e[k].index == j;
			if( s && inTags && j != rx && j != watched && tf_ghost_server::IsGhost( s ) && ( s->pev->origin - eye ).Length() <= kMaxRangeU + kPosMarginU ) expected++;
		}
		for( int i = 0; i < pos.n; i++ )
		{
			CBasePlayer *s = PlayerAt( pos.p[i].index );
			allGhosts = allGhosts && s && tf_ghost_server::IsGhost( s );
			selfListed = selfListed || pos.p[i].index == rx;
			farListed = farListed || ( s && ( s->pev->origin - eye ).Length() > kMaxRangeU + kPosMarginU );
		}
		char msg[200];
		snprintf( msg, sizeof( msg ), "receiver=%d rebelHuman=%d n=%d expected=%d match=%d selfListed=%d far=%d", rx, rebelHuman ? 1 : 0, pos.n, expected, tf_ghost_server::MatchOn() ? 1 : 0, selfListed ? 1 : 0, farListed ? 1 : 0 );
		const bool ok = allGhosts && !selfListed && !farListed && ( rebelHuman ? pos.n == ( expected > kMaxPos ? kMaxPos : expected ) : pos.n == 0 );
		Result( "ghostpos", ok, msg );
	}
	else
		ALERT( at_console, "usage: tf_test_nametags <list|spectator|modes|ghostpos> <client#>\n" );
}
}

namespace tf_name_tags_server
{
void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_nametags", Cmd_TestNameTags_f );
}
}
#endif
