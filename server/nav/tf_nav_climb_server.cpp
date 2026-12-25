/*
tf_nav_climb_server.cpp - Tactical Force P15ci.5d: the climb plans, the queue and the learning store (see tf_nav_climb_server.h)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "game.h"
#include "tf_build.h"
#include "filesystem_utils.h"
#include "tf_zombie_server.h"
#include "weapons/tf_speed.h"
#include "nav/tf_nav_climb_server.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_danger.h"
#include <map>
#include <string>
#include <time.h>
#include <string.h>
#include <stdio.h>

using tf_nav::Vec3;

// The real game never registers these: the test build's switches (0 = off, 1 = on, 2 = record only)
cvar_t tf_dev_climblearn = { "tf_dev_climblearn", "1", FCVAR_SERVER };
cvar_t tf_dev_climblearn_halflife = { "tf_dev_climblearn_halflife", "0", FCVAR_SERVER };
cvar_t tf_dev_bot_climb_plan = { "tf_dev_bot_climb_plan", "1", FCVAR_SERVER };

namespace
{
constexpr float kAutosaveS = 60.0f, kClaimExpireS = 1.5f, kClaimGapS = 0.5f, kQueueSeenS = 1.0f;
constexpr int kMaxQueue = 8;

class HullWorld : public tf_nav::IJumpWorld
{
public:
	tf_nav::JumpHit Trace( bool duckHull, const Vec3 &from, const Vec3 &to ) const override
	{
		TraceResult tr;
		UTIL_TraceHull( Vector( from.x, from.y, from.z ), Vector( to.x, to.y, to.z ), ignore_monsters, duckHull ? head_hull : human_hull, nullptr, &tr );
		tf_nav::JumpHit h;
		h.fraction = tr.flFraction;
		h.normal = tf_nav::MakeVec3( tr.vecPlaneNormal.x, tr.vecPlaneNormal.y, tr.vecPlaneNormal.z );
		h.startSolid = tr.fStartSolid || tr.fAllSolid;
		return h;
	}
};
HullWorld g_world;

struct PlanEntry
{
	int from = -1, to = -1;
	float rise = 0.0f;
	tf_nav::PlanBuilder builder;
	tf_nav::ClimbPlan plan = {};
	bool done = false;
	clock_t t0 = 0;
	float ms = 0.0f;
};
std::map<int, PlanEntry> g_plans;		// key from * 4096 + to
bool g_enumerated = false;
int g_gen = -1;

struct ClaimRec
{
	int holder = 0;
	float renewed = -100.0f, freeAt = -100.0f;
	int queue[kMaxQueue] = {};
	float seen[kMaxQueue] = {};
	int n = 0;
};
std::map<int, ClaimRec> g_claims;

tf_bot_learn::Store g_store;
char g_map[64];
char g_bspName[64];
uint32_t g_bspSize = 0;
uint64_t g_bspHash = 0;
bool g_keyValid = false, g_loaded = false;
float g_lastTime = 0.0f, g_lastSave = 0.0f;
uint32_t g_savedRev = 0;

int Key( int from, int to ) { return from * 4096 + to; }

void Path( char *out, int size ) { snprintf( out, size, "maps/%s.tfclimb", g_map ); }

bool KeyFor( const char *map )
{
	g_keyValid = false;
	char path[128];
	snprintf( path, sizeof( path ), "maps/%s.bsp", map );
	std::vector<uint8_t> bsp;
	if( !fs::LoadFileToBuffer( path, bsp ) || bsp.empty())
		return false;
	g_bspSize = (uint32_t)bsp.size();
	g_bspHash = tf_nav_danger::Store::Fnv1a64( bsp.data(), bsp.size());
	g_keyValid = true;
	return true;
}

bool MultiplayerGame( void ) { return gpGlobals->maxClients > 1; }

void Enumerate( void )
{
	g_enumerated = true;
	g_gen = tf_nav_world::Generation();
	const tf_nav::Graph &g = tf_nav_world::Graph();
	for( int i = 0; i < g.Count(); i++ )
		for( int s = 0; s < g.At( i ).linkCount; s++ )
		{
			float rise = 0.0f;
			const int to = g.At( i ).links[s].to;
			if( !tf_nav_climb::TightLinkOf( i, to, rise ))
				continue;
			PlanEntry &e = g_plans[Key( i, to )];
			e.from = i;
			e.to = to;
			e.rise = rise;
			e.done = false;
			e.t0 = 0;
			const Vec3 a = g.At( i ).floor, b = g.At( to ).floor;
			e.builder.Begin( &g_world, a, b, tf_nav::LinkNeedsCrouchJump( rise ), CVAR_GET_FLOAT( "sv_gravity" ), tf_speed::kBaseMaxSpeed );
		}
}
}

#ifdef TF_DEV_TESTS
void TF_ClimbTests_Register( void );
#endif

void tf_nav_climb::RegisterCvars( void )
{
	if( !tf_build::kTestBuild )
		return;
	CVAR_REGISTER( &tf_dev_climblearn );
	CVAR_REGISTER( &tf_dev_climblearn_halflife );
	CVAR_REGISTER( &tf_dev_bot_climb_plan );
#ifdef TF_DEV_TESTS
	TF_ClimbTests_Register();
#endif
}

bool tf_nav_climb::Active( void ) { return MultiplayerGame() && ( !tf_build::kTestBuild || tf_dev_climblearn.value != 0.0f ); }
bool tf_nav_climb::Decide( void ) { return MultiplayerGame() && ( !tf_build::kTestBuild || tf_dev_climblearn.value == 1.0f ); }
bool tf_nav_climb::PlanOn( void ) { return !tf_build::kTestBuild || tf_dev_bot_climb_plan.value != 0.0f; }

bool tf_nav_climb::TightLinkOf( int from, int to, float &rise )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !g.Valid( from ) || !g.Valid( to ))
		return false;
	const tf_nav::Node &a = g.At( from );
	for( int s = 0; s < a.linkCount; s++ )
		if( a.links[s].to == to )
		{
			const bool jump = ( a.links[s].flags & ( tf_nav::kLinkJump | tf_nav::kLinkDouble | tf_nav::kLinkCrouchJump )) != 0;
			rise = g.At( to ).floor.z - a.floor.z;
			return tf_nav::TightLink( rise, jump );
		}
	return false;
}

tf_nav_climb::PlanState tf_nav_climb::State( int from, int to )
{
	if( tf_nav_world::Generation() != g_gen )
		g_enumerated = false;		// a new graph: the plans are made again
	const auto it = g_plans.find( Key( from, to ));
	if( it == g_plans.end() || !PlanOn())		// the test build's tf_dev_bot_climb_plan 0 is the P15ci.5c behaviour: no plan, no learned failures
		return PlanState::NotTight;
	if( !it->second.done )
		return PlanState::Pending;
	return it->second.plan.valid ? PlanState::Valid : PlanState::Invalid;
}

const tf_nav::ClimbPlan *tf_nav_climb::Plan( int from, int to )
{
	if( State( from, to ) != PlanState::Valid )
		return nullptr;
	return &g_plans[Key( from, to )].plan;
}

tf_bot_learn::Store &tf_nav_climb::Learn( void ) { return g_store; }

tf_bot_learn::Key3 tf_nav_climb::NodeKey( int node )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !g.Valid( node ))
		return tf_bot_learn::FloorKey( 0, 0, 0 );
	const Vec3 f = g.At( node ).floor;
	return tf_bot_learn::FloorKey( f.x, f.y, f.z );
}

tf_bot_learn::LinkKey tf_nav_climb::KeyOf( int from, int to ) { return tf_bot_learn::MakeLinkKey( NodeKey( from ), NodeKey( to )); }

bool tf_nav_climb::Closed( int from, int to )
{
	return Decide() && g_store.Link( KeyOf( from, to )).closed;
}

float tf_nav_climb::LinkCost( int from, int slot, float runSpeed )
{
	if( !Decide() || !PlanOn())
		return 0.0f;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !g.Valid( from ) || slot < 0 || slot >= g.At( from ).linkCount )
		return 0.0f;
	const int to = g.At( from ).links[slot].to;
	if( !g_plans.count( Key( from, to )))
		return 0.0f;
	return tf_bot_learn::LinkExtraCostU( g_store.Link( KeyOf( from, to )), runSpeed );
}

bool tf_nav_climb::Claim( int from, int to, int ent, float now )
{
	ClaimRec &c = g_claims[Key( from, to )];
	// the holder lost: dead, gone or silent for a while
	if( c.holder != 0 && now - c.renewed > kClaimExpireS )
	{
		c.holder = 0;
		c.freeAt = now + kClaimGapS;
	}
	// the queue forgets the ents not seen lately
	for( int i = 0; i < c.n; )
	{
		if( now - c.seen[i] > kQueueSeenS )
		{
			c.queue[i] = c.queue[c.n - 1];
			c.seen[i] = c.seen[c.n - 1];
			c.n--;
		}
		else
			i++;
	}
	if( c.holder == ent )
	{
		c.renewed = now;
		return true;
	}
	int at = -1;
	for( int i = 0; i < c.n; i++ )
		if( c.queue[i] == ent )
			at = i;
	if( c.holder == 0 && now >= c.freeAt && ( c.n == 0 || c.queue[0] == ent ))
	{
		if( at >= 0 )
		{
			for( int i = at; i + 1 < c.n; i++ )
			{
				c.queue[i] = c.queue[i + 1];
				c.seen[i] = c.seen[i + 1];
			}
			c.n--;
		}
		c.holder = ent;
		c.renewed = now;
		return true;
	}
	if( at >= 0 )
		c.seen[at] = now;
	else if( c.n < kMaxQueue )
	{
		c.queue[c.n] = ent;
		c.seen[c.n] = now;
		c.n++;
	}
	return false;
}

void tf_nav_climb::Release( int from, int to, int ent, float now, float gapS )
{
	const auto it = g_claims.find( Key( from, to ));
	if( it == g_claims.end())
		return;
	ClaimRec &c = it->second;
	if( c.holder == ent )
	{
		c.holder = 0;
		c.freeAt = now + gapS;
	}
	for( int i = 0; i < c.n; i++ )
		if( c.queue[i] == ent )
		{
			for( int k = i; k + 1 < c.n; k++ )
			{
				c.queue[k] = c.queue[k + 1];
				c.seen[k] = c.seen[k + 1];
			}
			c.n--;
			break;
		}
}

int tf_nav_climb::Holder( int from, int to, float now )
{
	const auto it = g_claims.find( Key( from, to ));
	if( it == g_claims.end() || it->second.holder == 0 || now - it->second.renewed > kClaimExpireS )
		return 0;
	return it->second.holder;
}

int tf_nav_climb::Rank( int from, int to, int ent )
{
	const auto it = g_claims.find( Key( from, to ));
	if( it == g_claims.end())
		return 0;
	for( int i = 0; i < it->second.n; i++ )
		if( it->second.queue[i] == ent )
			return i;
	return 0;
}

int tf_nav_climb::Waiting( int from, int to )
{
	const auto it = g_claims.find( Key( from, to ));
	return it == g_claims.end() ? 0 : it->second.n;
}

void tf_nav_climb::LevelInit( const char *map )
{
	strncpy( g_map, map ? map : "", sizeof( g_map ) - 1 );
	g_map[sizeof( g_map ) - 1] = 0;
	g_plans.clear();
	g_claims.clear();
	g_enumerated = false;
	g_gen = -1;
	g_store.Clear();
	g_store.SetHalfLife( tf_build::kTestBuild && tf_dev_climblearn_halflife.value > 0.0f ? tf_dev_climblearn_halflife.value : 0.0f );
	g_lastTime = gpGlobals->time;
	g_lastSave = gpGlobals->time;
	g_loaded = false;
	g_keyValid = false;
	if( !MultiplayerGame())
		return;		// single-player: no file is read or written
	const char *result = "none";
	if( !KeyFor( g_map ))
		result = "no-bsp";
	else
	{
		char path[128];
		Path( path, sizeof( path ));
		std::vector<uint8_t> buf;
		if( fs::LoadFileToBuffer( path, buf ) && !buf.empty())
		{
			const char *why = nullptr;
			if( g_store.Parse( buf.data(), buf.size(), g_map, g_bspSize, g_bspHash, &why ))
				result = "valid";
			else
			{
				result = "discarded";
				ALERT( at_console, "TFCLIMB discard map=%s why=%s\n", g_map, why ? why : "?" );
			}
		}
	}
	g_loaded = true;
	g_savedRev = g_store.Revision();
	ALERT( at_console, "TFCLIMB load map=%s result=%s links=%d trips=%d walk=%.2f\n", g_map, result, g_store.LinkCount(), g_store.TripCount(), g_store.WalkFactor());
}

bool tf_nav_climb::Save( void )
{
	if( !g_loaded || !g_keyValid || !g_map[0] || !MultiplayerGame())
		return false;
	const std::vector<uint8_t> bytes = g_store.Serialize( g_map, g_bspSize, g_bspHash );
	char path[128];
	Path( path, sizeof( path ));
	fs::File f( path, "wb" );
	if( !f.IsOpen())
		return false;
	const int32_t wrote = f.Write( (void *)bytes.data(), (int32_t)bytes.size());
	f.Close();
	if( wrote != (int32_t)bytes.size())
		return false;
	g_savedRev = g_store.Revision();
	g_lastSave = gpGlobals->time;
	ALERT( at_console, "TFCLIMB save map=%s links=%d trips=%d bytes=%d\n", g_map, g_store.LinkCount(), g_store.TripCount(), (int)bytes.size());
	return true;
}

void tf_nav_climb::LevelShutdown( void )
{
	if( g_loaded && g_store.Revision() != g_savedRev )
		Save();
	g_loaded = false;
	g_keyValid = false;
	g_map[0] = 0;
	g_plans.clear();
	g_claims.clear();
	g_enumerated = false;
	g_store.Clear();
}

void tf_nav_climb::StartFrame( void )
{
	if( !g_map[0] )
		return;
	const float now = gpGlobals->time;
	const float dt = now - g_lastTime;
	g_lastTime = now;
	if( dt > 0.0f && dt < 1.0f )
	{
		if( tf_build::kTestBuild )
			g_store.SetHalfLife( tf_dev_climblearn_halflife.value > 0.0f ? tf_dev_climblearn_halflife.value : 0.0f );
		g_store.Advance( (double)dt );
	}
	if( g_loaded && g_store.Revision() != g_savedRev && now - g_lastSave >= kAutosaveS )
		Save();
	// the plans: all tight links of the graph once a Zombie match runs (or the test command asks), one lateral offset per frame
	if( !tf_nav_world::Loaded() || !MultiplayerGame() )
		return;
	if( tf_nav_world::Generation() != g_gen )
		g_enumerated = false;
	if( !g_enumerated && ( tf_zombie_server::MatchOn()
#ifdef TF_DEV_TESTS
		|| true
#endif
		))
	{
		g_plans.clear();
		Enumerate();
	}
	for( auto &kv : g_plans )
	{
		PlanEntry &e = kv.second;
		if( e.done )
			continue;
		if( !e.t0 )
			e.t0 = clock();
		if( e.builder.Step())
		{
			e.plan = e.builder.Result();
			e.done = true;
			e.ms = (float)( clock() - e.t0 ) * 1000.0f / (float)CLOCKS_PER_SEC;
			const tf_nav::Graph &g = tf_nav_world::Graph();
			ALERT( at_console, "TFCLIMB plan from=%d to=%d valid=%d offset=%.0f speed=%.0f window=%.0f..%.0f width=%.0f flights=%d ms=%.1f at=(%.0f %.0f %.0f)\n", e.from, e.to, e.plan.valid ? 1 : 0, e.plan.offsetU, e.plan.speedU, e.plan.nearU, e.plan.farU,
				e.plan.valid ? e.plan.farU - e.plan.nearU : 0.0f, e.builder.Flights(), e.ms, g.At( e.to ).floor.x, g.At( e.to ).floor.y, g.At( e.to ).floor.z );
			ALERT( at_console, "TFCLIMB plan-use from=%d to=%d own-line=%.0f needed=%d\n", e.from, e.to, e.plan.ownLineU, tf_nav::PlanNeeded( e.plan ) ? 1 : 0 );
		}
		break;		// one step per frame
	}
}

#ifdef TF_DEV_TESTS
void tf_nav_climb::Reset( void )
{
	g_store.Clear();
	g_store.SetHalfLife( tf_dev_climblearn_halflife.value > 0.0f ? tf_dev_climblearn_halflife.value : 0.0f );
	g_savedRev = 0xffffffffu;
	ALERT( at_console, "TFCLIMB reset map=%s\n", g_map );
}
void tf_nav_climb::Reload( void ) { const std::string m = g_map; LevelInit( m.c_str()); }
int tf_nav_climb::PlansDone( void )
{
	int n = 0;
	for( const auto &kv : g_plans ) n += kv.second.done ? 1 : 0;
	return n;
}
bool tf_nav_climb::KeyValid( void ) { return g_keyValid; }
void tf_nav_climb::Print( void )
{
	ALERT( at_console, "TFCLIMB info map=%s links=%d trips=%d walk=%.2f plans=%d/%d play=%.0fs\n", g_map, g_store.LinkCount(), g_store.TripCount(), g_store.WalkFactor(), PlansDone(), (int)g_plans.size(), g_store.Now());
}
void tf_nav_climb::CommandPlan( int from, int to )
{
	const PlanState st = State( from, to );
	if( st == PlanState::NotTight )
	{
		ALERT( at_console, "TFCLIMB plan from=%d to=%d not-tight\n", from, to );
		return;
	}
	const PlanEntry &e = g_plans[Key( from, to )];
	ALERT( at_console, "TFCLIMB plan-info from=%d to=%d state=%s valid=%d offset=%.0f speed=%.0f window=%.0f..%.0f width=%.0f ms=%.1f\n", from, to, st == PlanState::Pending ? "pending" : "done", e.plan.valid ? 1 : 0, e.plan.offsetU, e.plan.speedU, e.plan.nearU, e.plan.farU, e.plan.valid ? e.plan.farU - e.plan.nearU : 0.0f, e.ms );
}
#endif
