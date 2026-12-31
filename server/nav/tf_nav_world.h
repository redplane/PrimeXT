/*
tf_nav_world.h - Tactical Force P14b: the server adapter of the common waypoint navigation
Loads maps/<map>.pwf, derives what needs the engine (floor points, water, drops), answers nearest-reachable and path queries for an
ability mask, learns which links an agent cannot walk, and (test build only) offers the tf_nav_* commands and cvars.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "nav/tf_nav_graph.h"
#include "nav/tf_nav_search.h"
#include "nav/tf_nav_danger.h"
#include "nav/tf_nav_follow.h"
#include "nav/tf_nav_blockers.h"
#include "nav/tf_nav_source.h"
#include "nav/tf_nav_takeoff.h"
#include "nav/tf_navmesh_types.h"
#include "nav/tf_navmesh_compile.h"

namespace tf_nav_world
{
void RegisterCvars( void );		// GameDLLInit: test build only registers the tf_nav cvars and commands
void LevelInit( void );			// ServerActivate: load + derive, one TFNAV line
void LevelShutdown( void );
void StartFrame( void );		// search budget reset (and, in the test build, the debug drawing)
bool Loaded( void );
// P15cb.2: where the graph came from (R1: waypoints always win), whether a mesh is still being built, and a counter raised every time a graph becomes available
tf_nav_source::Source Source( void );
bool Building( void );
int Generation( void );
// compile a mesh into the graph (+ Derive + ScanBreakables, Generation() + 1); false for an empty mesh (the graph stays empty)
bool LoadFromMesh( const tf_navmesh::Mesh &m );
const tf_navmesh_compile::CompileReport &MeshReport( void );
#ifdef TF_DEV_TESTS
void RebuildNow( void );		// tf_dev_navmesh_rebuild: ignore the waypoint file and the cache, build synchronously with progress lines, rewrite the cache
#endif
const tf_nav::Graph &Graph( void );
int NearestReachableNode( const Vector &feet, tf_nav::AbilityMask m, edict_t *agent );		// -1 if none
// cost == nullptr: the links blocked by a destroyable entity are closed (P14g); a per-agent ILinkCost may open them
// P15cb.5: dangerTeam: the agent's team (0 unassigned, 1 Rebel, 2 Special Force) for the learned danger cost; -1 = every team's heat (estimates), tf_nav_danger::kNoDanger (-2) = none (NPCs: they route as before P15cb.5)
tf_nav::SearchResult FindPath( int from, int to, tf_nav::AbilityMask m, const tf_nav::EdgeBlacklist *own, float now, tf_nav::Path &out, const tf_nav::ILinkCost *cost = nullptr, int dangerTeam = -1, bool ignoreLearned = false );		// P15cg.1: ignoreLearned = a fresh attempt past the map-wide blocks
// P15cm.7c (H50): the same to the nearest by route of the flagged nodes (goal[node] != 0); out ends at that node
tf_nav::SearchResult FindPathToAny( int from, const unsigned char *goal, tf_nav::AbilityMask m, const tf_nav::EdgeBlacklist *own, float now, tf_nav::Path &out, const tf_nav::ILinkCost *cost = nullptr, int dangerTeam = -1 );
void GrantSearches( int count );		// P15cx.2: allow the next `count` searches of this frame (the one-time route search of a hostage round)
#ifdef TF_DEV_TESTS
void ResetSearchBudget( void );		// tests: more than the per-frame number of searches in one command
#endif
// true when the link is blocked only by a destroyable entity (recorded as such: it does not count as a walkability failure)
// P15cg.1: reporter > 0 (a bot's player index): the failures of the map-wide block count distinct reporters, so the same bot twice never closes a link; 0 (NPCs) counts every report
bool ReportStuck( tf_nav::AbilityMask m, int from, int to, int reporter = 0 );
// P15cg.1: a bot made no progress on the link: two different bots close it for the ability set for the rest of the map (a TFNAV no-progress line, both builds). True when this report blocked it.
bool ReportNoProgress( tf_nav::AbilityMask m, int from, int to, int reporter, int epoch = 0 );	// P15cm.6b: epoch = the round (the same bot in two rounds counts twice)
// P14g: links blocked only by a breakable (scanned at level start, learned when an agent gets stuck, opened when the entity is gone)
void ScanBreakables( void );
const tf_nav::LinkBlockers &Blockers( void );
bool LinkBreakable( int from, int to, tf_nav::Blocker &out );
int OpenBreakable( const tf_nav::Blocker &b );		// the entity is gone: its links are open now (returns how many)
bool LinkBlocked( tf_nav::AbilityMask m, int from, int slot );		// learned: blocked map-wide for this ability set
bool LinkBlockedForAny( int from, int slot );						// blocked for at least one ability set (display)
int BlockedCount( tf_nav::AbilityMask m );
// P14r fix: an NPC died at pos: every learned failure on a link from or to a node within radius is forgotten (every ability set). The nodes are returned
// (up to maxNodes) so each NPC can drop them from its own blacklist too. Returns how many links were cleared.
int ForgetNear( const Vector &pos, float radius, int *nodes, int maxNodes, int &nodeCount );
// P15cb.6: the agent stands at the ledge of a jump link (see tf_nav_takeoff.h): two standing-hull probes 20 u ahead, or within 40 u of the target
bool TakeoffReady( edict_t *agent, const Vector &feet, const Vector &target, bool crouchJump, bool findLedgeTop = false, float runSpeed = 0.0f );		// P15cg.1: bots look for the real ledge top and use their own speed
const tf_nav::IReachProbe &HullProbe( edict_t *agent );				// step-aware human-hull trace between two feet points
Vector ToVector( const tf_nav::Vec3 &v );
tf_nav::Vec3 FromVector( const Vector &v );
}
