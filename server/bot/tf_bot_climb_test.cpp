/*
tf_bot_climb_test.cpp - Tactical Force P15ci.5d: the live checks of the climb plans, the queue and the learning store (test build only)
tf_test_climb plan <from> <to>   the plan of a tight link: ok when it is valid and its take-off window is at least 8 u wide
tf_test_climb plans              every tight link of the graph: state, window, ms (ok when none is pending)
tf_test_climb queue              the claim rules on a made-up link (one holder at a time, the arrival order, the 0.5 s gap, an expired holder)
tf_test_climb store              the live store: a round trip through the bytes, a file write and read back, a flipped byte discarded
tf_test_climb status             one line per bot that climbs now
Every result is a line "TFCLIMBTEST stage=<s> ... ok|FAIL"; the commands tf_dev_climblearn_info / _reset / _save / _reload act on the map's store.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "nav/tf_nav_climb_server.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include <string.h>
#include <stdlib.h>

namespace
{
void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[384];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFCLIMBTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

void Plan( int from, int to )
{
	namespace nc = tf_nav_climb;
	const nc::PlanState st = nc::State( from, to );
	const tf_nav::ClimbPlan *p = nc::Plan( from, to );
	bool ok = p && p->farU - p->nearU >= 8.0f;
	Line( "plan", ok, "from=%d to=%d state=%d offset=%.0f speed=%.0f window=%.0f..%.0f", from, to, (int)st, p ? p->offsetU : 0.0f, p ? p->speedU : 0.0f, p ? p->nearU : 0.0f, p ? p->farU : 0.0f );
	nc::CommandPlan( from, to );
}

// tf_test_climb sim <from> <to> <along> <lateral> <speed>: the planner's flight from one take-off point, the origin every frame (to compare with the bot's TFCLIMB air lines)
void Sim( int from, int to, float along, float lateral, float speed )
{
	namespace nc = tf_nav_climb;
	const tf_nav::ClimbPlan *p = nc::Plan( from, to );
	if( !p )
	{
		Line( "sim", false, "no plan for %d->%d", from, to );
		return;
	}
	class W : public tf_nav::IJumpWorld
	{
	public:
		tf_nav::JumpHit Trace( bool duck, const tf_nav::Vec3 &f, const tf_nav::Vec3 &t ) const override
		{
			TraceResult tr;
			UTIL_TraceHull( Vector( f.x, f.y, f.z ), Vector( t.x, t.y, t.z ), ignore_monsters, duck ? head_hull : human_hull, nullptr, &tr );
			tf_nav::JumpHit h = { tr.flFraction, tf_nav::MakeVec3( tr.vecPlaneNormal.x, tr.vecPlaneNormal.y, tr.vecPlaneNormal.z ), tr.fStartSolid || tr.fAllSolid };
			return h;
		}
	} w;
	const tf_nav::Vec3 pt = tf_nav::PlanPoint( *p, along );
	const tf_nav::Vec3 feet = tf_nav::MakeVec3( pt.x + p->perp.x * lateral, pt.y + p->perp.y * lateral, pt.z + 0.5f );
	tf_nav::Vec3 trail[60];
	const tf_nav::JumpResult r = tf_nav::SimulateJump( w, feet, p->dir, speed, p->crouch, CVAR_GET_FLOAT( "sv_gravity" ), 60, trail, 60 );
	for( int i = 0; i < r.frames && i < 60; i++ )
		ALERT( at_console, "TFCLIMBTEST sim-frame t=%.3f origin=%.1f,%.1f,%.1f\n", ( i + 1 ) / 60.0f, trail[i].x, trail[i].y, trail[i].z );
	Line( "sim", r.landed, "landed=%d feet=%.1f,%.1f,%.1f frames=%d face=%d", r.landed ? 1 : 0, r.landFeet.x, r.landFeet.y, r.landFeet.z, r.frames, r.hitFace ? 1 : 0 );
}

void Plans( void )
{
	namespace nc = tf_nav_climb;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int tight = 0, pending = 0, valid = 0;
	for( int i = 0; i < g.Count(); i++ )
		for( int s = 0; s < g.At( i ).linkCount; s++ )
		{
			const int to = g.At( i ).links[s].to;
			const nc::PlanState st = nc::State( i, to );
			if( st == nc::PlanState::NotTight )
				continue;
			tight++;
			pending += st == nc::PlanState::Pending;
			valid += st == nc::PlanState::Valid;
			nc::CommandPlan( i, to );
		}
	Line( "plans", pending == 0, "tight=%d valid=%d pending=%d", tight, valid, pending );
}

void Queue( void )
{
	namespace nc = tf_nav_climb;
	const int A = 4001, B = 4002, C = 4003;		// a made-up link no graph has
	float t = 1000.0f;
	bool ok = nc::Claim( A, B, 1, t );
	ok = ok && !nc::Claim( A, B, 2, t ) && !nc::Claim( A, B, 3, t + 0.01f );
	Line( "queue-one-holder", ok && nc::Holder( A, B, t ) == 1, "holder=%d waiting=%d", nc::Holder( A, B, t ), nc::Waiting( A, B ));
	t += 0.05f;
	nc::Claim( A, B, 1, t );
	nc::Claim( A, B, 2, t );
	nc::Claim( A, B, 3, t );
	nc::Release( A, B, 1, t );
	const bool tooSoon = !nc::Claim( A, B, 2, t + 0.1f );
	nc::Claim( A, B, 3, t + 0.1f );
	const bool first = nc::Claim( A, B, 2, t + 0.6f );
	const bool second = !nc::Claim( A, B, 3, t + 0.6f );
	Line( "queue-order", tooSoon && first && second, "gap=%d first=%d second-waits=%d", tooSoon, first, second );
	t += 3.0f;
	nc::Claim( A, B, 3, t );
	const bool took = nc::Claim( A, B, 3, t + 0.6f ) || nc::Holder( A, B, t + 0.6f ) == 3;
	Line( "queue-expiry", took, "holder-after-silence=%d", nc::Holder( A, B, t + 0.6f ));
	nc::Release( A, B, 2, t );
	nc::Release( A, B, 3, t );
}

void Store( void )
{
	namespace nc = tf_nav_climb;
	tf_bot_learn::Store &st = nc::Learn();
	if( !nc::KeyValid())
	{
		Line( "store", false, "no BSP key (single-player or no file access)" );
		return;
	}
	const tf_bot_learn::LinkKey k = tf_bot_learn::MakeLinkKey( tf_bot_learn::FloorKey( 1, 2, 3 ), tf_bot_learn::FloorKey( 4, 5, 6 ));
	st.AddTry( k, true, 0.5f, 3 );
	st.AddTry( k, false, 0.6f, 4 );
	char map[64];
	snprintf( map, sizeof( map ), "%s", STRING( gpGlobals->mapname ));
	const std::vector<uint8_t> bytes = st.Serialize( map, 1234u, 5678ull );
	tf_bot_learn::Store back;
	const char *why = nullptr;
	const bool parsed = back.Parse( bytes.data(), bytes.size(), map, 1234u, 5678ull, &why );
	const bool same = parsed && back.LinkCount() == st.LinkCount() && back.TripCount() == st.TripCount();
	Line( "store-roundtrip", same, "bytes=%d links=%d trips=%d", (int)bytes.size(), back.LinkCount(), back.TripCount());
	std::vector<uint8_t> bad = bytes;
	bad[bad.size() / 2] ^= 0x10;
	tf_bot_learn::Store other;
	const bool refused = !other.Parse( bad.data(), bad.size(), map, 1234u, 5678ull, &why );
	Line( "store-flipped", refused && other.LinkCount() == 0, "refused=%d why=%s", refused, why ? why : "-" );
	const bool saved = nc::Save();
	const int links = st.LinkCount(), trips = st.TripCount();
	nc::Reload();
	Line( "store-file", saved && nc::Learn().LinkCount() == links && nc::Learn().TripCount() == trips, "saved=%d links %d -> %d trips %d -> %d", saved, links, nc::Learn().LinkCount(), trips, nc::Learn().TripCount());
}

void Status( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CTfBot *b = tf_bot_manager::Find( i );
		CBaseEntity *e = UTIL_PlayerByIndex( i );
		if( !b || !e || !e->IsAlive())
			continue;
		const CTfBot::ClimbRun &c = b->ClimbNow();
		const CTfBot::HighTrip &t = b->TripNow();
		ALERT( at_console, "TFCLIMBTEST status bot=%d climb-state=%d link=%d->%d tries=%d queued=%d trip=%d dest=%d T80=%.1f p=%.2f pos=%.0f,%.0f,%.0f\n", i, c.state, c.from, c.to, c.tries, c.queued ? 1 : 0, t.active ? 1 : 0, t.dest, t.T80, t.P, e->pev->origin.x, e->pev->origin.y, e->pev->origin.z );
	}
}

void Cmd_TestClimb_f( void )
{
	const char *s = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	if( !strcmp( s, "plan" ) && CMD_ARGC() >= 4 ) Plan( atoi( CMD_ARGV( 2 )), atoi( CMD_ARGV( 3 )));
	else if( !strcmp( s, "plans" )) Plans();
	else if( !strcmp( s, "sim" ) && CMD_ARGC() >= 7 ) Sim( atoi( CMD_ARGV( 2 )), atoi( CMD_ARGV( 3 )), (float)atof( CMD_ARGV( 4 )), (float)atof( CMD_ARGV( 5 )), (float)atof( CMD_ARGV( 6 )));
	else if( !strcmp( s, "queue" )) Queue();
	else if( !strcmp( s, "store" )) Store();
	else if( !strcmp( s, "status" )) Status();
	else ALERT( at_console, "usage: tf_test_climb plan <from> <to> | plans | queue | store | status\n" );
}
void Cmd_Info_f( void ) { tf_nav_climb::Print(); }
void Cmd_Reset_f( void ) { tf_nav_climb::Reset(); }
void Cmd_Save_f( void ) { ALERT( at_console, "TFCLIMB save-command ok=%d\n", tf_nav_climb::Save() ? 1 : 0 ); }
void Cmd_Reload_f( void ) { tf_nav_climb::Reload(); }
}

void TF_ClimbTests_Register( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_climb", Cmd_TestClimb_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_climblearn_info", Cmd_Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_climblearn_reset", Cmd_Reset_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_climblearn_save", Cmd_Save_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_climblearn_reload", Cmd_Reload_f );
}
#endif
