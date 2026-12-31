/*
tf_nav_world.cpp - Tactical Force P14b: the server adapter of the common waypoint navigation (see tf_nav_world.h)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/source/waypoint.cpp (Waypoint::IsNodeReachable) and
SyPB_BOT/source/navigate.cpp (Bot::IsDeadlyDrop), re-expressed as hull probes and a drop test on the derived floor points.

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
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_pwf.h"
#include "nav/tf_nav_debug.h"
#include "nav/tf_navmesh_world.h"
#include "nav/tf_navmesh_debug.h"
#include "nav/tf_nav_learn.h"
#include "nav/tf_nav_climb_server.h"
#include "nav/tf_nav_noprogress.h"
#include "weapons/tf_speed.h"
#include <chrono>
#include "npc/tf_npc_break_server.h"
#include "npc/tf_npc_spawner.h"
#include <map>
#include <vector>
#include <string.h>
#include <stdlib.h>

using namespace tf_nav;

// The test build registers these (an unregistered cvar_t keeps value 0, which the code below never reads in a real build)
cvar_t tf_nav_on = { "tf_nav", "1", FCVAR_SERVER };					// 0 = agents get "not loaded"
cvar_t tf_nav_show = { "tf_nav_show", "0", FCVAR_SERVER };			// 1 nodes + links near the host, 2 + colours and blocked links
cvar_t tf_nav_show_radius = { "tf_nav_show_radius", "800", FCVAR_SERVER };	// u (100..4096)
cvar_t tf_nav_debug = { "tf_nav_debug", "0", FCVAR_SERVER };		// 1 path results, 2 follower steps

namespace
{
const int kSearchesPerFrame = 8;
const int kLearnFailures = 2;

tf_nav::Graph g_graph;
tf_nav::LinkBlockers g_blockers;
float g_nextBlockerCheck = 0.0f;
bool g_loaded = false;
SearchScratch *g_scratch = nullptr;
int g_searches = 0;
bool g_building = false;
int g_generation = 0;
tf_nav_source::Source g_source = tf_nav_source::Source::None;
tf_navmesh_compile::CompileReport g_report;
tf_nav::NoProgressLedger g_noProgress;		// P15cg.1: the bots that made no progress on a link (two different bots close it for the map)
tf_nav::NoProgressLedger g_stuckBots;		// P15cg.1: the bots that reported a link stuck (the short rule): two different bots count as two failures
// P15cm.7c (H50): a link the hostages failed twice used to be closed for the whole map: the hostage room's only exit, closed for good, stranded every later hostage there (cs_italy, evidence).
// The blocks of the hostage ability set now end after kHostageBlockSeconds (the next hostage tries the link again); the blocks of every other ability set are unchanged.
constexpr AbilityMask kHostageLearnMask = 0x4f;				// tf_hostage_rules::kAbilityHostage (walk, run, crouch, jump, drop)
constexpr float kHostageBlockSeconds = 45.0f;
std::map<size_t, float> g_hostageBlockAt;					// link index (from * kMaxLinks + slot) -> when it was closed (hostage ability set only)
std::map<AbilityMask, std::vector<uint8_t>> g_learned;		// per ability mask: failures per from * kMaxLinks + slot

tf_nav::Vec3 V( const Vector &v ) { return MakeVec3( v.x, v.y, v.z ); }

bool Enabled( void ) { return !tf_build::kTestBuild || tf_nav_on.value != 0.0f; }
int DebugLvl( void ) { return tf_build::DebugLevel( &tf_nav_debug ); }

class HullReach : public IReachProbe
{
public:
	edict_t *agent = nullptr;
	bool forceDuck = false;		// P14r fix: the crouched hull whatever the agent's stance (a crouch-capable agent looking for the node next to a crouch-only spot)
	bool Direct( const tf_nav::Vec3 &from, const tf_nav::Vec3 &to ) const override
	{
		// P15cm.7d (H51): a body narrower than the human hull (the hostage, 20 u wide against 32) is probed with its own hull. With the human hull a hostage that stood within 16 u of a wall (a walk along an alley
		// wall, a push by a crowd, a landing) had a solid start for every node around: "no node reachable", a permanent no-route wait (cs_italy: from=-1 for a minute at one spot of an open alley)
		if( agent && !forceDuck && !( agent->v.flags & FL_CLIENT ) && ( agent->v.maxs.x - agent->v.mins.x ) < 28.0f && ( agent->v.maxs.z - agent->v.mins.z ) > 50.0f )
		{
			const float h = -agent->v.mins.z + kStepHeight;
			const Vector o( from.x, from.y, from.z + h ), e( to.x, to.y, to.z + h );
			TraceResult tr;
			TRACE_MONSTER_HULL( agent, o, e, ignore_monsters, agent, &tr );
			return !tr.fAllSolid && !tr.fStartSolid && tr.flFraction >= 1.0f;
		}
		// the human hull is centred 36 u above the feet; lift it one step so stairs do not block the trace
		// P14r: a crouched agent (a ducked player-model NPC: a 36 u high box) walks with the duck hull, centred 18 u above the feet
		const bool ducked = forceDuck || ( agent && ( agent->v.maxs.z - agent->v.mins.z ) < 50.0f && ( agent->v.maxs.z - agent->v.mins.z ) > 20.0f );
		const float lift = ( ducked ? kCrouchOffset : kStandOffset ) + kStepHeight;
		const Vector a( from.x, from.y, from.z + lift ), b( to.x, to.y, to.z + lift );
		TraceResult tr;
		UTIL_TraceHull( a, b, ignore_monsters, ducked ? head_hull : human_hull, agent, &tr );
		return !tr.fAllSolid && !tr.fStartSolid && tr.flFraction >= 1.0f;
	}
};
HullReach g_probe;

class LearnedFilter : public IEdgeFilter
{
public:
	AbilityMask mask = 0;
	const EdgeBlacklist *own = nullptr;
	float now = 0.0f;
	bool ignoreLearned = false;		// P15cg.1: a fresh attempt ignores the map-wide blocks
	bool Allowed( int from, int slot ) const override
	{
		if( !ignoreLearned && tf_nav_world::LinkBlocked( mask, from, slot ))
			return false;
		if( own && own->Blocked( from, g_graph.At( from ).links[slot].to, now ))
			return false;
		return true;
	}
};
LearnedFilter g_filter;

// P14g: without an agent view the breakable links are closed
class ClearOnlyCost : public ILinkCost
{
public:
	bool Allowed( int from, int slot ) const override
	{
		Blocker b;
		return !g_blockers.Get( from, slot, b );
	}
	float ExtraCost( int, int ) const override { return 0.0f; }
};
ClearOnlyCost g_clearOnly;

// The entity a human hull walking the link from -> to would run into, when it is the only thing in the way and qualifies as a breakable.
// A second trace ignoring that entity must reach the end, otherwise the world (or another obstacle) blocks the link too.
CBaseEntity *BreakableOnLink( int from, int slot )
{
	const Node &a = g_graph.At( from );
	const Node &b = g_graph.At( a.links[slot].to );
	const float lift = kStandOffset + kStepHeight;
	const Vector p0( a.floor.x, a.floor.y, a.floor.z + lift ), p1( b.floor.x, b.floor.y, b.floor.z + lift );
	TraceResult tr;
	UTIL_TraceHull( p0, p1, ignore_monsters, human_hull, nullptr, &tr );
	if( tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f || FNullEnt( tr.pHit ))
		return nullptr;
	CBaseEntity *e = CBaseEntity::Instance( tr.pHit );
	if( !e || !tf_npc_break::Qualifies( tf_npc_break_server::InfoOf( e ), tf_npc_spawner::BreakMaxHealth()))
		return nullptr;
	TraceResult again;
	UTIL_TraceHull( p0, p1, ignore_monsters, human_hull, tr.pHit, &again );
	if( again.fStartSolid || again.fAllSolid || again.flFraction < 1.0f )
		return nullptr;
	return e;
}

// P15cm.9: a walk-through door within kDoorNear of either end of the link (its box grown by that much): a stuck report there is a door swinging onto the walker, not a wall; it is not learned
// (cs_militia mesh: two bots stuck beside a door closed the link for the map and two hostages had no route for the rest of the match)
bool DoorNearLink( int from, int slot )
{
	const float kDoorNear = 80.0f;
	const Node &a = g_graph.At( from );
	const Node &b = g_graph.At( a.links[slot].to );
	for( const char *cls : { "func_door", "func_door_rotating" } )
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
		{
			if( !tf_navmesh_world::WalkThroughDoor( e->edict()))
				continue;
			const Vector lo = e->pev->absmin - Vector( kDoorNear, kDoorNear, kDoorNear ), hi = e->pev->absmax + Vector( kDoorNear, kDoorNear, kDoorNear );
			for( const Node *n : { &a, &b } )
				if( n->floor.x >= lo.x && n->floor.x <= hi.x && n->floor.y >= lo.y && n->floor.y <= hi.y && n->floor.z + 36.0f >= lo.z && n->floor.z + 36.0f <= hi.z )
					return true;
		}
	return false;
}

bool IsWater( const Vector &p )
{
	const int c = UTIL_PointContents( p );
	return c <= CONTENTS_WATER && c >= CONTENTS_LAVA;
}

// A link is a drop when the floor along it falls away by more than a step between two samples 16 u apart (a ledge, not a slope or
// stairs): the agent would have to walk off an edge. Re-expresses SyPB's Bot::IsDeadlyDrop as a floor walk along the link.
bool LinkDrops( const Node &a, const Node &b )
{
	const float dx = b.floor.x - a.floor.x, dy = b.floor.y - a.floor.y;
	const float len = sqrtf( dx * dx + dy * dy );
	int steps = (int)ceilf( len / 16.0f );
	if( steps < 1 )
		steps = 1;
	if( steps > 64 )
		steps = 64;
	float prevZ = a.floor.z;
	for( int k = 1; k <= steps; k++ )
	{
		const float t = (float)k / (float)steps;
		const float x = a.floor.x + dx * t, y = a.floor.y + dy * t;
		TraceResult tr;
		UTIL_TraceLine( Vector( x, y, prevZ + kStepHeight ), Vector( x, y, prevZ - kStepHeight - 1.0f ), ignore_monsters, nullptr, &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			continue;						// inside a wall or a thin brush: no verdict for this sample
		if( tr.flFraction >= 1.0f )
			return true;					// no floor within a step below: the edge of a drop
		prevZ = tr.vecEndPos.z;
	}
	return false;
}

// floor point by a trace down from the waypoint, water test, drop links
void Derive( void )
{
	for( int i = 0; i < g_graph.Count(); i++ )
	{
		Node &n = g_graph.Mutable( i );
		const Vector o( n.origin.x, n.origin.y, n.origin.z );
		TraceResult tr;
		UTIL_TraceLine( o, o - Vector( 0, 0, 96 ), ignore_monsters, nullptr, &tr );
		if( !tr.fAllSolid && !tr.fStartSolid && tr.flFraction < 1.0f )
			n.floor = V( tr.vecEndPos );
		else
			n.derived |= kDerivedNoFloor;
		if( IsWater( Vector( n.floor.x, n.floor.y, n.floor.z + 8.0f )) || IsWater( o ))
			n.derived |= kDerivedInWater;
	}
	for( int i = 0; i < g_graph.Count(); i++ )
	{
		Node &n = g_graph.Mutable( i );
		for( int s = 0; s < n.linkCount; s++ )
		{
			Link &l = n.links[s];
			if( !( l.flags & ( kLinkJump | kLinkDouble )) && LinkDrops( n, g_graph.At( l.to )))
				l.derived |= kLinkDerivedDrop;
		}
	}
}

int DropCount( void )
{
	int c = 0;
	for( int i = 0; i < g_graph.Count(); i++ )
		for( int s = 0; s < g_graph.At( i ).linkCount; s++ )
			if( g_graph.At( i ).links[s].derived & kLinkDerivedDrop )
				c++;
	return c;
}
}

namespace tf_nav_world
{
Vector ToVector( const tf_nav::Vec3 &v ) { return Vector( v.x, v.y, v.z ); }
tf_nav::Vec3 FromVector( const Vector &v ) { return V( v ); }

bool Loaded( void ) { return g_loaded && Enabled(); }
const tf_nav::Graph &Graph( void ) { return g_graph; }

const tf_nav::IReachProbe &HullProbe( edict_t *agent )
{
	g_probe.agent = agent;
	return g_probe;
}

bool TakeoffReady( edict_t *agent, const Vector &feet, const Vector &target, bool crouchJump, bool findLedgeTop, float runSpeed )
{
	Vector d( target.x - feet.x, target.y - feet.y, 0.0f );
	const float dist = d.Length();
	if( dist < 1.0f )
		return true;
	d = d * ( 1.0f / dist );
	const float rise = target.z > feet.z ? target.z - feet.z : 0.0f;
	TraceResult tr;
	const Vector a0( feet.x, feet.y, feet.z + kStepHeight + 1.0f + kStandOffset );
	const float rise0 = target.z > feet.z ? target.z - feet.z : 0.0f;
	if( findLedgeTop && dist > tf_nav::kTakeoffNear )
	{
		// P15cg.1: look for the real top of the ledge (the node may hang in the air over a lip higher than its floor says)
		const float reach = crouchJump ? tf_nav::kJumpReachCrouch : tf_nav::kJumpReachStand;
		if( rise0 + 2.0f <= reach )
		{
			const float gravity = CVAR_GET_FLOAT( "sv_gravity" );
			const float speed = runSpeed > tf_speed::kMinMaxSpeed ? runSpeed : tf_speed::kMinMaxSpeed;
			UTIL_TraceHull( a0, a0 + d * tf_nav::kLedgeLookMax, ignore_monsters, human_hull, agent, &tr );
			const bool hit = tr.fStartSolid || tr.flFraction < 1.0f;
			if( !hit )
				return false;							// no ledge face within reach yet: walk on
			const float gap = tr.fStartSolid ? 0.0f : tr.flFraction * tf_nav::kLedgeLookMax;
			float heights[16];
			const int nH = tf_nav::LedgeHeights( rise0, crouchJump, heights, 16 );
			for( int i = 0; i < nH; i++ )
			{
				const Vector c( feet.x, feet.y, feet.z + heights[i] + kStandOffset );
				UTIL_TraceHull( c, c + d * ( gap + tf_nav::kTakeoffProbe ), ignore_monsters, human_hull, agent, &tr );
				if( !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 1.0f )
					return tf_nav::TakeoffAtLedge( gap, heights[i] - 2.0f, crouchJump, gravity, speed );
			}
			// nothing clear up to the reach: the old rule decides
		}
	}
	const float look = tf_nav::TakeoffProbeDistance( rise0, crouchJump, CVAR_GET_FLOAT( "sv_gravity" ), tf_speed::kBaseMaxSpeed );
	UTIL_TraceHull( a0, a0 + d * look, ignore_monsters, human_hull, agent, &tr );
	const bool wall = tr.fStartSolid || tr.flFraction < 1.0f;
	const Vector b0( feet.x, feet.y, feet.z + rise + 2.0f + kStandOffset );
	UTIL_TraceHull( b0, b0 + d * tf_nav::kTakeoffProbe, ignore_monsters, human_hull, agent, &tr );
	const bool clear = !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 1.0f;
	return tf_nav::TakeoffNow( dist, wall, clear );
}

void LevelShutdown( void )
{
	tf_nav_learn::LevelShutdown();		// P15cb.5: saves what was learned
	tf_nav_climb::LevelShutdown();		// P15ci.5d: saves what the zombie-match bots learned of the climbs
	tf_navmesh_world::Abort();			// P15cb.2: a map change during a build drops the job; nothing is written
	tf_navmesh_world::ClearCurrentMesh();
	g_graph.Clear();
	g_blockers.Clear();
	g_loaded = false;
	g_building = false;
	g_source = tf_nav_source::Source::None;
	g_report = tf_navmesh_compile::CompileReport();
	g_learned.clear();
	g_hostageBlockAt.clear();
	g_noProgress.Clear();
	g_stuckBots.Clear();
	if( g_scratch )
	{
		DestroyScratch( g_scratch );
		g_scratch = nullptr;
	}
}

tf_nav_source::Source Source( void ) { return g_source; }
bool Building( void ) { return g_building; }
int Generation( void ) { return g_generation; }
const tf_navmesh_compile::CompileReport &MeshReport( void ) { return g_report; }

// the graph is ready: derive what needs the engine, scan the breakables, tell the world
static void GraphReady( void )
{
	Derive();
	g_scratch = CreateScratch();
	g_loaded = true;
	tf_nav_world::ScanBreakables();
	g_generation++;
}

bool LoadFromMesh( const tf_navmesh::Mesh &m )
{
	tf_navmesh_compile::CompileParams cp;
	cp.maxNodes = tf_navmesh_world::MaxNodes();
	cp.spotNodes = true;			// P15cb.3: a cover or sniper spot is its own camp / sniper node
	if( !tf_navmesh_compile::Compile( m, cp, &tf_nav_world::HullProbe( nullptr ), g_graph, g_report ))
	{
		g_graph.Clear();
		return false;
	}
	if( g_scratch )
	{
		DestroyScratch( g_scratch );
		g_scratch = nullptr;
	}
	tf_navmesh_world::SetCurrentMesh( m );
	GraphReady();
	return true;
}

static void LogMeshReady( const char *map, const char *what, const tf_navmesh::Mesh &m, const char *cache, double seconds, double worstMs )
{
	const tf_navmesh_compile::CompileReport &r = g_report;
	int jump = 0, drop = 0, cjump = 0, crouch = 0, water = 0;
	for( const tf_navmesh::Connection &c : m.conns )
	{
		if( c.kind == tf_navmesh::ConnKind::JumpUp ) jump++;
		else if( c.kind == tf_navmesh::ConnKind::Drop ) drop++;
		else if( c.kind == tf_navmesh::ConnKind::CrouchJump ) cjump++;
	}
	for( const tf_navmesh::Area &a : m.areas )
	{
		if( a.attrs & tf_navmesh::kAreaCrouch ) crouch++;
		if( a.attrs & tf_navmesh::kAreaWater ) water++;
	}
	ALERT( at_console, "TFNAV mesh %s map=%s areas=%d nodes=%d links=%d jump=%d cjump=%d drop=%d ladder=%d crouch=%d water=%d spots=%d samples=%d truncated=%d coarsened=%d portals=%d anchors=%d anchorsSkipped=%d portalsSkipped=%d nodesSkipped=%d spotNodes=%d spotNodesSkipped=%d camp=%d sniper=%d droppedLinks=%d seconds=%.3f worstStepMs=%.2f cache=%s\n",
		what, map, (int)m.areas.size(), r.nodes, r.links, jump, cjump, drop, (int)m.ladders.size(), crouch, water, (int)m.spots.size(),
		m.stats.samples, m.stats.truncated, r.coarsened, r.portals, r.anchors, r.anchorsSkipped, r.portalsSkipped, r.nodesSkipped, r.spotNodes, r.spotNodesSkipped, r.campNodes, r.sniperNodes, r.droppedLinks, seconds, m.stats.spotSeconds, worstMs, cache );
	if( r.nodesSkipped > 0 || r.anchorsSkipped > 0 || r.portalsSkipped > 0 || r.spotNodesSkipped > 0 )
		ALERT( at_console, "TFNAV mesh limit map=%s limit=%d wanted=%d nodes=%d nodesSkipped=%d anchorsSkipped=%d portalsSkipped=%d\n", map, tf_navmesh_world::MaxNodes(), r.wanted, r.nodes, r.nodesSkipped, r.anchorsSkipped, r.portalsSkipped );
}

// the build ended (Done or Failed): compile, save the cache, log
static void FinishBuild( const char *map )
{
	g_building = false;
	if( !tf_navmesh_world::BuildSucceeded())
	{
		const tf_navmesh_gen::FailWhy why = tf_navmesh_world::BuildFailure();
		ALERT( at_console, "TFNAV mesh failed map=%s reason=%s\n", map, why == tf_navmesh_gen::FailWhy::NoSeed ? "no-seed" : ( why == tf_navmesh_gen::FailWhy::Empty ? "empty" : "aborted" ));
		tf_navmesh_world::Abort();
		return;
	}
	tf_navmesh::Mesh mesh = tf_navmesh_world::BuildResult();
	mesh.stats.seconds = (float)tf_navmesh_world::BuildSeconds();
	const double secs = tf_navmesh_world::BuildSeconds(), worst = tf_navmesh_world::WorstStepMs();
	tf_navmesh_world::Abort();
	if( !LoadFromMesh( mesh ))
	{
		ALERT( at_console, "TFNAV mesh failed map=%s reason=empty-graph\n", map );
		return;
	}
	const bool wrote = tf_navmesh_world::WriteCache( map, mesh );
	LogMeshReady( map, "ready", mesh, wrote ? "written" : "write-failed", secs, worst );
}

static const char *PwfText( tf_nav_source::PwfState s, bool ignored, const char *err, char *buf, int size )
{
	if( ignored ) return "ignored";
	if( s == tf_nav_source::PwfState::Invalid ) { snprintf( buf, size, "invalid:%s", err ); return buf; }
	return tf_nav_source::PwfName( s );
}

static void InitLevel( bool forceGenerate )
{
	LevelShutdown();
	g_searches = 0;
	const char *map = STRING( gpGlobals->mapname );
	using namespace tf_nav_source;

	// 1. the waypoint file, exactly as before
	char path[128];
	snprintf( path, sizeof( path ), "maps/%s.pwf", map );
	std::vector<uint8_t> buf;
	PwfState pwf = PwfState::Missing;
	tf_nav_pwf::Header h = {};
	tf_nav_pwf::LoadError err = tf_nav_pwf::LoadError::None;
	if( fs::LoadFileToBuffer( path, buf ) && !buf.empty())
	{
		err = tf_nav_pwf::Parse( buf.data(), buf.size(), map, g_graph, &h );
		if( err == tf_nav_pwf::LoadError::None )
			pwf = PwfState::Valid;
		else
		{
			pwf = PwfState::Invalid;
			g_graph.Clear();
		}
	}
	const bool ignorePwf = ( tf_navmesh_world::IgnorePwf() || forceGenerate ) && pwf == PwfState::Valid;
	const bool meshAllowed = Enabled() && ( tf_navmesh_world::MeshEnabled() || forceGenerate );

	// 2. the cache, only when the choice needs it (D2: a map with waypoints never touches its .tfnav)
	CacheState cache = CacheState::NotRead;
	tf_navmesh::Mesh cached;
	tf_navmesh_file::Why why = tf_navmesh_file::Why::None;
	bool bspOk = true;
	if( NeedsCache( pwf, meshAllowed, ignorePwf ))
	{
		bspOk = tf_navmesh_world::PrepareKey( map );
		cache = ( bspOk && !forceGenerate ) ? tf_navmesh_world::ReadCache( map, cached, &why ) : CacheState::Missing;
	}
	Inputs in = { pwf, cache, meshAllowed && bspOk, ignorePwf };
	if( forceGenerate && cache == CacheState::Valid )
		in.cache = CacheState::Missing;
	g_source = Choose( in );

	char pwfBuf[64], cacheBuf[64];
	const char *cacheText = CacheName( cache );
	if( cache == CacheState::Stale || cache == CacheState::Corrupt )
	{
		snprintf( cacheBuf, sizeof( cacheBuf ), "%s:%s", CacheName( cache ), tf_navmesh_file::WhyName( why ));
		cacheText = cacheBuf;
	}
	ALERT( at_console, "TFNAV source=%s map=%s pwf=%s cache=%s%s\n", Name( g_source ), map,
		PwfText( pwf, ignorePwf, tf_nav_pwf::LoadErrorName( err ), pwfBuf, sizeof( pwfBuf )), cacheText, bspOk ? "" : " bsp=unreadable" );

	switch( g_source )
	{
	case Source::Waypoints:
	{
		GraphReady();
		const LoadReport r = g_graph.Report();
		ALERT( at_console, "TFNAV load map=%s nodes=%d links=%d jump=%d crouch=%d ladder=%d lift=%d water=%d noFloor=%d ignored=%d drop=%d author=\"%s\"\n",
			map, r.nodes, r.links, r.jump, r.crouch, r.ladder, r.lift, r.water, r.noFloor, r.ignoredLinks, DropCount(), h.author );
		break;
	}
	case Source::MeshCache:
	{
		g_graph.Clear();
		const double t0 = std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count();
		if( !LoadFromMesh( cached ))
		{
			ALERT( at_console, "TFNAV mesh failed map=%s reason=empty-graph\n", map );
			g_source = Source::None;
			break;
		}
		const double t1 = std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count();
		LogMeshReady( map, "loaded", cached, "valid", t1 - t0, 0.0 );
		break;
	}
	case Source::MeshGenerate:
	{
		g_graph.Clear();
		const char *reason = forceGenerate ? "forced" : ( cache == CacheState::Stale ? "stale" : ( cache == CacheState::Corrupt ? "corrupt" : "no-cache" ));
		tf_navmesh_world::BeginBuild( map, reason );
		g_building = tf_navmesh_world::Building();
		if( !g_building )
		{
			FinishBuild( map );			// it failed at once (no seed): one failed line
			break;
		}
		const double inlineBudget = forceGenerate ? 1.0e9 : tf_navmesh_world::LoadBudgetSeconds();
		if( tf_navmesh_world::StepBuild( inlineBudget ))
			FinishBuild( map );
		else
			ALERT( at_console, "TFNAV mesh building map=%s phase=%s (continues in the background)\n", map, tf_navmesh_gen::PhaseName( tf_navmesh_world::BuildPhase()));
		break;
	}
	case Source::None:
		if( pwf == PwfState::Invalid )
			ALERT( at_console, "TFNAV load map=%s result=%s\n", map, tf_nav_pwf::LoadErrorName( err ));
		else if( pwf == PwfState::Missing )
			ALERT( at_console, "TFNAV load map=%s result=missing\n", map );
		g_graph.Clear();
		break;
	}
}

void LevelInit( void )
{
	InitLevel( false );
	tf_nav_learn::LevelInit( STRING( gpGlobals->mapname ));		// P15cb.5
	tf_nav_climb::LevelInit( STRING( gpGlobals->mapname ));		// P15ci.5d
}

#ifdef TF_DEV_TESTS
void RebuildNow( void ) { InitLevel( true ); }
#endif

int NearestReachableNode( const Vector &feet, tf_nav::AbilityMask m, edict_t *agent )
{
	if( !Loaded())
		return -1;
	int cand[8];
	const int n = g_graph.NearestCandidates( V( feet ), m, 512.0f, cand, 8 );
	g_probe.agent = agent;
	for( int i = 0; i < n; i++ )
	{
		tf_nav::Vec3 to = g_graph.At( cand[i] ).floor;
		to.z += 1.0f;
		if( g_probe.Direct( V( feet ), to ))
			return cand[i];
	}
	// P14r fix (2026-12-02, human report): a target in a spot only a crouched body fits in had no reachable node for a standing agent (the probe used its
	// standing hull), so there was no path at all and the zombies stood far away facing it. An agent that can crouch may reach it crouched.
	if( m & kAbilityCrouchMove )
	{
		g_probe.forceDuck = true;
		int found = -1;
		for( int i = 0; i < n && found < 0; i++ )
		{
			tf_nav::Vec3 to = g_graph.At( cand[i] ).floor;
			to.z += 1.0f;
			if( g_probe.Direct( V( feet ), to ))
				found = cand[i];
		}
		g_probe.forceDuck = false;
		if( found >= 0 && DebugLvl() >= 1 )
			ALERT( at_console, "TFNAV nearest node=%d reached crouched\n", found );
		return found;
	}
	return -1;
}

namespace
{
// P15cb.5: the caller's link cost plus the learned danger of the agent's team
class DangerCost : public tf_nav::ILinkCost
{
public:
	DangerCost( const tf_nav::ILinkCost *inner, int team ) : m_inner( inner ), m_team( team ) {}
	bool Allowed( int from, int slot ) const override { return m_inner->Allowed( from, slot ); }
	float ExtraCost( int from, int slot ) const override { return m_inner->ExtraCost( from, slot ) + tf_nav_learn::LinkExtra( from, slot, m_team ); }
private:
	const tf_nav::ILinkCost *m_inner;
	int m_team;
};
}

#ifdef TF_DEV_TESTS
void ResetSearchBudget( void ) { g_searches = 0; }
#endif
// P15cx.2: the one-time route search of a hostage round (a main route and up to ten candidates) needs more than one frame's searches: the next `count` searches of this frame are allowed
void GrantSearches( int count )
{
	if( count > 0 && g_searches > kSearchesPerFrame - count )
		g_searches = kSearchesPerFrame - count;
}

tf_nav::SearchResult FindPath( int from, int to, tf_nav::AbilityMask m, const tf_nav::EdgeBlacklist *own, float now, tf_nav::Path &out, const tf_nav::ILinkCost *cost, int dangerTeam, bool ignoreLearned )
{
	out.count = 0;
	out.cost = 0.0f;
	if( !Loaded() || !g_scratch )
		return SearchResult::Disabled;
	if( g_searches >= kSearchesPerFrame )
		return SearchResult::Busy;
	g_searches++;
	g_filter.mask = m;
	g_filter.own = own;
	g_filter.now = now;
	g_filter.ignoreLearned = ignoreLearned;
	const tf_nav::ILinkCost *base = cost ? cost : &g_clearOnly;
	const DangerCost danger( base, dangerTeam );
	const SearchResult r = tf_nav::FindPath( g_graph, from, to, m, &g_filter, tf_nav_learn::CostEnabled() && dangerTeam != tf_nav_danger::kNoDanger ? &danger : base, *g_scratch, out );
	if( DebugLvl() >= 1 )
	{
		char abil[64];
		FormatAbilities( m, abil, sizeof( abil ));
		ALERT( at_console, "TFNAV path from=%d to=%d abilities=%s result=%s nodes=%d cost=%.0f\n", from, to, abil, SearchResultName( r ), out.count, out.cost );
	}
#ifdef TF_DEV_TESTS
	if( r == SearchResult::Found )
		tf_nav_draw::SetPath( out, gpGlobals->time );
#endif
	return r;
}

tf_nav::SearchResult FindPathToAny( int from, const unsigned char *goal, tf_nav::AbilityMask m, const tf_nav::EdgeBlacklist *own, float now, tf_nav::Path &out, const tf_nav::ILinkCost *cost, int dangerTeam )
{
	out.count = 0;
	out.cost = 0.0f;
	if( !Loaded() || !g_scratch )
		return SearchResult::Disabled;
	if( g_searches >= kSearchesPerFrame )
		return SearchResult::Busy;
	g_searches++;
	g_filter.mask = m;
	g_filter.own = own;
	g_filter.now = now;
	g_filter.ignoreLearned = false;
	const tf_nav::ILinkCost *base = cost ? cost : &g_clearOnly;
	const DangerCost danger( base, dangerTeam );
	const SearchResult r = tf_nav::FindPathToAny( g_graph, from, goal, m, &g_filter, tf_nav_learn::CostEnabled() && dangerTeam != tf_nav_danger::kNoDanger ? &danger : base, *g_scratch, out );
	if( DebugLvl() >= 1 )
		ALERT( at_console, "TFNAV path-any from=%d result=%s nodes=%d cost=%.0f\n", from, SearchResultName( r ), out.count, out.cost );
	return r;
}

bool LinkBlocked( tf_nav::AbilityMask m, int from, int slot )
{
	auto it = g_learned.find( m );
	if( it == g_learned.end() || from < 0 || slot < 0 || slot >= kMaxLinks )
		return false;
	const size_t idx = (size_t)from * kMaxLinks + slot;
	if( !( idx < it->second.size() && it->second[idx] >= kLearnFailures ))
		return false;
	if( m == kHostageLearnMask )
	{
		auto at = g_hostageBlockAt.find( idx );
		if( at == g_hostageBlockAt.end())
			g_hostageBlockAt[idx] = gpGlobals->time;		// closed by a path that did not note the time: it starts now
		else if( gpGlobals->time - at->second >= kHostageBlockSeconds )
		{
			it->second[idx] = 0;
			g_hostageBlockAt.erase( at );
			ALERT( at_console, "TFNAV unblocked from=%d slot=%d abilities=hostage after=%.0fs\n", from, slot, kHostageBlockSeconds );
			return false;
		}
	}
	return true;
}

bool LinkBlockedForAny( int from, int slot )
{
	for( const auto &kv : g_learned )
		if( LinkBlocked( kv.first, from, slot ))
			return true;
	return false;
}

int ForgetNear( const Vector &pos, float radius, int *nodes, int maxNodes, int &nodeCount )
{
	nodeCount = 0;
	if( !g_loaded )
		return 0;
	const Vec3 p = V( pos );
	const int count = g_graph.Count();
	std::vector<uint8_t> nearMask( (size_t)count, 0 );
	for( int i = 0; i < count; i++ )
		if( Dist3( g_graph.At( i ).floor, p ) <= radius )
		{
			nearMask[i] = 1;
			if( nodeCount < maxNodes )
				nodes[nodeCount++] = i;
		}
	int cleared = 0;
	for( auto &kv : g_learned )
	{
		std::vector<uint8_t> &t = kv.second;
		for( int from = 0; from < count; from++ )
		{
			const Node &n = g_graph.At( from );
			for( int s = 0; s < n.linkCount; s++ )
			{
				const size_t idx = (size_t)from * kMaxLinks + s;
				if( idx >= t.size() || t[idx] == 0 )
					continue;
				const int to = n.links[s].to;
				if( nearMask[from] || ( to >= 0 && to < count && nearMask[to] ))
				{
					if( t[idx] >= kLearnFailures )
						cleared++;
					t[idx] = 0;
				}
			}
		}
	}
	return cleared;
}

int BlockedCount( tf_nav::AbilityMask m )
{
	const auto it = g_learned.find( m );
	if( it == g_learned.end())
		return 0;
	int c = 0;
	for( uint8_t f : it->second )
		if( f >= kLearnFailures )
			c++;
	return c;
}

bool ReportStuck( tf_nav::AbilityMask m, int from, int to, int reporter )
{
	if( !g_loaded || !g_graph.Valid( from ))
		return false;
	const Node &n = g_graph.At( from );
	for( int s = 0; s < n.linkCount; s++ )
	{
		if( n.links[s].to != to )
			continue;
		if( CBaseEntity *e = BreakableOnLink( from, s ))		// P14g: a breakable in the way is not a walkability failure
		{
			const Blocker b = tf_npc_break_server::BlockerOf( e );
			if( g_blockers.Set( from, s, b ))
			{
				if( DebugLvl() >= 1 )
					ALERT( at_console, "TFNAV breakable link=%d->%d idx=%d class=%s (learned from a stuck agent)\n", from, to, b.entIndex, STRING( e->pev->classname ));
				return true;
			}
		}
		if( DoorNearLink( from, s ))
		{
			char abil[64];
			FormatAbilities( m, abil, sizeof( abil ));
			ALERT( at_console, "TFNAV stuck from=%d to=%d abilities=%s beside a door: not learned\n", from, to, abil );
			return false;
		}
		std::vector<uint8_t> &t = g_learned[m];
		if( t.empty())
			t.assign( (size_t)g_graph.Count() * kMaxLinks, 0 );
		uint8_t &f = t[(size_t)from * kMaxLinks + s];
		if( reporter > 0 )
		{
			// P15cg.1: a bot's failure counts once per bot: the same bot twice never closes a link for the map
			const int distinct = g_stuckBots.Report( from, to, reporter );
			if( distinct > (int)f )
				f = (uint8_t)distinct;
		}
		else if( f < 255 )
			f++;
		char abil[64];
		FormatAbilities( m, abil, sizeof( abil ));
		if( m == kHostageLearnMask && f >= kLearnFailures && g_hostageBlockAt.find( (size_t)from * kMaxLinks + s ) == g_hostageBlockAt.end())
			g_hostageBlockAt[(size_t)from * kMaxLinks + s] = gpGlobals->time;
		ALERT( at_console, "TFNAV stuck from=%d to=%d abilities=%s failures=%d%s\n", from, to, abil, f, f >= kLearnFailures ? " blocked" : "" );
		return false;
	}
	return false;
}

bool ReportNoProgress( tf_nav::AbilityMask m, int from, int to, int reporter, int epoch )
{
	if( !g_loaded || !g_graph.Valid( from ))
		return false;
	const Node &n = g_graph.At( from );
	for( int s = 0; s < n.linkCount; s++ )
	{
		if( n.links[s].to != to )
			continue;
		const int distinct = g_noProgress.Report( from, to, reporter, epoch );
		if( distinct <= 0 )
			return false;
		int who[8];
		const int nWho = g_noProgress.Reporters( from, to, who, 8 );
		char list[48] = "";
		for( int i = 0; i < nWho && i < 8; i++ )
			sprintf( list + strlen( list ), "%s%d", i ? "," : "", who[i] );
		const Vec3 a = g_graph.At( from ).floor, b = g_graph.At( to ).floor;
		const bool block = distinct >= tf_nav::NoProgressLedger::kBlockReporters;
		bool newly = false;
		if( block )
		{
			std::vector<uint8_t> &t = g_learned[m];
			if( t.empty())
				t.assign( (size_t)g_graph.Count() * kMaxLinks, 0 );
			uint8_t &f = t[(size_t)from * kMaxLinks + s];
			if( f < kLearnFailures )
			{
				f = (uint8_t)kLearnFailures;
				newly = true;
			}
		}
		// P15cm.6b: a pit. Every link that leaves this node failed for this bot in this round (at least two): the bot cannot leave it at all, so it is a trap, not a clumsy bot.
		// Every link that leads into it is closed for the map (a bot that is already in it stays; the next ones never walk in)
		if( reporter > 0 )
		{
			const Node &pn = g_graph.At( from );
			const int failedOut = g_noProgress.LinksFailedFrom( from, reporter, epoch, nullptr, 0 );
			if( failedOut >= 2 && failedOut >= pn.linkCount )
			{
				std::vector<uint8_t> &t = g_learned[m];
				if( t.empty())
					t.assign( (size_t)g_graph.Count() * kMaxLinks, 0 );
				int closed = 0;
				for( int i = 0; i < g_graph.Count(); i++ )
				{
					const Node &in = g_graph.At( i );
					for( int k = 0; k < in.linkCount; k++ )
						if( in.links[k].to == from && t[(size_t)i * kMaxLinks + k] < kLearnFailures )
						{
							t[(size_t)i * kMaxLinks + k] = (uint8_t)kLearnFailures;
							closed++;
						}
				}
				if( closed > 0 )
				{
					newly = true;
					ALERT( at_console, "TFNAV pit node=%d at=(%.0f %.0f %.0f) bot=%d outgoing-failed=%d closed-in=%d source=%s\n", from, a.x, a.y, a.z, reporter, failedOut, closed, tf_nav_source::Name( g_source ));
				}
			}
		}
		// both builds: a waypoint author finds the spot from this line
		ALERT( at_console, "TFNAV no-progress from=%d to=%d at=(%.0f %.0f %.0f)->(%.0f %.0f %.0f) bots=%s source=%s %s\n", from, to, a.x, a.y, a.z, b.x, b.y, b.z, list,
			tf_nav_source::Name( g_source ), block ? "blocked" : "reports=1" );
		return newly;
	}
	return false;
}

void ScanBreakables( void )
{
	g_blockers.Clear();
	if( !g_loaded )
		return;
	int entities[64];
	int entityCount = 0;
	for( int i = 0; i < g_graph.Count(); i++ )
	{
		const Node &n = g_graph.At( i );
		for( int s = 0; s < n.linkCount; s++ )
		{
			if( n.links[s].flags & ( kLinkJump | kLinkDouble ))
				continue;
			CBaseEntity *e = BreakableOnLink( i, s );
			if( !e )
				continue;
			const Blocker b = tf_npc_break_server::BlockerOf( e );
			if( !g_blockers.Set( i, s, b ))
				continue;
			bool seen = false;
			for( int k = 0; k < entityCount; k++ )
				if( entities[k] == b.entIndex )
					seen = true;
			if( !seen && entityCount < 64 )
				entities[entityCount++] = b.entIndex;
			if( DebugLvl() >= 1 )
				ALERT( at_console, "TFNAV breakable link=%d->%d idx=%d class=%s health=%.0f\n", i, (int)n.links[s].to, b.entIndex, STRING( e->pev->classname ), e->pev->health );
		}
	}
	ALERT( at_console, "TFNAV breakables links=%d entities=%d\n", g_blockers.Count(), entityCount );
}

const tf_nav::LinkBlockers &Blockers( void ) { return g_blockers; }
int OpenBreakable( const tf_nav::Blocker &b ) { return g_blockers.ClearEntity( b.entIndex, b.serial ); }

bool LinkBreakable( int from, int to, tf_nav::Blocker &out )
{
	if( !g_graph.Valid( from ))
		return false;
	const Node &n = g_graph.At( from );
	for( int s = 0; s < n.linkCount; s++ )
		if( n.links[s].to == to )
			return g_blockers.Get( from, s, out );
	return false;
}

void StartFrame( void )
{
	g_searches = 0;
	tf_nav_learn::StartFrame();			// P15cb.5
	tf_nav_climb::StartFrame();			// P15ci.5d
	if( g_building )
	{
		// P15cb.2: the background build, a few milliseconds per frame
		if( tf_navmesh_world::StepBuild( tf_navmesh_world::BudgetSeconds()))
			FinishBuild( STRING( gpGlobals->mapname ));
	}
	if( g_blockers.Count() > 0 && gpGlobals->time >= g_nextBlockerCheck )
	{
		g_nextBlockerCheck = gpGlobals->time + 0.5f;		// P14g: a destroyed breakable opens its links for every agent
		for( int i = 0; i < g_blockers.Count(); )
		{
			int from, slot;
			Blocker b;
			if( g_blockers.At( i, from, slot, b ) && tf_npc_break_server::Gone( b ))
			{
				const int opened = g_blockers.ClearEntity( b.entIndex, b.serial );
				if( DebugLvl() >= 1 )
					ALERT( at_console, "TFNAV breakable gone idx=%d links=%d\n", b.entIndex, opened );
				i = 0;
			}
			else
				i++;
		}
	}
#ifdef TF_DEV_TESTS
	tf_nav_draw::Frame();
	tf_navmesh_draw::Frame();
	tf_npc_spawner::TrialFrame();
#endif
}
}

#ifdef TF_DEV_TESTS
namespace
{
edict_t *HostEdict( void )
{
	edict_t *e = INDEXENT( 1 );
	return ( !FNullEnt( e ) && ( e->v.flags & FL_CLIENT )) ? e : nullptr;
}

Vector HostFeet( edict_t *e )
{
	return Vector( e->v.origin.x, e->v.origin.y, e->v.absmin.z );
}

AbilityMask ParseMask( int argIndex, AbilityMask def )
{
	const char *a = CMD_ARGV( argIndex );
	return ( a && *a ) ? (AbilityMask)strtoul( a, nullptr, 0 ) : def;
}

void Info_f( void )
{
	if( !tf_nav_world::Loaded())
	{
		ALERT( at_console, "TFNAV info: not loaded\n" );
		return;
	}
	const LoadReport r = g_graph.Report();
	ALERT( at_console, "TFNAV info: nodes=%d links=%d jump=%d crouch=%d ladder=%d lift=%d water=%d noFloor=%d ignored=%d badPathNumber=%d drop=%d\n",
		r.nodes, r.links, r.jump, r.crouch, r.ladder, r.lift, r.water, r.noFloor, r.ignoredLinks, r.badPathNumber, DropCount());
	const AbilityMask masks[] = { kAbilityFootOnly, kAbilityFootOnly | kAbilityJump, kAbilityFootOnly | kAbilityCrouchMove | kAbilityJump | kAbilityDrop, kAbilityPlayerLike };
	for( AbilityMask m : masks )
	{
		const Graph::Coverage c = g_graph.Analyse( m );
		char abil[96];
		FormatAbilities( m, abil, sizeof( abil ));
		ALERT( at_console, "TFNAV coverage mask=%u abilities=%s allowed=%d components=%d largest=%d blocked=%d\n", m, abil, c.allowedNodes, c.components, c.largest, tf_nav_world::BlockedCount( m ));
	}
	for( const auto &kv : g_learned )
		for( int i = 0; i < g_graph.Count(); i++ )
			for( int s = 0; s < g_graph.At( i ).linkCount; s++ )
				if( tf_nav_world::LinkBlocked( kv.first, i, s ))
					ALERT( at_console, "TFNAV blocked mask=%u from=%d to=%d\n", kv.first, i, (int)g_graph.At( i ).links[s].to );
}

void Nearest_f( void )
{
	edict_t *host = HostEdict();
	if( !tf_nav_world::Loaded() || !host )
	{
		ALERT( at_console, "TFNAV nearest: %s\n", host ? "not loaded" : "no host player" );
		return;
	}
	const AbilityMask m = ParseMask( 1, kAbilityFootOnly );
	const Vector feet = HostFeet( host );
	int cand[8];
	const int n = g_graph.NearestCandidates( V( feet ), m, 512.0f, cand, 8 );
	for( int i = 0; i < n; i++ )
	{
		const Node &nd = g_graph.At( cand[i] );
		ALERT( at_console, "TFNAV nearest #%d node=%d dist=%.0f flags=0x%x radius=%.0f\n", i, cand[i], Dist3( V( feet ), nd.floor ), nd.flags, nd.radius );
	}
	ALERT( at_console, "TFNAV nearest reachable=%d (of %d candidates)\n", tf_nav_world::NearestReachableNode( feet, m, host ), n );
}

int NodeArg( int argIndex, AbilityMask m )
{
	const char *a = CMD_ARGV( argIndex );
	if( a && !strcmp( a, "here" ))
	{
		edict_t *host = HostEdict();
		return host ? tf_nav_world::NearestReachableNode( HostFeet( host ), m, host ) : -1;
	}
	return ( a && *a ) ? atoi( a ) : -1;
}

void Path_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_nav_path <from|here> <to> [abilityMask]\n" );
		return;
	}
	const AbilityMask m = ParseMask( 3, kAbilityFootOnly );
	Path *p = new Path();
	const int from = NodeArg( 1, m ), to = NodeArg( 2, m );
	const SearchResult r = tf_nav_world::FindPath( from, to, m, nullptr, gpGlobals->time, *p );
	char abil[96];
	FormatAbilities( m, abil, sizeof( abil ));
	ALERT( at_console, "TFNAV path from=%d to=%d abilities=%s result=%s nodes=%d cost=%.0f\n", from, to, abil, SearchResultName( r ), p->count, p->cost );
	if( r == SearchResult::Found )
	{
		char line[512];
		int len = 0;
		line[0] = 0;
		for( int i = 0; i < p->count && len < (int)sizeof( line ) - 12; i++ )
			len += snprintf( line + len, sizeof( line ) - len, "%d ", p->nodes[i] );
		ALERT( at_console, "TFNAV path nodes: %s\n", line );
	}
	delete p;
}

void Reload_f( void ) { tf_nav_world::LevelInit(); }

// P14g: tf_nav_breakables lists the links a breakable blocks
void Breakables_f( void )
{
	const LinkBlockers &lb = tf_nav_world::Blockers();
	for( int i = 0; i < lb.Count(); i++ )
	{
		int from, slot;
		Blocker b;
		if( !lb.At( i, from, slot, b ))
			continue;
		CBaseEntity *e = tf_npc_break_server::Resolve( b );
		const tf_npc_break::BreakableInfo info = tf_npc_break_server::InfoOf( e );
		ALERT( at_console, "TFNAV breakable link=%d->%d breakable=%d class=%s health=%.0f material=%d explode=%.0f\n", from, (int)g_graph.At( from ).links[slot].to, b.entIndex,
			e ? STRING( e->pev->classname ) : "gone", e ? e->pev->health : 0.0f, info.material, info.explodeMagnitude );
	}
	ALERT( at_console, "TFNAV breakables links=%d\n", lb.Count());
}

void Stuck_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_nav_stuck <from> <to> [abilityMask]\n" );
		return;
	}
	tf_nav_world::ReportStuck( ParseMask( 3, kAbilityFootOnly ), atoi( CMD_ARGV( 1 )), atoi( CMD_ARGV( 2 )));
}
}

#endif

void tf_nav_world::RegisterCvars( void )
{
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_nav_on );
	CVAR_REGISTER( &tf_nav_show );
	CVAR_REGISTER( &tf_nav_show_radius );
	CVAR_REGISTER( &tf_nav_debug );
	tf_navmesh_world::RegisterCvars();		// P15cb.2
	tf_nav_learn::RegisterCvars();			// P15cb.5
	tf_nav_climb::RegisterCvars();			// P15ci.5d
	g_engfuncs.pfnAddServerCommand( "tf_nav_info", Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_nav_nearest", Nearest_f );
	g_engfuncs.pfnAddServerCommand( "tf_nav_path", Path_f );
	g_engfuncs.pfnAddServerCommand( "tf_nav_reload", Reload_f );
	g_engfuncs.pfnAddServerCommand( "tf_nav_stuck", Stuck_f );
	g_engfuncs.pfnAddServerCommand( "tf_nav_breakables", Breakables_f );
#endif
}
