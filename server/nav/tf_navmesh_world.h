/*
tf_navmesh_world.h - Tactical Force P15cb.2: the server side of the navigation mesh
The engine adapter of the generator (hull traces, point contents, hazard / ladder / zone / seed entities), the time-sliced build, the BSP key and
the cache file maps/<map>.tfnav. Which source navigation uses (R1) is decided in tf_nav_world::LevelInit.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "nav/tf_nav_source.h"
#include "nav/tf_navmesh_file.h"
#include "nav/tf_navmesh_gen.h"

namespace tf_navmesh_world
{
void RegisterCvars( void );			// GameDLLInit: test build only registers the tf_dev_navmesh* cvars and commands
bool MeshEnabled( void );			// real build: always; test build: tf_dev_navmesh != 0
bool IgnorePwf( void );				// test build: tf_dev_navmesh_ignore_pwf != 0 (the waypoint file counts as missing); real build: false
int MaxNodes( void );				// the graph limit the compiler honours: tf_nav::kMaxNodes (test build: tf_dev_navmesh_maxnodes when above 0)
double BudgetSeconds( void );		// the per-frame build budget: real build 4 ms, test build tf_dev_navmesh_budget_ms
double LoadBudgetSeconds( void );	// how long a build runs inside the level start: real build 2 s, test build tf_dev_navmesh_load_ms
tf_navmesh::Params CurrentParams( void );		// from the live sv_stepsize and sv_gravity

// The BSP key of the map (name, size, FNV-1a 64 of maps/<map>.bsp, params hash); false when the BSP cannot be read.
bool PrepareKey( const char *map );
tf_nav_source::CacheState ReadCache( const char *map, tf_navmesh::Mesh &out, tf_navmesh_file::Why *why );		// PrepareKey first
bool WriteCache( const char *map, const tf_navmesh::Mesh &m );													// PrepareKey first
void CachePath( const char *map, char *out, int size );

void BeginBuild( const char *map, const char *reason );		// starts the job (logs TFNAV mesh start)
bool StepBuild( double budgetSeconds );						// true when the build ended this call (Done or Failed)
bool Building( void );
bool BuildSucceeded( void );								// the last ended build finished with a mesh
tf_navmesh_gen::FailWhy BuildFailure( void );
tf_navmesh_gen::Phase BuildPhase( void );
void Abort( void );											// map change: drop the job, write nothing
const tf_navmesh::Mesh &BuildResult( void );				// valid after a successful StepBuild
double BuildSeconds( void );								// summed time of the steps so far
double WorstStepMs( void );

// the mesh the graph was compiled from (debug drawing, tf_test_navmesh, P15cb.3)
// P15cm.9: a door that opens when a player walks into it (func_door / func_door_rotating, no "use only" flag, no targetname): the generator walks through it, and a stuck report beside it is not
// a wall (a door that swings onto the walker is a moving obstacle, not a closed link)
bool WalkThroughDoor( edict_t *e );
#ifdef TF_DEV_TESTS
void GeneratorTrace( const Vector &a, const Vector &b, bool stand, TraceResult &tr );	// the generator's hull trace (doors walked through), for tf_test_navmesh
#endif
void SetCurrentMesh( const tf_navmesh::Mesh &m );
void ClearCurrentMesh( void );
#ifdef TF_DEV_TESTS
bool SpoilCache( const char *map, const char *what );		// rewrite the cache with one field wrong: "bsp-hash", "generator" or "checksum"; false when there is no cache or the word is unknown
#endif
const tf_navmesh::Mesh &CurrentMesh( void );
}
