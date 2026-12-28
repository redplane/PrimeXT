/*
tf_navmesh_test.cpp - Tactical Force P15cb.2: tf_dev_navmesh_* cvars and commands and tf_test_navmesh (test build only)
  tf_dev_navmesh_info           the source, the cache, the mesh counts and the compile report
  tf_dev_navmesh_rebuild        throw the mesh and the cache away and build now (synchronously, a progress line per phase)
  tf_dev_navmesh_spoil <bsp-hash|generator|checksum>   rewrite the current map's cache with one field wrong
  tf_test_navmesh               live invariant checks, TFTEST navmesh ... passed N failed M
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
#include "game.h"
#include "filesystem_utils.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_pwf.h"
#include "nav/tf_navmesh_world.h"
#include "nav/tf_navmesh_file.h"
#include "bot/tf_bot_nav.h"
#include "tf_hostage_server.h"
#include <vector>
#include <algorithm>
#include <chrono>
#include <string.h>
#include <stdio.h>
#include <math.h>

extern cvar_t tf_dev_navmesh, tf_dev_navmesh_ignore_pwf, tf_dev_navmesh_show, tf_dev_navmesh_budget_ms, tf_dev_navmesh_load_ms, tf_dev_navmesh_ignore_cjump, tf_dev_navmesh_maxnodes, tf_dev_navmesh_solid_doors;

using namespace tf_navmesh;

namespace
{
int g_pass, g_fail;

void Result( bool ok, const char *name, const char *detail )
{
	if( ok ) g_pass++; else g_fail++;
	ALERT( at_console, "TFTEST navmesh %s %s %s\n", name, ok ? "pass" : "fail", detail );
}

void Info_f( void )
{
	const char *map = STRING( gpGlobals->mapname );
	char path[128];
	tf_navmesh_world::CachePath( map, path, sizeof( path ));
	std::vector<uint8_t> buf;
	const bool cache = fs::LoadFileToBuffer( path, buf ) && !buf.empty();
	const Mesh &m = tf_navmesh_world::CurrentMesh();
	const tf_navmesh_compile::CompileReport &r = tf_nav_world::MeshReport();
	ALERT( at_console, "TFNAV mesh info: source=%s building=%d generation=%d cacheFile=%s(%d bytes) areas=%d conns=%d ladders=%d samples=%d nodes=%d links=%d portals=%d coarsened=%d droppedLinks=%d\n",
		tf_nav_source::Name( tf_nav_world::Source()), tf_nav_world::Building() ? 1 : 0, tf_nav_world::Generation(), cache ? "present" : "absent", (int)buf.size(),
		(int)m.areas.size(), (int)m.conns.size(), (int)m.ladders.size(), m.stats.samples, r.nodes, r.links, r.portals, r.coarsened, r.droppedLinks );
	ALERT( at_console, "TFNAV mesh info: spots=%d spotNodes=%d spotNodesSkipped=%d camp=%d sniper=%d generation=%.3f s of which the spots phase %.3f s\n", (int)m.spots.size(), r.spotNodes, r.spotNodesSkipped, r.campNodes, r.sniperNodes, m.stats.seconds, m.stats.spotSeconds );
}

void Rebuild_f( void ) { tf_nav_world::RebuildNow(); }

// tf_test_navperf [searches]: P15cb.7 cost check on the live graph: timed A* searches between far node pairs (player-like abilities), the worst single search, the worst
// batch of 8 (the per-frame cap of tf_nav_world), the parts cache build; limits: one search 2 ms, a batch of 8 8 ms
void NavPerf_f( void )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !tf_nav_world::Loaded() || g.Count() < 2 )
	{
		ALERT( at_console, "TFTEST navperf not loaded\n" );
		return;
	}
	const int n = CMD_ARGC() > 1 ? std::max( 8, atoi( CMD_ARGV( 1 )) ) : 400;
	tf_nav::SearchScratch *sc = tf_nav::CreateScratch();
	tf_nav::Path *p = new tf_nav::Path();
	unsigned seed = 12345u;
	auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (int)( seed >> 8 ); };
	using Clock = std::chrono::steady_clock;
	double total = 0.0, worst = 0.0, batch = 0.0, worstBatch = 0.0;
	int found = 0, inBatch = 0, visitedNodes = 0;
	for( int i = 0; i < n; i++ )
	{
		const int a = rnd() % g.Count(), b = rnd() % g.Count();
		const Clock::time_point t0 = Clock::now();
		const tf_nav::SearchResult r = tf_nav::FindPath( g, a, b, tf_nav::kAbilityPlayerLike, nullptr, *sc, *p );
		const double ms = std::chrono::duration<double, std::milli>( Clock::now() - t0 ).count();
		total += ms;
		worst = std::max( worst, ms );
		batch += ms;
		if( ++inBatch == 8 ) { worstBatch = std::max( worstBatch, batch ); batch = 0.0; inBatch = 0; }
		if( r == tf_nav::SearchResult::Found ) { found++; visitedNodes += p->count; }
	}
	std::vector<int> comp;
	const Clock::time_point t1 = Clock::now();
	const int parts = g.Components( tf_nav::kAbilityPlayerLike, comp );
	const double partsMs = std::chrono::duration<double, std::milli>( Clock::now() - t1 ).count();
	char d[240];
	snprintf( d, sizeof( d ), "nodes=%d searches=%d found=%d meanPathNodes=%.0f mean=%.3f ms worst=%.3f ms worstBatchOf8=%.3f ms partsBuild=%.3f ms (%d parts)",
		g.Count(), n, found, found ? (float)visitedNodes / found : 0.0f, total / n, worst, worstBatch, partsMs, parts );
	ALERT( at_console, "TFTEST navperf %s %s\n", ( worst <= 2.0 && worstBatch <= 8.0 ) ? "pass" : "fail", d );
	delete p;
	tf_nav::DestroyScratch( sc );
}

// tf_dev_navmesh_bounds: the box of the mesh and the player spawns (to pick screenshot points)
void Bounds_f( void )
{
	const Mesh &m = tf_navmesh_world::CurrentMesh();
	if( m.areas.empty())
	{
		ALERT( at_console, "TFNAV bounds: no mesh\n" );
		return;
	}
	float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
	for( const Area &a : m.areas )
	{
		lo[0] = std::min( lo[0], a.lo.x ); lo[1] = std::min( lo[1], a.lo.y ); lo[2] = std::min( lo[2], a.lo.z );
		hi[0] = std::max( hi[0], a.hi.x ); hi[1] = std::max( hi[1], a.hi.y ); hi[2] = std::max( hi[2], a.hi.z );
	}
	ALERT( at_console, "TFNAV bounds: x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f\n", lo[0], hi[0], lo[1], hi[1], lo[2], hi[2] );
	for( size_t i = 0; i < m.ladders.size(); i++ )
	{
		const Ladder &l = m.ladders[i];
		ALERT( at_console, "TFNAV ladder #%d bottom (%.0f %.0f %.0f) area %u  top (%.0f %.0f %.0f) area %u\n", (int)i, l.bottom.x, l.bottom.y, l.bottom.z, l.bottomArea, l.top.x, l.top.y, l.top.z, l.topArea );
	}
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "func_ladder" )) != nullptr; )
		ALERT( at_console, "TFNAV func_ladder box (%.0f %.0f %.0f) .. (%.0f %.0f %.0f)\n", e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z, e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z );
	static const char *const kZoneCls[] = { "func_bomb_target", "info_bomb_target", "func_vip_safetyzone" };
	for( const char *cls : kZoneCls )
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
			ALERT( at_console, "TFNAV zone %s box (%.0f %.0f %.0f) .. (%.0f %.0f %.0f) origin (%.0f %.0f %.0f)\n", cls, e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z,
				e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z, e->pev->origin.x, e->pev->origin.y, e->pev->origin.z );
	int shown = 0;
	static const char *const kCls[] = { "info_player_start", "info_player_deathmatch" };
	for( const char *cls : kCls )
		for( CBaseEntity *e = nullptr; shown < 8 && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; shown++ )
			ALERT( at_console, "TFNAV spawn %s at (%.0f %.0f %.0f)\n", cls, e->pev->origin.x, e->pev->origin.y, e->pev->origin.z );
}

// the cache file with one field wrong; the checksum is recomputed where the damage should read as stale and left wrong for "checksum"
bool SpoilImpl( const char *map, const char *what )
{
	char path[128];
	tf_navmesh_world::CachePath( map, path, sizeof( path ));
	std::vector<uint8_t> b;
	if( !fs::LoadFileToBuffer( path, b ) || b.size() < tf_navmesh_file::kHeaderBytes + tf_navmesh_file::kChecksumBytes )
	{
		ALERT( at_console, "TFNAV mesh spoil: no cache file %s\n", path );
		return false;
	}
	auto fix = [&]() {
		const uint64_t h = tf_navmesh_file::Fnv1a64( b.data(), b.size() - tf_navmesh_file::kChecksumBytes );
		for( int i = 0; i < 8; i++ ) b[b.size() - 8 + i] = (uint8_t)( h >> ( 8 * i ));
	};
	if( !strcmp( what, "bsp-hash" )) { b[52] ^= 0x01; fix(); }
	else if( !strcmp( what, "generator" )) { b[12] = (uint8_t)( b[12] + 1 ); fix(); }
	else if( !strcmp( what, "checksum" )) { b[b.size() - 1] ^= 0x01; }
	else
	{
		ALERT( at_console, "usage: tf_dev_navmesh_spoil <bsp-hash|generator|checksum>\n" );
		return false;
	}
	fs::File f( path, "wb" );
	if( !f.IsOpen() || f.Write( b.data(), (int32_t)b.size()) != (int32_t)b.size())
	{
		ALERT( at_console, "TFNAV mesh spoil: cannot write %s\n", path );
		return false;
	}
	f.Close();
	ALERT( at_console, "TFNAV mesh spoil: %s damaged (%s); run tf_nav_reload\n", path, what );
	return true;
}

void Spoil_f( void )
{
	const char *what = CMD_ARGV( 1 );
	if( !what || !*what )
	{
		ALERT( at_console, "usage: tf_dev_navmesh_spoil <bsp-hash|generator|checksum>\n" );
		return;
	}
	SpoilImpl( STRING( gpGlobals->mapname ), what );
}

// tf_dev_navmesh_components: the strongly connected parts of the graph (player-like abilities), the 12 biggest, and how each touches the rest:
// "out" = a link leaves the part (it can be left: a drop into a pit), "in" = a link enters it from elsewhere; neither = an island
void Components_f( void )
{
	if( !tf_nav_world::Loaded())
	{
		ALERT( at_console, "TFNAV components: not loaded\n" );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	std::vector<int> comp;
	const int n = g.Components( tf_nav::kAbilityPlayerLike, comp );
	std::vector<int> size( n, 0 ), outs( n, 0 ), ins( n, 0 ), first( n, -1 );
	for( int i = 0; i < g.Count(); i++ )
	{
		if( comp[i] < 0 ) continue;
		size[comp[i]]++;
		if( first[comp[i]] < 0 ) first[comp[i]] = i;
		for( int s = 0; s < g.At( i ).linkCount; s++ )
		{
			const int to = g.At( i ).links[s].to;
			if( comp[to] >= 0 && comp[to] != comp[i] ) { outs[comp[i]]++; ins[comp[to]]++; }
		}
	}
	// the take-off and portal nodes of a mesh are not places: a part that holds none of the area nodes is not counted
	const std::vector<int> &areaOf = tf_nav_world::MeshReport().areaOfNode;
	std::vector<char> hasArea( n, areaOf.empty() ? 1 : 0 );
	for( int i = 0; i < g.Count() && !areaOf.empty(); i++ )
		if( comp[i] >= 0 && i < (int)areaOf.size() && areaOf[i] >= 0 ) hasArea[comp[i]] = 1;
	std::vector<int> order;
	for( int i = 0; i < n; i++ )
		if( hasArea[i] ) order.push_back( i );
	std::sort( order.begin(), order.end(), [&]( int a, int b ) { return size[a] != size[b] ? size[a] > size[b] : a < b; } );
	ALERT( at_console, "TFNAV components count=%d all=%d nodes=%d\n", (int)order.size(), n, g.Count());
	for( int k = 0; k < (int)order.size() && k < 12; k++ )
	{
		const int c = order[k];
		const tf_nav::Node &f = g.At( first[c] );
		ALERT( at_console, "TFNAV component #%d size=%d out=%d in=%d at=(%.0f %.0f %.0f)\n", k, size[c], outs[c], ins[c], f.floor.x, f.floor.y, f.floor.z );
	}
}

// tf_dev_navmesh_reach (P15cm.9): where the spawns and the hostages sit in the player-like graph: the nearest node and its strongly connected part, and the path result from every
// Special Force spawn to every hostage (the search the bots use before they call one)
void Reach_f( void )
{
	if( !tf_nav_world::Loaded())
	{
		ALERT( at_console, "TFNAV reach: not loaded\n" );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 1 ), "node" ))
	{
		// tf_dev_navmesh_reach node <a> [<b> ...]: the floor, the flags and the links of the nodes (and the world around the first link: what a hull sweep to the next node hits)
		for( int i = 2; i < CMD_ARGC(); i++ )
		{
			const int n = atoi( CMD_ARGV( i ));
			if( !g.Valid( n ))
				continue;
			const tf_nav::Node &nd = g.At( n );
			ALERT( at_console, "TFNAV node %d floor=(%.0f %.0f %.0f) flags=0x%x radius=%.0f links=%d\n", n, nd.floor.x, nd.floor.y, nd.floor.z, (unsigned)nd.flags, nd.radius, nd.linkCount );
			for( int sl = 0; sl < nd.linkCount; sl++ )
			{
				const tf_nav::Node &to = g.At( nd.links[sl].to );
				TraceResult tr;
				const Vector a = tf_nav_world::ToVector( nd.floor ) + Vector( 0, 0, 38 ), b2 = tf_nav_world::ToVector( to.floor ) + Vector( 0, 0, 38 );
				UTIL_TraceHull( a, b2, ignore_monsters, human_hull, nullptr, &tr );
				ALERT( at_console, "TFNAV node %d link %d -> %d floor=(%.0f %.0f %.0f) flags=0x%x derived=0x%x hull-frac=%.2f hit=%s\n", n, sl, nd.links[sl].to, to.floor.x, to.floor.y, to.floor.z, (unsigned)nd.links[sl].flags, (unsigned)nd.links[sl].derived, tr.flFraction,
					tr.flFraction >= 1.0f ? "clear" : ( FNullEnt( tr.pHit ) ? "world" : STRING( tr.pHit->v.classname )));
			}
		}
		return;
	}
	std::vector<int> comp;
	g.Components( tf_nav::kAbilityPlayerLike, comp );
	struct P { Vector at; const char *what; int node; };
	std::vector<P> pts;
	auto add = [&]( const char *cls, const char *what, float lift ) {
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
			pts.push_back( { e->pev->origin - Vector( 0, 0, lift ), what, -1 } );
	};
	add( "info_player_start", "sf-spawn", 36.0f );
	add( "info_player_deathmatch", "rebel-spawn", 36.0f );
	CBaseEntity *hs[16];
	const int nh = tf_hostage_server::HostageEntities( hs, 16 );
	for( int i = 0; i < nh; i++ )
		pts.push_back( { hs[i]->pev->origin, "hostage", -1 } );
	for( P &p : pts )
	{
		p.node = tf_nav_world::NearestReachableNode( p.at, tf_nav::kAbilityPlayerLike, nullptr );
		const int nearN = tf_bot_nav::NodeNearPoint( p.at, 300.0f, nullptr );
		ALERT( at_console, "TFNAV reach %s at=(%.0f %.0f %.0f) reachable-node=%d comp=%d near-node=%d comp=%d\n", p.what, p.at.x, p.at.y, p.at.z, p.node, p.node >= 0 ? comp[p.node] : -9, nearN, nearN >= 0 ? comp[nearN] : -9 );
	}
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "func_door_rotating" )) != nullptr; )
	{
		TraceResult tr;
		const Vector c = ( e->pev->absmin + e->pev->absmax ) * 0.5f;
		const Vector a( c.x, c.y - 90.0f, e->pev->absmin.z + 38 ), b( c.x, c.y + 90.0f, e->pev->absmin.z + 38 );
		UTIL_TraceHull( a, b, ignore_monsters, human_hull, nullptr, &tr );
		ALERT( at_console, "TFNAV reach door ent=%d solid=%d movetype=%d spawnflags=0x%x abs=(%.0f %.0f %.0f)-(%.0f %.0f %.0f) y-trace frac=%.2f hit=%s\n", e->entindex(), e->pev->solid, e->pev->movetype, e->pev->spawnflags, e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z, e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z, tr.flFraction, FNullEnt( tr.pHit ) ? "none/world" : STRING( tr.pHit->v.classname ));
	}
	int ok = 0, bad = 0;
	for( const P &a : pts )
		if( !strcmp( a.what, "sf-spawn" ))
			for( const P &b : pts )
				if( !strcmp( b.what, "hostage" ))
				{
					const int to = tf_bot_nav::NodeNearPoint( b.at, 300.0f, nullptr );
					if( a.node < 0 || to < 0 ) { bad++; continue; }
					tf_nav::Path *pp = new tf_nav::Path();
					tf_nav_world::ResetSearchBudget();
					const tf_nav::SearchResult r = tf_nav_world::FindPath( a.node, to, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, *pp, nullptr, -1, true );
					if( r == tf_nav::SearchResult::Found ) ok++; else bad++;
					if( r == tf_nav::SearchResult::Found && &a == &pts[0] )
					{
						// the route of the first spawn: node, floor, the way in (flags of the link taken)
						for( int k = 0; k < pp->count; k++ )
						{
							const tf_nav::Node &nd = g.At( pp->nodes[k] );
							unsigned fl = 0;
							if( k > 0 )
							{
								const tf_nav::Node &pv = g.At( pp->nodes[k - 1] );
								for( int sl = 0; sl < pv.linkCount; sl++ )
									if( pv.links[sl].to == pp->nodes[k] ) fl = pv.links[sl].flags;
							}
							ALERT( at_console, "TFNAV reach route to=(%.0f %.0f %.0f) step=%d node=%d floor=(%.0f %.0f %.0f) linkflags=0x%x nodeflags=0x%x\n", b.at.x, b.at.y, b.at.z, k, pp->nodes[k], nd.floor.x, nd.floor.y, nd.floor.z, fl, (unsigned)nd.flags );
						}
					}
					delete pp;
				}
	// the closest pairs of nodes in two different parts: where a missing link would join them
	{
		struct Pair { int a, b; float d; };
		std::vector<Pair> pr;
		for( int a = 0; a < g.Count(); a++ )
			for( int b = a + 1; b < g.Count(); b++ )
			{
				if( comp[a] < 0 || comp[b] < 0 || comp[a] == comp[b] || comp[a] > 3 || comp[b] > 3 || comp[a] + comp[b] != 3 || ( comp[a] != 0 && comp[b] != 0 ))
					continue;
				const Vector fa = tf_nav_world::ToVector( g.At( a ).floor ), fb = tf_nav_world::ToVector( g.At( b ).floor );
				const float flat = ( Vector( fa.x, fa.y, 0 ) - Vector( fb.x, fb.y, 0 )).Length(), dz = fabsf( fa.z - fb.z );
				if( flat < 600.0f && dz < 250.0f )
					pr.push_back( { a, b, flat + dz } );
			}
		std::sort( pr.begin(), pr.end(), []( const Pair &x, const Pair &y ) { return x.d < y.d; } );
		for( size_t i = 0; i < pr.size() && i < 30; i++ )
		{
			const Vector fa = tf_nav_world::ToVector( g.At( pr[i].a ).floor ), fb = tf_nav_world::ToVector( g.At( pr[i].b ).floor );
			TraceResult tr;
			UTIL_TraceHull( fa + Vector( 0, 0, 38 ), fb + Vector( 0, 0, 38 ), ignore_monsters, human_hull, nullptr, &tr );
			const char *hit = tr.flFraction >= 1.0f ? "clear" : ( FNullEnt( tr.pHit ) ? "none" : ( tr.pHit == INDEXENT( 0 ) ? "world" : STRING( tr.pHit->v.classname )));
			ALERT( at_console, "TFNAV reach pair %d(comp %d) (%.0f %.0f %.0f) <-> %d(comp %d) (%.0f %.0f %.0f) flat+dz=%.0f hull-hit=%s frac=%.2f\n", pr[i].a, comp[pr[i].a], fa.x, fa.y, fa.z, pr[i].b, comp[pr[i].b], fb.x, fb.y, fb.z, pr[i].d, hit, tr.flFraction );
		}
	}
	// the way home of every hostage: the player-like route from the hostage to the first Special Force spawn, and the links on it that a hostage may not take (tf_hostage_server::HostageLinkCost)
	for( const P &b : pts )
	{
		if( strcmp( b.what, "hostage" ) || pts.empty())
			continue;
		const int hn = tf_bot_nav::NodeNearPoint( b.at, 300.0f, nullptr );
		int sn = -1;
		for( const P &a : pts )
			if( !strcmp( a.what, "sf-spawn" )) { sn = a.node; break; }
		if( hn < 0 || sn < 0 )
			continue;
		tf_nav::Path *pp = new tf_nav::Path();
		tf_nav_world::ResetSearchBudget();
		const tf_nav::SearchResult pr = tf_nav_world::FindPath( hn, sn, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, *pp, nullptr, -1, true );
		int shut = 0;
		for( int k = 0; pr == tf_nav::SearchResult::Found && k + 1 < pp->count; k++ )
		{
			const tf_nav::Node &nd = g.At( pp->nodes[k] );
			for( int sl = 0; sl < nd.linkCount; sl++ )
				if( nd.links[sl].to == pp->nodes[k + 1] && !tf_hostage_server::HostageLinkCost()->Allowed( pp->nodes[k], sl ))
				{
					const tf_nav::Node &nx = g.At( pp->nodes[k + 1] );
					ALERT( at_console, "TFNAV reach shut-for-hostage at=(%.0f %.0f %.0f) link %d(%.0f %.0f %.0f) -> %d(%.0f %.0f %.0f) flags=0x%x derived=0x%x dz=%.0f\n", b.at.x, b.at.y, b.at.z, pp->nodes[k], nd.floor.x, nd.floor.y, nd.floor.z, pp->nodes[k + 1], nx.floor.x, nx.floor.y, nx.floor.z,
						(unsigned)nd.links[sl].flags, (unsigned)nd.links[sl].derived, nx.floor.z - nd.floor.z );
					shut++;
				}
		}
		delete pp;
		ALERT( at_console, "TFNAV reach hostage-way-home at=(%.0f %.0f %.0f) player-route=%s links-a-hostage-may-not-take=%d\n", b.at.x, b.at.y, b.at.z, tf_nav::SearchResultName( pr ), shut );
	}
	ALERT( at_console, "TFNAV reach summary: sf-spawn to hostage paths found=%d no-path=%d\n", ok, bad );
}
// tf_dev_navmesh_goto <x> <y> <z> [pitch yaw]: put the listen-server host at a point, flying, looking in a direction (screenshot evidence)
void Goto_f( void )
{
	edict_t *e = INDEXENT( 1 );
	if( FNullEnt( e ) || !( e->v.flags & FL_CLIENT ) || CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_dev_navmesh_goto <x> <y> <z> [pitch yaw]\n" );
		return;
	}
	CBaseEntity *host = CBaseEntity::Instance( e );
	if( !host )
		return;
	UTIL_SetOrigin( host, Vector( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 ))));
	host->pev->velocity = g_vecZero;
	host->pev->movetype = MOVETYPE_NOCLIP;
	host->pev->takedamage = DAMAGE_NO;
	if( CMD_ARGC() >= 6 )
	{
		const Vector a( (float)atof( CMD_ARGV( 4 )), (float)atof( CMD_ARGV( 5 )), 0.0f );
		host->pev->angles = a;
		host->pev->v_angle = a;
		host->pev->fixangle = 1;
	}
}

bool MeshSame( const Mesh &a, const Mesh &b )
{
	if( a.areas.size() != b.areas.size() || a.conns.size() != b.conns.size() || a.ladders.size() != b.ladders.size() || a.spots.size() != b.spots.size())
		return false;
	for( size_t i = 0; i < a.areas.size(); i++ )
	{
		const Area &x = a.areas[i], &y = b.areas[i];
		if( x.lo.x != y.lo.x || x.lo.y != y.lo.y || x.hi.x != y.hi.x || x.hi.y != y.hi.y || x.attrs != y.attrs || x.firstConn != y.firstConn || x.connCount != y.connCount )
			return false;
		for( int k = 0; k < 4; k++ ) if( x.z[k] != y.z[k] ) return false;
	}
	for( size_t i = 0; i < a.conns.size(); i++ )
		if( a.conns[i].from != b.conns[i].from || a.conns[i].to != b.conns[i].to || a.conns[i].kind != b.conns[i].kind || a.conns[i].dz != b.conns[i].dz )
			return false;
	for( size_t i = 0; i < a.spots.size(); i++ )
		if( a.spots[i].flags != b.spots[i].flags || a.spots[i].area != b.spots[i].area || a.spots[i].pos.x != b.spots[i].pos.x || a.spots[i].pos.y != b.spots[i].pos.y )
			return false;
	for( size_t i = 0; i < a.ladders.size(); i++ )
		if( a.ladders[i].bottomArea != b.ladders[i].bottomArea || a.ladders[i].topArea != b.ladders[i].topArea )
			return false;
	return true;
}

// the area under a floor point (within 16 u around it and 32 u of height), or -1
int AreaUnder( const Mesh &m, float x, float y, float feetZ )
{
	for( size_t i = 0; i < m.areas.size(); i++ )
	{
		const Area &a = m.areas[i];
		if( x < a.lo.x - 16.0f || x > a.hi.x + 16.0f || y < a.lo.y - 16.0f || y > a.hi.y + 16.0f )
			continue;
		if( fabsf( AreaFloorZ( a, x, y ) - feetZ ) <= 32.0f )
			return (int)i;
	}
	return -1;
}

void Test_f( void )
{
	g_pass = g_fail = 0;
	char d[256];
	const char *map = STRING( gpGlobals->mapname );
	if( tf_nav_world::Building())
	{
		ALERT( at_console, "TFTEST navmesh not ready: the mesh is still building, run again\n" );
		return;
	}

	// 0. P15cm.9: a walk-through door is not a wall for the generator: a hull trace across the door plane that the plain engine trace ends at the door is not stopped by the door in the generator's trace;
	// a door with a use-only flag or a targetname still is (nothing to check here: the generator trace stops at it exactly as the engine trace does)
	{
		int doors = 0, passed = 0, solidKept = 0, restored = 0;
		for( const char *cls : { "func_door", "func_door_rotating" } )
			for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
			{
				const Vector mid = ( e->pev->absmin + e->pev->absmax ) * 0.5f, size = e->pev->absmax - e->pev->absmin;
				const bool alongX = size.x < size.y;		// the thin side is the door plane normal
				const Vector dir = alongX ? Vector( 1, 0, 0 ) : Vector( 0, 1, 0 );
				const Vector a = Vector( mid.x, mid.y, e->pev->absmin.z + 38.0f ) - dir * 48.0f, b = Vector( mid.x, mid.y, e->pev->absmin.z + 38.0f ) + dir * 48.0f;
				TraceResult raw, gen;
				UTIL_TraceHull( a, b, ignore_monsters, human_hull, nullptr, &raw );
				const int solidBefore = e->pev->solid;
				tf_navmesh_world::GeneratorTrace( a, b, true, gen );
				if( e->pev->solid == solidBefore )
					restored++;
				if( raw.pHit != e->edict())
					continue;		// the line misses the door leaf (a rotated door, a wall beside it): not a case for this check
				doors++;
				const bool walk = tf_navmesh_world::WalkThroughDoor( e->edict());
				if( walk && gen.pHit != e->edict())
					passed++;
				if( !walk && gen.pHit == e->edict())
					solidKept++;
			}
		int walkable = 0;
		for( const char *cls : { "func_door", "func_door_rotating" } )
			for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
				if( tf_navmesh_world::WalkThroughDoor( e->edict())) walkable++;
		snprintf( d, sizeof( d ), "doors-hit=%d walk-through-passed=%d locked-kept-solid=%d solid-restored=%d walk-through-doors-on-map=%d", doors, passed, solidKept, restored, walkable );
		Result( passed + solidKept == doors && restored >= doors, "p15cm9-doors", d );
	}

	// 1. R1: the source agrees with the files present
	{
		char path[128];
		snprintf( path, sizeof( path ), "maps/%s.pwf", map );
		std::vector<uint8_t> buf;
		bool pwfValid = false;
		if( fs::LoadFileToBuffer( path, buf ) && !buf.empty())
		{
			tf_nav::Graph g;
			pwfValid = tf_nav_pwf::Parse( buf.data(), buf.size(), map, g, nullptr ) == tf_nav_pwf::LoadError::None;
		}
		const bool meshAllowed = tf_dev_navmesh.value != 0.0f;
		const bool ignored = tf_dev_navmesh_ignore_pwf.value != 0.0f;
		const tf_nav_source::Source src = tf_nav_world::Source();
		bool ok;
		if( pwfValid && !ignored ) ok = src == tf_nav_source::Source::Waypoints;
		else if( !meshAllowed ) ok = src == tf_nav_source::Source::None;
		else ok = src == tf_nav_source::Source::MeshCache || src == tf_nav_source::Source::MeshGenerate;
		snprintf( d, sizeof( d ), "source=%s pwfValid=%d ignored=%d meshAllowed=%d", tf_nav_source::Name( src ), pwfValid, ignored, meshAllowed );
		Result( ok, "r1-source", d );
	}

	const bool mesh = tf_nav_world::Source() == tf_nav_source::Source::MeshCache || tf_nav_world::Source() == tf_nav_source::Source::MeshGenerate;
	if( !mesh || !tf_nav_world::Loaded())
	{
		ALERT( at_console, "TFTEST navmesh skip mesh checks (source=%s loaded=%d)\n", tf_nav_source::Name( tf_nav_world::Source()), tf_nav_world::Loaded() ? 1 : 0 );
		ALERT( at_console, "TFTEST navmesh passed %d failed %d\n", g_pass, g_fail );
		return;
	}
	const Mesh &m = tf_navmesh_world::CurrentMesh();
	const tf_nav::Graph &g = tf_nav_world::Graph();

	// spawns: every class a player can start on
	std::vector<Vector> spawns;
	static const char *const kSpawnClasses[] = { "info_player_start", "info_player_deathmatch" };
	for( const char *cls : kSpawnClasses )
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
		{
			// P15cb.8: a spawn point hovers above the floor on many maps (de_crossfire: up to 76 u; the game drops the player on spawn), so the check
			// takes the feet where the standing hull comes to rest under the point, not the point minus 36 u
			TraceResult tr;
			UTIL_TraceHull( e->pev->origin, e->pev->origin - Vector( 0, 0, 300.0f ), ignore_monsters, human_hull, nullptr, &tr );
			const float feetZ = ( tr.fStartSolid || tr.flFraction >= 1.0f ) ? e->pev->origin.z - 36.0f : tr.vecEndPos.z - 36.0f;
			spawns.push_back( Vector( e->pev->origin.x, e->pev->origin.y, feetZ ));
		}

	// 2. every spawn has an area under it
	{
		int under = 0;
		int shown = 0;
		for( const Vector &s : spawns )
		{
			if( AreaUnder( m, s.x, s.y, s.z ) >= 0 ) under++;
			else if( shown++ < 16 )
			{
				ALERT( at_console, "TFTEST navmesh spawn without an area at (%.0f %.0f %.0f) contents=%d\n", s.x, s.y, s.z, UTIL_PointContents( s + Vector( 0, 0, 36 )));
			if( shown <= 16 )
			{
				TraceResult t1, t2;
				const Vector o = s + Vector( 0, 0, 36 );
				UTIL_TraceHull( o, o - Vector( 0, 0, 300 ), ignore_monsters, head_hull, nullptr, &t1 );
				UTIL_TraceHull( o, o, ignore_monsters, human_hull, nullptr, &t2 );
				ALERT( at_console, "TFTEST navmesh   crouch-hull drop: frac=%.3f startsolid=%d endz=%.0f normalz=%.2f; standing hull at the point: startsolid=%d allsolid=%d\n", t1.flFraction, (int)t1.fStartSolid, t1.vecEndPos.z, t1.vecPlaneNormal.z, (int)t2.fStartSolid, (int)t2.fAllSolid );
				int nearN = 0;
				for( size_t i = 0; i < m.areas.size() && nearN < 3; i++ )
				{
					const Area &a2 = m.areas[i];
					if( s.x < a2.lo.x - 48 || s.x > a2.hi.x + 48 || s.y < a2.lo.y - 48 || s.y > a2.hi.y + 48 ) continue;
					ALERT( at_console, "TFTEST navmesh   near area %d lo=(%.0f %.0f) hi=(%.0f %.0f) floorz=%.0f attrs=%d\n", (int)i, a2.lo.x, a2.lo.y, a2.hi.x, a2.hi.y, AreaFloorZ( a2, s.x, s.y ), (int)a2.attrs );
					nearN++;
				}
			}
			}
		}
		snprintf( d, sizeof( d ), "%d of %d spawns have an area", under, (int)spawns.size());
		Result( under == (int)spawns.size(), "spawn-area", d );
	}

	// 3. the largest strongly connected part holds at least 90 % of the spawns
	{
		std::vector<int> comp;
		g.Components( tf_nav::kAbilityPlayerLike, comp );
		std::vector<int> count( g.Count() + 1, 0 );
		int best = 0;
		for( const Vector &s : spawns )
		{
			// the node of the area under the spawn (an area is up to 384 u wide: its node can be farther than any fixed radius)
			const int area = AreaUnder( m, s.x, s.y, s.z );
			const std::vector<int> &nodeOfArea = tf_nav_world::MeshReport().nodeOfArea;
			if( area < 0 || area >= (int)nodeOfArea.size() || nodeOfArea[area] < 0 ) continue;
			const int c = comp[nodeOfArea[area]];
			if( c >= 0 && c <= g.Count() && ++count[c] > best ) best = count[c];
		}
		snprintf( d, sizeof( d ), "%d of %d spawns in the largest part", best, (int)spawns.size());
		Result( spawns.empty() || best * 10 >= (int)spawns.size() * 9, "spawn-connected", d );
	}

	// 4. every bomb target and VIP zone has a goal node
	{
		int zones = 0, missing = 0;
		static const char *const kZoneClasses[] = { "func_bomb_target", "func_vip_safetyzone", "info_bomb_target" };
		for( const char *cls : kZoneClasses )
			for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
			{
				Vector mn = e->pev->absmin, mx = e->pev->absmax;
				if( !strcmp( cls, "info_bomb_target" )) { mn = e->pev->origin - Vector( 256, 256, 256 ); mx = e->pev->origin + Vector( 256, 256, 256 ); }
				zones++;
				bool found = false;
				for( int i = 0; i < g.Count() && !found; i++ )
				{
					const tf_nav::Node &n = g.At( i );
					found = ( n.flags & tf_nav::kNodeGoal ) && n.floor.x >= mn.x - 32 && n.floor.x <= mx.x + 32 && n.floor.y >= mn.y - 32 && n.floor.y <= mx.y + 32
						&& n.floor.z >= mn.z - 64 && n.floor.z <= mx.z + 64;
				}
				if( !found ) missing++;
			}
		snprintf( d, sizeof( d ), "%d zones, %d without a goal node", zones, missing );
		Result( missing == 0, "zone-goals", d );
	}

	// 5. the cache read back equals the mesh in memory
	{
		Mesh back;
		tf_navmesh_file::Why why = tf_navmesh_file::Why::None;
		const bool keyOk = tf_navmesh_world::PrepareKey( map );
		const tf_nav_source::CacheState cs = keyOk ? tf_navmesh_world::ReadCache( map, back, &why ) : tf_nav_source::CacheState::Missing;
		snprintf( d, sizeof( d ), "cache=%s areas=%d", tf_nav_source::CacheName( cs ), (int)back.areas.size());
		Result( cs == tf_nav_source::CacheState::Valid && MeshSame( m, back ), "cache-roundtrip", d );
	}

	// 6. the compile report fits the graph limits
	{
		const tf_navmesh_compile::CompileReport &r = tf_nav_world::MeshReport();
		snprintf( d, sizeof( d ), "nodes=%d links=%d graph=%d wanted=%d skipped nodes=%d take-offs=%d portals=%d", r.nodes, r.links, g.Count(), r.wanted, r.nodesSkipped, r.anchorsSkipped, r.portalsSkipped );
		Result( r.nodes <= tf_nav::kMaxNodes && r.nodes == g.Count() && r.nodesSkipped == 0 && r.anchorsSkipped == 0 && r.portalsSkipped == 0, "node-limit", d );
	}

	// 7. P15cb.3: a map with bomb sites has camp nodes near every site (at least 2 camp or sniper nodes within 1 024 u of a goal node)
	{
		const tf_navmesh_compile::CompileReport &r = tf_nav_world::MeshReport();
		int goals = 0, worst = 1 << 30;
		for( int gi = 0; gi < g.Count(); gi++ )
		{
			if( !( g.At( gi ).flags & tf_nav::kNodeGoal )) continue;
			goals++;
			int camps = 0;
			for( int i = 0; i < g.Count(); i++ )
			{
				if( !( g.At( i ).flags & ( tf_nav::kNodeCamp | tf_nav::kNodeSniper ))) continue;
				const tf_nav::Vec3 &a = g.At( gi ).floor, &b = g.At( i ).floor;
				const float dx = a.x - b.x, dy = a.y - b.y;
				if( sqrtf( dx * dx + dy * dy ) <= 1024.0f && fabsf( a.z - b.z ) <= 512.0f ) camps++;
			}
			worst = std::min( worst, camps );
		}
		snprintf( d, sizeof( d ), "%d goal nodes, fewest camp/sniper nodes within 1024 u of one: %d, spot nodes=%d (skipped %d) camp=%d sniper=%d", goals, goals ? worst : 0, r.spotNodes, r.spotNodesSkipped, r.campNodes, r.sniperNodes );
		Result( goals == 0 || ( worst >= 2 && r.spotNodesSkipped == 0 ), "camp-near-sites", d );
	}

	// 8. P15cb.3: the spot ranges of the areas cover the spot list exactly and every spot lies inside its area
	{
		size_t next = 0;
		int bad = 0;
		for( size_t i = 0; i < m.areas.size(); i++ )
		{
			const Area &a = m.areas[i];
			if( a.spotCount == 0 ) continue;
			if( a.firstSpot != next ) bad++;
			next = a.firstSpot + a.spotCount;
			for( uint32_t k = 0; k < a.spotCount && a.firstSpot + k < m.spots.size(); k++ )
			{
				const Spot &sp = m.spots[a.firstSpot + k];
				if( sp.area != i || sp.pos.x < a.lo.x - 0.1f || sp.pos.x > a.hi.x + 0.1f || sp.pos.y < a.lo.y - 0.1f || sp.pos.y > a.hi.y + 0.1f ) bad++;
			}
		}
		snprintf( d, sizeof( d ), "%d spots in the mesh, %d inconsistencies", (int)m.spots.size(), bad );
		Result( bad == 0 && next == m.spots.size(), "spot-ranges", d );
	}

	ALERT( at_console, "TFTEST navmesh passed %d failed %d\n", g_pass, g_fail );
}
}

bool tf_navmesh_world::SpoilCache( const char *map, const char *what ) { return SpoilImpl( map, what ); }

void tf_navmesh_world::RegisterCvars( void )
{
	CVAR_REGISTER( &tf_dev_navmesh );
	CVAR_REGISTER( &tf_dev_navmesh_ignore_pwf );
	CVAR_REGISTER( &tf_dev_navmesh_show );
	CVAR_REGISTER( &tf_dev_navmesh_budget_ms );
	CVAR_REGISTER( &tf_dev_navmesh_load_ms );
	CVAR_REGISTER( &tf_dev_navmesh_maxnodes );
	CVAR_REGISTER( &tf_dev_navmesh_ignore_cjump );
	CVAR_REGISTER( &tf_dev_navmesh_solid_doors );
	g_engfuncs.pfnAddServerCommand( "tf_dev_navmesh_info", Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_navmesh_rebuild", Rebuild_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_navperf", NavPerf_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_navmesh_spoil", Spoil_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_navmesh_components", Components_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_navmesh_goto", Goto_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_navmesh_reach", Reach_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_navmesh_bounds", Bounds_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_navmesh", Test_f );
}

#endif
