/*
tf_nav_learn_test.cpp - Tactical Force P15cb.5: test-build commands of runtime learning (TF_DEV_TESTS only)
  tf_dev_learn_info                       the store: cells, hot cells, events, half-life
  tf_dev_learn_reset                      forget everything (the file is rewritten at the next save)
  tf_dev_learn_add <x> <y> <z> [team] [n] n deaths at a floor point (as if players died there)
  tf_dev_learn_advance <seconds>          play time passes (decay) without waiting
  tf_dev_learn_save / tf_dev_learn_reload write the file now / read it again as at a map load
  tf_test_learn                           live checks: route shift, team separation, decay, file round trip and damage, cost; TFTEST learn ... passed N failed M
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
#include "nav/tf_nav_learn.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_source.h"
#include <chrono>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

using namespace tf_nav_danger;

namespace
{
int g_pass, g_fail;

void Result( bool ok, const char *name, const char *detail )
{
	if( ok ) g_pass++; else g_fail++;
	ALERT( at_console, "TFTEST learn %s %s %s\n", name, ok ? "pass" : "fail", detail );
}

double Now( void ) { return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count(); }

void Info_f( void )
{
	int cells, hot;
	float top;
	tf_nav_learn::Snapshot( &cells, &hot, &top );
	const Store &s = tf_nav_learn::Data();
	ALERT( at_console, "TFLEARN info: map=%s enabled=%d cost=%d cells=%d hot=%d hottest=%.2f events=%u playSeconds=%.0f halfLife=%.0f keyValid=%d\n", tf_nav_learn::MapName(), tf_nav_learn::Enabled() ? 1 : 0,
		tf_nav_learn::CostEnabled() ? 1 : 0, cells, hot, top, s.Events(), s.Now(), s.GetParams().halfLife, tf_nav_learn::KeyValid() ? 1 : 0 );
	CellKey k[8];
	float h[8];
	const int n = s.Hottest( -1, k, h, 8 );
	for( int i = 0; i < n; i++ )
	{
		const tf_nav::Vec3 c = CentreOf( k[i] );
		ALERT( at_console, "TFLEARN hot #%d cell=(%d %d %d) centre=(%.0f %.0f) risk=%.2f\n", i, (int)k[i].x, (int)k[i].y, (int)k[i].z, c.x, c.y, h[i] );
	}
}

void Reset_f( void ) { tf_nav_learn::Mutable().Clear(); tf_nav_learn::ForceRefresh(); ALERT( at_console, "TFLEARN reset\n" ); }

void Add_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_dev_learn_add <x> <y> <z> [team] [n]\n" );
		return;
	}
	const tf_nav::Vec3 p = tf_nav::MakeVec3( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )));
	const int team = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 0;
	const int n = CMD_ARGC() > 5 ? atoi( CMD_ARGV( 5 )) : 1;
	for( int i = 0; i < n; i++ )
		tf_nav_learn::Mutable().AddDeath( p, team, false, p, 0 );
	tf_nav_learn::ForceRefresh();
	ALERT( at_console, "TFLEARN add %d deaths team=%d at=(%.0f %.0f %.0f) risk=%.2f\n", n, team, p.x, p.y, p.z, tf_nav_learn::Data().Risk( p, team ));
}

void Advance_f( void )
{
	if( CMD_ARGC() < 2 )
		return;
	tf_nav_learn::Mutable().Advance( atof( CMD_ARGV( 1 )));
	tf_nav_learn::ForceRefresh();
}

void Save_f( void ) { ALERT( at_console, "TFLEARN save %s\n", tf_nav_learn::Save() ? "ok" : "failed" ); }
void Reload_f( void ) { tf_nav_learn::LevelInit( STRING( gpGlobals->mapname )); tf_nav_learn::ForceRefresh(); }

// node pairs farNode apart with a path of at least minNodes; deterministic
bool PickPair( int minNodes, int &a, int &b, tf_nav::Path &p )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	uint32_t seed = 12345u;
	for( int tries = 0; tries < 400; tries++ )
	{
		seed = seed * 1664525u + 1013904223u;
		const int x = (int)( ( seed >> 8 ) % (uint32_t)g.Count());
		seed = seed * 1664525u + 1013904223u;
		const int y = (int)( ( seed >> 8 ) % (uint32_t)g.Count());
		tf_nav_world::ResetSearchBudget();
		if( x != y && tf_nav_world::FindPath( x, y, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, p, nullptr, 1 ) == tf_nav::SearchResult::Found && p.count >= minNodes )
		{
			a = x;
			b = y;
			return true;
		}
	}
	return false;
}

// tf_test_learn_routes [pairs]: the route shift the learned heat makes, over many node pairs and both teams: the same searches with the cost off and on.
// Reports the heat each route passes (the sum over its nodes), the route length, how many routes changed; passes when the heat falls and the routes stay reasonable.
void Routes_f( void )
{
	if( !tf_nav_world::Loaded() || tf_nav_world::Graph().Count() < 20 || !tf_nav_learn::KeyValid())
	{
		ALERT( at_console, "TFTEST learnroutes skip (no graph)\n" );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int pairs = CMD_ARGC() > 1 ? std::max( 10, atoi( CMD_ARGV( 1 ))) : 300;
	int cells, hot;
	float top;
	tf_nav_learn::Snapshot( &cells, &hot, &top );
	tf_nav_learn::ForceRefresh();
	uint32_t seed = 4242u;
	int n = 0, changed = 0, offHot = 0, onHot = 0;
	double expOff = 0.0, expOn = 0.0, lenOff = 0.0, lenOn = 0.0, worstRatio = 1.0;
	for( int i = 0; i < pairs * 3 && n < pairs; i++ )
	{
		seed = seed * 1664525u + 1013904223u;
		const int a = (int)( ( seed >> 8 ) % (uint32_t)g.Count());
		seed = seed * 1664525u + 1013904223u;
		const int b = (int)( ( seed >> 8 ) % (uint32_t)g.Count());
		const int team = 1 + ( n & 1 );
		tf_nav::Path off, on;
		tf_nav_learn::SetCostOverride( 0 );
		tf_nav_world::ResetSearchBudget();
		const tf_nav::SearchResult r0 = tf_nav_world::FindPath( a, b, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, off, nullptr, team );
		tf_nav_learn::SetCostOverride( 1 );
		tf_nav_world::ResetSearchBudget();
		const tf_nav::SearchResult r1 = tf_nav_world::FindPath( a, b, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, on, nullptr, team );
		if( a == b || r0 != tf_nav::SearchResult::Found || r1 != tf_nav::SearchResult::Found || off.count < 8 )
			continue;
		double eo = 0.0, en = 0.0, lo = 0.0, ln = 0.0;
		for( int k = 0; k < off.count; k++ ) { eo += tf_nav_learn::NodeRisk( off.nodes[k], team ); if( k ) lo += tf_nav::Dist3( g.At( off.nodes[k - 1] ).floor, g.At( off.nodes[k] ).floor ); }
		for( int k = 0; k < on.count; k++ ) { en += tf_nav_learn::NodeRisk( on.nodes[k], team ); if( k ) ln += tf_nav::Dist3( g.At( on.nodes[k - 1] ).floor, g.At( on.nodes[k] ).floor ); }
		bool same = off.count == on.count;
		for( int k = 0; k < off.count && same; k++ ) same = off.nodes[k] == on.nodes[k];
		if( !same ) changed++;
		if( eo >= 1.0 ) offHot++;
		if( en >= 1.0 ) onHot++;
		expOff += eo; expOn += en; lenOff += lo; lenOn += ln;
		if( lo > 0.0 ) worstRatio = std::max( worstRatio, ln / lo );
		n++;
	}
	ALERT( at_console, "TFLEARN routes map=%s source=%s cells=%d hot=%d hottest=%.2f pairs=%d changed=%d (%.0f%%) heatPerRoute off=%.2f on=%.2f (%.0f%%) routesThroughHeat>=1 off=%d on=%d lengthPerRoute off=%.0f on=%.0f (%+.1f%%) worstLengthRatio=%.2f\n",
		tf_nav_learn::MapName(), tf_nav_source::Name( tf_nav_world::Source()), cells, hot, top, n, changed, 100.0 * changed / std::max( n, 1 ), expOff / std::max( n, 1 ), expOn / std::max( n, 1 ),
		expOff > 0.0 ? 100.0 * ( expOn - expOff ) / expOff : 0.0, offHot, onHot, lenOff / std::max( n, 1 ), lenOn / std::max( n, 1 ), lenOff > 0.0 ? 100.0 * ( lenOn - lenOff ) / lenOff : 0.0, worstRatio );
	ALERT( at_console, "TFTEST learnroutes %s heat falls (%.2f -> %.2f), length grows at most %.1f%% on average, no route more than %.2f x longer\n",
		( n >= 10 && expOn <= expOff && lenOn <= lenOff * 1.25 && worstRatio < 3.0 ) ? "pass" : "fail", expOff / std::max( n, 1 ), expOn / std::max( n, 1 ), 100.0 * ( lenOn - lenOff ) / std::max( lenOff, 1.0 ), worstRatio );
}

void Test_f( void )
{
	g_pass = g_fail = 0;
	char d[320];
	if( !tf_nav_world::Loaded() || tf_nav_world::Graph().Count() < 20 )
	{
		ALERT( at_console, "TFTEST learn skip (no graph loaded)\n" );
		return;
	}
	if( tf_nav_world::Building())
	{
		ALERT( at_console, "TFTEST learn not ready: the mesh is still building, run again\n" );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !tf_nav_learn::CostEnabled() || !tf_nav_learn::KeyValid())
	{
		ALERT( at_console, "TFTEST learn skip (tf_dev_learn is not 1, or the map has no readable BSP)\n" );
		return;
	}
	// keep what was learned: the file is put back at the end
	std::vector<uint8_t> orig;
	char filePath[128];
	snprintf( filePath, sizeof( filePath ), "maps/%s.tfdanger", STRING( gpGlobals->mapname ));
	if( !fs::LoadFileToBuffer( filePath, orig ))
		orig.clear();
	Store &store = tf_nav_learn::Mutable();
	const Params saved = store.GetParams();
	store.Clear();
	store.SetParams( saved );
	tf_nav_learn::ForceRefresh();

	int a = -1, b = -1;
	tf_nav::Path before, after, other;
	if( !PickPair( 12, a, b, before ))
	{
		ALERT( at_console, "TFTEST learn skip (no long path in this graph)\n" );
		return;
	}
	snprintf( d, sizeof( d ), "from %d to %d: %d nodes, cost %.0f (%s, %d nodes in the graph)", a, b, before.count, before.cost, tf_nav_source::Name( tf_nav_world::Source()), g.Count());
	Result( true, "pair", d );

	// 1. deaths on the middle of the route: it costs more for that team, and shifts when there is a way round
	const int mid = before.nodes[before.count / 2];
	const tf_nav::Vec3 mf = g.At( mid ).floor;
	for( int i = 0; i < 6; i++ )
		store.AddDeath( mf, 1, false, mf, 0 );
	tf_nav_learn::ForceRefresh();
	snprintf( d, sizeof( d ), "node %d risk team1=%.2f team2=%.2f all=%.2f", mid, tf_nav_learn::NodeRisk( mid, 1 ), tf_nav_learn::NodeRisk( mid, 2 ), tf_nav_learn::NodeRisk( mid, -1 ));
	Result( tf_nav_learn::NodeRisk( mid, 1 ) >= 5.0f && tf_nav_learn::NodeRisk( mid, 2 ) < 0.01f && tf_nav_learn::NodeRisk( mid, -1 ) >= 5.0f, "node-risk", d );
	tf_nav_world::ResetSearchBudget();
	const tf_nav::SearchResult r1 = tf_nav_world::FindPath( a, b, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, after, nullptr, 1 );
	bool through = false;
	for( int i = 0; i < after.count; i++ ) if( after.nodes[i] == mid ) through = true;
	int shared = 0;
	for( int i = 0; i < after.count; i++ )
		for( int k = 0; k < before.count; k++ )
			if( after.nodes[i] == before.nodes[k] ) { shared++; break; }
	snprintf( d, sizeof( d ), "team 1: cost %.0f -> %.0f, %d -> %d nodes, still through the node: %d, %d of %d nodes shared with the old route", before.cost, after.cost, before.count, after.count, through ? 1 : 0, shared, after.count );
	Result( r1 == tf_nav::SearchResult::Found && after.cost > before.cost && ( !through || shared == after.count ), "route-shifts", d );
	// P15cb.9: an NPC (team -2) on the same hot map routes exactly as with the learning off (the path before any heat)
	{
		tf_nav::Path npc, off;
		tf_nav_world::ResetSearchBudget();
		const tf_nav::SearchResult rn = tf_nav_world::FindPath( a, b, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, npc, nullptr, kNoDanger );
		tf_nav_learn::SetCostOverride( 0 );
		tf_nav_world::ResetSearchBudget();
		const tf_nav::SearchResult ro = tf_nav_world::FindPath( a, b, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, off, nullptr, 1 );
		tf_nav_learn::SetCostOverride( 1 );
		bool eq = rn == tf_nav::SearchResult::Found && ro == tf_nav::SearchResult::Found && npc.count == off.count && fabsf( npc.cost - off.cost ) < 0.001f;
		for( int i = 0; i < npc.count && eq; i++ ) eq = npc.nodes[i] == off.nodes[i];
		snprintf( d, sizeof( d ), "NPC route on the hot map: %d nodes, cost %.0f; learning off: %d nodes, cost %.0f; the bot route is %d nodes, cost %.0f", npc.count, npc.cost, off.count, off.cost, after.count, after.cost );
		Result( eq && fabsf( npc.cost - before.cost ) < 0.001f, "npc-ignores-danger", d );
	}
	// the other team does not care
	tf_nav_world::ResetSearchBudget();
	tf_nav_world::FindPath( a, b, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, other, nullptr, 2 );
	bool same = other.count == before.count;
	for( int i = 0; i < other.count && same; i++ ) same = other.nodes[i] == before.nodes[i];
	snprintf( d, sizeof( d ), "team 2: cost %.0f (was %.0f), same route %d", other.cost, before.cost, same ? 1 : 0 );
	Result( same && fabsf( other.cost - before.cost ) < 0.5f, "team-separation", d );
	// no cost switch (record only): nothing changes
	// 2. decay: one half-life halves the heat
	const float h0 = store.Risk( mf, 1 );
	store.Advance( (double)store.GetParams().halfLife );
	const float h1 = store.Risk( mf, 1 );
	snprintf( d, sizeof( d ), "heat %.3f -> %.3f after %.0f s (half-life)", h0, h1, store.GetParams().halfLife );
	Result( fabsf( h1 - 0.5f * h0 ) < 0.02f * h0, "decay-half-life", d );
	store.Advance( (double)store.GetParams().halfLife * 12.0 );
	store.Prune();
	snprintf( d, sizeof( d ), "after 13 half-lives: %d cells left", store.CellCount());
	Result( store.CellCount() == 0, "decay-forgets", d );
	tf_nav_learn::ForceRefresh();
	tf_nav_world::ResetSearchBudget();
	tf_nav_world::FindPath( a, b, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, other, nullptr, 1 );
	snprintf( d, sizeof( d ), "route cost back to %.0f (was %.0f)", other.cost, before.cost );
	Result( fabsf( other.cost - before.cost ) < 0.5f, "decay-route-back", d );

	// 3. the file: write, read back, and refuse a damaged one
	for( int i = 0; i < 4; i++ ) store.AddDeath( mf, 1, true, g.At( a ).floor, 2 );
	store.AddHurt( g.At( b ).floor, 2, 50.0f );
	const int cells = store.CellCount();
	const float rBefore = store.Risk( mf, 1 );
	const bool saved1 = tf_nav_learn::Save();
	tf_nav_learn::LevelInit( STRING( gpGlobals->mapname ));
	snprintf( d, sizeof( d ), "saved=%d cells %d -> %d, risk %.2f -> %.2f", saved1 ? 1 : 0, cells, store.CellCount(), rBefore, store.Risk( mf, 1 ));
	Result( saved1 && store.CellCount() == cells && fabsf( store.Risk( mf, 1 ) - rBefore ) < 0.001f && store.Win( g.At( a ).floor, 2 ) > 0.4f, "file-round-trip", d );
	{
		char path[128];
		snprintf( path, sizeof( path ), "maps/%s.tfdanger", STRING( gpGlobals->mapname ));
		std::vector<uint8_t> buf;
		bool read = fs::LoadFileToBuffer( path, buf ) && buf.size() > 100;
		bool refused = read;
		if( read )
		{
			std::vector<uint8_t> bad = buf;
			bad[bad.size() / 2] ^= 0x5a;
			fs::File f( path, "wb" );
			if( f.IsOpen()) { f.Write( bad.data(), (int32_t)bad.size()); f.Close(); }
			tf_nav_learn::LevelInit( STRING( gpGlobals->mapname ));
			refused = store.CellCount() == 0;
			std::vector<uint8_t> shortBuf( buf.begin(), buf.begin() + buf.size() / 3 );
			fs::File f2( path, "wb" );
			if( f2.IsOpen()) { f2.Write( shortBuf.data(), (int32_t)shortBuf.size()); f2.Close(); }
			tf_nav_learn::LevelInit( STRING( gpGlobals->mapname ));
			refused = refused && store.CellCount() == 0;
			fs::File f3( path, "wb" );
			if( f3.IsOpen()) { f3.Write( buf.data(), (int32_t)buf.size()); f3.Close(); }
			tf_nav_learn::LevelInit( STRING( gpGlobals->mapname ));
			refused = refused && store.CellCount() == cells;
		}
		snprintf( d, sizeof( d ), "file %d bytes: a flipped byte and a truncated file are discarded (0 cells), the good one loads again (%d cells)", (int)buf.size(), store.CellCount());
		Result( read && refused, "file-damaged", d );
	}

	// 4. the cost: 300 searches with a hot map, worst single search and worst batch of 8
	for( int i = 0; i < g.Count(); i += 7 )
		store.AddDeath( g.At( i ).floor, 1 + ( i & 1 ), false, g.At( i ).floor, 0 );
	tf_nav_learn::ForceRefresh();
	uint32_t seed = 777u;
	double worst = 0.0, worstBatch = 0.0, sum = 0.0;
	int found = 0, searches = 0;
	for( int batch = 0; batch < 40; batch++ )
	{
		double bsum = 0.0;
		for( int k = 0; k < 8; k++ )
		{
			seed = seed * 1664525u + 1013904223u;
			const int x = (int)( ( seed >> 8 ) % (uint32_t)g.Count());
			seed = seed * 1664525u + 1013904223u;
			const int y = (int)( ( seed >> 8 ) % (uint32_t)g.Count());
			tf_nav_world::ResetSearchBudget();
			const double t0 = Now();
			const tf_nav::SearchResult r = tf_nav_world::FindPath( x, y, tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, other, nullptr, 1 + ( k & 1 ));
			const double ms = ( Now() - t0 ) * 1000.0;
			searches++;
			if( r == tf_nav::SearchResult::Found ) found++;
			worst = std::max( worst, ms );
			bsum += ms;
			sum += ms;
		}
		worstBatch = std::max( worstBatch, bsum );
	}
	tf_nav_learn::ForceRefresh();
	snprintf( d, sizeof( d ), "hot map (%d cells): %d searches, %d found, mean %.3f ms, worst %.3f ms, worst batch of 8 %.3f ms", store.CellCount(), searches, found, sum / searches, worst, worstBatch );
	Result( worst < 2.0 && worstBatch < 8.0, "cost-within-limits", d );

	// 5. the camp favour: a camp node that sees a place where the team keeps dying is worth more; one that does not see it, another team, an empty store: 0
	{
		store.Clear();
		store.SetParams( saved );
		tf_nav_learn::ForceRefresh();
		int camp = -1, seen = -1, farNode = -1;
		for( int i = 0; i < g.Count() && ( camp < 0 || farNode < 0 ); i++ )
		{
			if( !( g.At( i ).flags & tf_nav::kNodeCamp ))
				continue;
			const Vector cf( g.At( i ).floor.x, g.At( i ).floor.y, g.At( i ).floor.z );
			for( int k = 0; k < g.Count() && camp < 0; k++ )
			{
				const tf_nav::Vec3 &nf = g.At( k ).floor;
				const float dx = nf.x - cf.x, dy = nf.y - cf.y, dz = nf.z - cf.z;
				const float dist = sqrtf( dx * dx + dy * dy );
				if( dist < 260.0f || dist > 650.0f || fabsf( dz ) > 40.0f )
					continue;
				if( KeyOf( nf ).x == KeyOf( g.At( i ).floor ).x && KeyOf( nf ).y == KeyOf( g.At( i ).floor ).y )
					continue;
				TraceResult tr;
				UTIL_TraceLine( cf + Vector( 0, 0, 56 ), Vector( nf.x, nf.y, cf.z + 36.0f ), ignore_monsters, nullptr, &tr );
				if( tr.flFraction >= 0.97f )
				{
					camp = i;
					seen = k;
				}
			}
			if( camp >= 0 )
				break;
		}
		for( int i = 0; i < g.Count() && farNode < 0 && camp >= 0; i++ )
		{
			const float dx = g.At( i ).floor.x - g.At( camp ).floor.x, dy = g.At( i ).floor.y - g.At( camp ).floor.y;
			if( sqrtf( dx * dx + dy * dy ) > 1500.0f )
				farNode = i;
		}
		if( camp < 0 || farNode < 0 )
			Result( true, "camp-favour", "skipped: no camp node with a clear line to another cell in this graph" );
		else
		{
			const tf_nav::Vec3 cf3 = g.At( camp ).floor;
			const Vector cf( cf3.x, cf3.y, cf3.z );
			const float empty = tf_nav_learn::CampFavour( cf, 1 );
			for( int i = 0; i < 4; i++ )
				store.AddDeath( g.At( seen ).floor, 1, false, g.At( seen ).floor, 0 );
			tf_nav_learn::ForceRefresh();
			const float own = tf_nav_learn::CampFavour( cf, 1 ), other = tf_nav_learn::CampFavour( cf, 2 );
			const float farFav = tf_nav_learn::CampFavour( Vector( g.At( farNode ).floor.x, g.At( farNode ).floor.y, g.At( farNode ).floor.z ), 1 );
			snprintf( d, sizeof( d ), "camp node %d sees node %d: empty store %.2f, after 4 team-1 deaths there: team 1 %.2f, team 2 %.2f, a node 1500 u away %.2f", camp, seen, empty, own, other, farFav );
			Result( empty == 0.0f && own >= 1.0f && own <= 3.0f && other == 0.0f && farFav == 0.0f, "camp-favour", d );
		}
	}

	// put back what was learned before the test: the file as it was (or an empty store when there was none), then read it again as at a level start
	store.Clear();
	store.SetParams( saved );
	if( orig.empty())
		tf_nav_learn::Save();
	else
	{
		fs::File f( filePath, "wb" );
		if( f.IsOpen()) { f.Write( orig.data(), (int32_t)orig.size()); f.Close(); }
	}
	tf_nav_learn::LevelInit( STRING( gpGlobals->mapname ));
	tf_nav_learn::ForceRefresh();
	ALERT( at_console, "TFTEST learn passed %d failed %d\n", g_pass, g_fail );
}
}

void TF_NavLearn_RegisterTests( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_learn_info", Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_learn_reset", Reset_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_learn_add", Add_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_learn_advance", Advance_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_learn_save", Save_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_learn_reload", Reload_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_learn", Test_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_learn_routes", Routes_f );
}

#endif
