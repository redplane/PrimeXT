/*
tf_navmesh_world.cpp - Tactical Force P15cb.2: the server side of the navigation mesh (see tf_navmesh_world.h)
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
#include "nav/tf_navmesh_world.h"
#include <chrono>
#include <algorithm>
#include <string.h>
#include <stdio.h>
#include <memory>
#include <vector>

using namespace tf_navmesh_gen;

// The test build registers these (an unregistered cvar_t keeps value 0, which the code below never reads in a real build)
cvar_t tf_dev_navmesh = { "tf_dev_navmesh", "1", FCVAR_SERVER };					// 0 = never generate or read a mesh
cvar_t tf_dev_navmesh_ignore_pwf = { "tf_dev_navmesh_ignore_pwf", "0", FCVAR_SERVER };	// 1 = the waypoint file counts as missing
cvar_t tf_dev_navmesh_show = { "tf_dev_navmesh_show", "0", FCVAR_SERVER };			// 1 areas, 2 + connections
cvar_t tf_dev_navmesh_budget_ms = { "tf_dev_navmesh_budget_ms", "4", FCVAR_SERVER };	// per-frame build budget, 1 .. 50
cvar_t tf_dev_navmesh_ignore_cjump = { "tf_dev_navmesh_ignore_cjump", "0", FCVAR_SERVER };	// 1 = no crouch-jump links (the generator as before P15cb.6, for before / after comparisons)
cvar_t tf_dev_navmesh_solid_doors = { "tf_dev_navmesh_solid_doors", "0", FCVAR_SERVER };	// 1 = a closed door is a wall again (the generator as before P15cm.9, for before / after comparisons; its own cache key)
cvar_t tf_dev_navmesh_maxnodes = { "tf_dev_navmesh_maxnodes", "0", FCVAR_SERVER };	// test build: a smaller graph limit than kMaxNodes (0 = the real limit), to see the TFNAV mesh limit line
cvar_t tf_dev_navmesh_load_ms = { "tf_dev_navmesh_load_ms", "2000", FCVAR_SERVER };	// how long a build may run inside the level start (0 = go to the background at once)

namespace
{
const double kRealBudgetSeconds = 0.004;

tf_navmesh_file::Key g_key;
bool g_keyValid = false;
tf_navmesh::Mesh g_current;

// ---- the engine world seen by the generator ----
class EngineWorld : public IWorldQuery
{
public:
	static bool WalkThroughDoor( edict_t *e )
	{
		return tf_navmesh_world::WalkThroughDoor( e );
	}

	// the hull trace of the generator: a walk-through door in the way is made non-solid for the repeat of this one trace
	static void TraceWalk( const Vector &a, const Vector &b, Hull h, TraceResult &tr )
	{
		UTIL_TraceHull( a, b, ignore_monsters, h == Hull::Stand ? human_hull : head_hull, nullptr, &tr );
		// a door in the way is made non-solid for the repeat of this one trace (the clip of the engine skips SOLID_NOT) and restored at once; at most 4 doors in one trace
		edict_t *passed[4];
		int solidWas[4];
		int nPassed = 0;
		while( nPassed < 4 && ( tr.flFraction < 1.0f || tr.fStartSolid ) && WalkThroughDoor( tr.pHit ))
		{
			solidWas[nPassed] = tr.pHit->v.solid;
			passed[nPassed++] = tr.pHit;
			tr.pHit->v.solid = SOLID_NOT;
			UTIL_TraceHull( a, b, ignore_monsters, h == Hull::Stand ? human_hull : head_hull, nullptr, &tr );
		}
		for( int i = 0; i < nPassed; i++ )
			passed[i]->v.solid = solidWas[i];
	}

	HullTrace Trace( const tf_nav::Vec3 &start, const tf_nav::Vec3 &end, Hull h ) const override
	{
		TraceResult tr;
		TraceWalk( Vector( start.x, start.y, start.z ), Vector( end.x, end.y, end.z ), h, tr );
		HullTrace out;
		out.fraction = tr.flFraction;
		out.end = tf_nav::MakeVec3( tr.vecEndPos.x, tr.vecEndPos.y, tr.vecEndPos.z );
		out.normal = tf_nav::MakeVec3( tr.vecPlaneNormal.x, tr.vecPlaneNormal.y, tr.vecPlaneNormal.z );
		out.startSolid = tr.fStartSolid != 0;
		out.allSolid = tr.fAllSolid != 0;
		return out;
	}

	float LineLength( const tf_nav::Vec3 &from, const tf_nav::Vec3 &dir, float maxLen ) const override
	{
		TraceResult tr;
		const Vector a( from.x, from.y, from.z );
		UTIL_TraceLine( a, a + Vector( dir.x, dir.y, dir.z ) * maxLen, ignore_monsters, nullptr, &tr );
		return tr.fStartSolid ? 0.0f : tr.flFraction * maxLen;
	}

	Contents PointContents( const tf_nav::Vec3 &p ) const override
	{
		const int c = UTIL_PointContents( Vector( p.x, p.y, p.z ));
		if( c == CONTENTS_SOLID ) return Contents::Solid;
		if( c == CONTENTS_LAVA ) return Contents::Lava;
		if( c == CONTENTS_SLIME ) return Contents::Slime;
		if( c <= CONTENTS_WATER && c > CONTENTS_LAVA ) return Contents::Water;
		return Contents::Empty;
	}

	static Box BoxOf( CBaseEntity *e )
	{
		Box b;
		b.mins = tf_nav::MakeVec3( e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z );
		b.maxs = tf_nav::MakeVec3( e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z );
		return b;
	}

	static Box PointBox( CBaseEntity *e, float rxy, float rz )
	{
		Box b;
		b.mins = tf_nav::MakeVec3( e->pev->origin.x - rxy, e->pev->origin.y - rxy, e->pev->origin.z - rz );
		b.maxs = tf_nav::MakeVec3( e->pev->origin.x + rxy, e->pev->origin.y + rxy, e->pev->origin.z + rz );
		return b;
	}

	static bool Real( const Box &b ) { return b.maxs.x > b.mins.x && b.maxs.y > b.mins.y && b.maxs.z > b.mins.z; }

	int Hazards( Box *out, int max ) const override
	{
		int n = 0;
		for( CBaseEntity *e = nullptr; n < max && ( e = UTIL_FindEntityByClassname( e, "trigger_hurt" )) != nullptr; )
		{
			const Box b = BoxOf( e );
			if( e->pev->dmg > 0.0f && Real( b )) out[n++] = b;
		}
		return n;
	}

	int Ladders( Box *out, int max ) const override
	{
		int n = 0;
		for( CBaseEntity *e = nullptr; n < max && ( e = UTIL_FindEntityByClassname( e, "func_ladder" )) != nullptr; )
		{
			const Box b = BoxOf( e );
			if( Real( b )) out[n++] = b;
		}
		return n;
	}

	int Zones( Zone *out, int max ) const override
	{
		int n = 0;
		auto add = [&]( const char *cls, ZoneKind kind, float rxy, float rz ) {
			for( CBaseEntity *e = nullptr; n < max && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
			{
				Zone z;
				z.kind = kind;
				z.box = rxy > 0.0f ? PointBox( e, rxy, rz ) : BoxOf( e );
				if( Real( z.box )) out[n++] = z;
			}
		};
		add( "func_bomb_target", ZoneKind::BombSite, 0.0f, 0.0f );
		add( "info_bomb_target", ZoneKind::BombSite, 256.0f, 256.0f );			// the same box as tf_bot::SiteBox
		add( "func_vip_safetyzone", ZoneKind::VipZone, 0.0f, 0.0f );
		add( "func_hostage_rescue", ZoneKind::Rescue, 0.0f, 0.0f );
		add( "info_hostage_rescue", ZoneKind::Rescue, 128.0f, 128.0f );
		add( "info_player_deathmatch", ZoneKind::SpawnT, 24.0f, 48.0f );		// tf_teams::SpawnClass: Rebel (Terrorist) spawns on info_player_deathmatch
		add( "info_player_start", ZoneKind::SpawnCT, 24.0f, 48.0f );			// Special Force (Counter-Terrorist) on info_player_start
		return n;
	}

	int Seeds( tf_nav::Vec3 *out, int max ) const override
	{
		static const char *const kClasses[] = { "info_player_start", "info_player_deathmatch", "info_vip_start", "tf_spawnfile_point", "armoury_entity" };
		int n = 0;
		for( const char *cls : kClasses )
			for( CBaseEntity *e = nullptr; n < max && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
				out[n++] = tf_nav::MakeVec3( e->pev->origin.x, e->pev->origin.y, e->pev->origin.z );
		return n;
	}
};

class SteadyClock : public IClock
{
public:
	double Seconds( void ) const override
	{
		return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count();
	}
};

EngineWorld g_world;
SteadyClock g_clock;
std::unique_ptr<Job> g_job;
bool g_building = false, g_succeeded = false;
FailWhy g_failure = FailWhy::None;
double g_seconds = 0.0, g_worstStep = 0.0;
}

namespace tf_navmesh_world
{
#ifdef TF_DEV_TESTS
void GeneratorTrace( const Vector &a, const Vector &b, bool stand, TraceResult &tr )
{
	EngineWorld::TraceWalk( a, b, stand ? Hull::Stand : Hull::Crouch, tr );
}
#endif

bool WalkThroughDoor( edict_t *e )
{
	if( FNullEnt( e ) || e == INDEXENT( 0 ) || ( tf_build::kTestBuild && tf_dev_navmesh_solid_doors.value != 0.0f ))
		return false;
	const char *cls = STRING( e->v.classname );
	if( strcmp( cls, "func_door" ) && strcmp( cls, "func_door_rotating" ))
		return false;
	return !( e->v.spawnflags & 256 ) && FStringNull( e->v.targetname );		// 256 = SF_DOOR_USE_ONLY
}

bool MeshEnabled( void ) { return !tf_build::kTestBuild || tf_dev_navmesh.value != 0.0f; }
bool IgnorePwf( void ) { return tf_build::kTestBuild && tf_dev_navmesh_ignore_pwf.value != 0.0f; }

int MaxNodes( void )
{
	if( tf_build::kTestBuild && tf_dev_navmesh_maxnodes.value >= 1.0f )
		return std::min( (int)tf_dev_navmesh_maxnodes.value, tf_nav::kMaxNodes );
	return tf_nav::kMaxNodes;
}

double BudgetSeconds( void )
{
	if( !tf_build::kTestBuild )
		return kRealBudgetSeconds;
	float ms = tf_dev_navmesh_budget_ms.value;
	ms = ms < 1.0f ? 1.0f : ( ms > 50.0f ? 50.0f : ms );
	return ms / 1000.0;
}

double LoadBudgetSeconds( void )
{
	if( !tf_build::kTestBuild )
		return 2.0;
	float ms = tf_dev_navmesh_load_ms.value;
	ms = ms < 0.0f ? 0.0f : ( ms > 60000.0f ? 60000.0f : ms );
	return ms / 1000.0;
}

tf_navmesh::Params CurrentParams( void )
{
	tf_navmesh::Params p = ParamsFromMovevars( CVAR_GET_FLOAT( "sv_stepsize" ), CVAR_GET_FLOAT( "sv_gravity" ));
	if( tf_build::kTestBuild && tf_dev_navmesh_ignore_cjump.value != 0.0f )
		p.crouchJumpUp = p.jumpUp;
	if( tf_build::kTestBuild && tf_dev_navmesh_solid_doors.value != 0.0f )
		p.halfWidth += 1.0f;		// not used by the generator: only gives the cache its own key
	return p;
}

void CachePath( const char *map, char *out, int size )
{
	snprintf( out, size, "maps/%s.tfnav", map );
}

bool PrepareKey( const char *map )
{
	g_keyValid = false;
	char path[128];
	snprintf( path, sizeof( path ), "maps/%s.bsp", map );
	std::vector<uint8_t> bsp;
	if( !fs::LoadFileToBuffer( path, bsp ) || bsp.empty())
		return false;
	memset( &g_key, 0, sizeof( g_key ));
	strncpy( g_key.mapName, map, sizeof( g_key.mapName ) - 1 );
	g_key.bspSize = (int32_t)bsp.size();
	g_key.bspHash = tf_navmesh_file::Fnv1a64( bsp.data(), bsp.size());
	g_key.paramsHash = tf_navmesh_file::ParamsHash( CurrentParams());
	g_keyValid = true;
	return true;
}

tf_nav_source::CacheState ReadCache( const char *map, tf_navmesh::Mesh &out, tf_navmesh_file::Why *why )
{
	using tf_nav_source::CacheState;
	if( why ) *why = tf_navmesh_file::Why::None;
	char path[128];
	CachePath( map, path, sizeof( path ));
	std::vector<uint8_t> buf;
	if( !g_keyValid || !fs::LoadFileToBuffer( path, buf ) || buf.empty())
		return CacheState::Missing;
	switch( tf_navmesh_file::Parse( buf.data(), buf.size(), g_key, out, why ))
	{
	case tf_navmesh_file::Check::Valid: return CacheState::Valid;
	case tf_navmesh_file::Check::Stale: return CacheState::Stale;
	default: return CacheState::Corrupt;
	}
}

bool WriteCache( const char *map, const tf_navmesh::Mesh &m )
{
	if( !g_keyValid )
		return false;
	std::vector<uint8_t> bytes;
	tf_navmesh_file::Serialize( m, g_key, bytes );
	char path[128];
	CachePath( map, path, sizeof( path ));
	fs::File f( path, "wb" );
	if( !f.IsOpen())
		return false;
	const int32_t wrote = f.Write( bytes.data(), (int32_t)bytes.size());
	f.Close();
	return wrote == (int32_t)bytes.size();
}

void BeginBuild( const char *map, const char *reason )
{
	g_job.reset( new Job());
	g_job->Begin( CurrentParams(), g_world, g_clock );
	g_building = g_job->CurrentPhase() != Phase::Failed;
	g_succeeded = false;
	g_failure = g_job->Why();
	g_seconds = g_worstStep = 0.0;
	ALERT( at_console, "TFNAV mesh start map=%s reason=%s\n", map, reason );
	if( !g_building )
		g_job.reset();
}

bool StepBuild( double budgetSeconds )
{
	if( !g_building || !g_job )
		return false;
	const double t0 = g_clock.Seconds();
	const Status st = g_job->Step( budgetSeconds );
	const double dt = g_clock.Seconds() - t0;
	g_seconds += dt;
	if( dt * 1000.0 > g_worstStep ) g_worstStep = dt * 1000.0;
	if( st == Status::Running )
		return false;
	g_building = false;
	g_succeeded = st == Status::Done;
	g_failure = g_job->Why();
	return true;
}

bool Building( void ) { return g_building; }
bool BuildSucceeded( void ) { return g_succeeded; }
FailWhy BuildFailure( void ) { return g_failure; }
Phase BuildPhase( void ) { return g_job ? g_job->CurrentPhase() : Phase::Failed; }

void Abort( void )
{
	if( g_job )
		g_job->Abort();
	g_job.reset();
	g_building = g_succeeded = false;
}

const tf_navmesh::Mesh &BuildResult( void )
{
	static const tf_navmesh::Mesh empty;
	return g_job ? g_job->Result() : empty;
}

double BuildSeconds( void ) { return g_seconds; }
double WorstStepMs( void ) { return g_worstStep; }

void SetCurrentMesh( const tf_navmesh::Mesh &m ) { g_current = m; }
void ClearCurrentMesh( void ) { g_current.Clear(); }
const tf_navmesh::Mesh &CurrentMesh( void ) { return g_current; }
}
