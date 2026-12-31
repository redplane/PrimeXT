/*
tf_bot_routes.cpp - Tactical Force P15ct.4: see tf_bot_routes.h (the route search moved out of tf_bot_flank_run.cpp Build, unchanged)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_routes.h"
#include "nav/tf_nav_world.h"
#include <vector>
#include <unordered_map>

namespace tf_bot_routes
{
namespace
{
constexpr float kBaseLinkExtra = 150.0f;		// the per-link cost of the bots' usual search (BotBreakCost), kept so route 1 is the one the bots walk anyway

Vector FloorOf( int node )
{
	const tf_nav::Node &n = tf_nav_world::Graph().At( node );
	return Vector( n.floor.x, n.floor.y, n.floor.z );
}

void TailOf( const tf_nav::Path &p, std::vector<tf_bot_flank::Link> &links, std::vector<float> &ls, bool middle )
{
	std::vector<float> flat( (size_t)p.count * 3 );
	for( int i = 0; i < p.count; i++ )
	{
		const Vector v = FloorOf( p.nodes[i] );
		flat[i * 3] = v.x;
		flat[i * 3 + 1] = v.y;
		flat[i * 3 + 2] = v.z;
	}
	links.resize( tf_bot_flank::kMaxTail );
	ls.resize( tf_bot_flank::kMaxTail );
	const int n = middle ? tf_bot_flank::MiddleLinks( p.nodes, ( const float ( * )[3] )flat.data(), p.count, links.data(), tf_bot_flank::kMaxTail, ls.data())
		: tf_bot_flank::TailLinks( p.nodes, ( const float ( * )[3] )flat.data(), p.count, links.data(), tf_bot_flank::kMaxTail, ls.data());
	links.resize( n );
	ls.resize( n );
}
}

struct RouteCost::Impl { std::unordered_map<int, int> used; };

RouteCost::RouteCost( const tf_nav::Graph &g, const tf_nav::ILinkCost *base ) : m_g( g ), m_base( base ), m_impl( new Impl()) {}
RouteCost::~RouteCost() { delete m_impl; }

void RouteCost::AddRoute( const tf_nav::Path &p )
{
	for( int i = 0; i + 1 < p.count; i++ )
	{
		const int a = p.nodes[i], b = p.nodes[i + 1];
		m_impl->used[a < b ? a * 8192 + b : b * 8192 + a]++;
	}
}

bool RouteCost::Allowed( int from, int slot ) const
{
	return m_base ? m_base->Allowed( from, slot ) : true;
}

float RouteCost::ExtraCost( int from, int slot ) const
{
	const tf_nav::Link &l = m_g.At( from ).links[slot];
	const int a = from, b = l.to;
	const float base = m_base ? m_base->ExtraCost( from, slot ) : 0.0f;
	const auto it = m_impl->used.find( a < b ? a * 8192 + b : b * 8192 + a );
	if( it == m_impl->used.end())
		return base + kBaseLinkExtra;
	return base + kBaseLinkExtra + (float)it->second * ( tf_bot_flank::kUsedLinkFactor - 1.0f ) * l.distance;
}

void RouteSet::Free( void )
{
	for( int i = 0; i < tf_bot_flank::kMaxCandidates; i++ )
	{
		delete path[i];
		path[i] = nullptr;
		len[i] = shared[i] = 0.0f;
	}
	n = found = rejected = 0;
}

float RouteLength( const tf_nav::Path &p )
{
	float len = 0.0f;
	for( int i = 0; i + 1 < p.count; i++ )
		len += ( FloorOf( p.nodes[i] ) - FloorOf( p.nodes[i + 1] )).Length();
	return len;
}

void Points( const tf_nav::Path &p, float ( *out )[3], int cap, int &n )
{
	n = p.count < cap ? p.count : cap;
	for( int i = 0; i < n; i++ )
	{
		const Vector v = FloorOf( p.nodes[i] );
		out[i][0] = v.x;
		out[i][1] = v.y;
		out[i][2] = v.z;
	}
}

Result Find( int from, int to, const unsigned char *goal, tf_nav::AbilityMask mask, const tf_nav::ILinkCost *base, int dangerTeam, float now, RouteSet &out, const FindOptions &opt )
{
	using tf_nav::Path;
	using tf_nav::SearchResult;
	out.Free();
	if( opt.attempts > 5 )
		tf_nav_world::GrantSearches( opt.attempts + 2 );		// P15cx.2: the hostage routes are searched once per round: this one call may use more than the frame's budget
	auto search = [&]( Path &p, const tf_nav::ILinkCost *cost ) -> SearchResult
	{
		if( goal )
			return tf_nav_world::FindPathToAny( from, goal, mask, nullptr, now, p, cost, dangerTeam );
		return tf_nav_world::FindPath( from, to, mask, nullptr, now, p, cost, dangerTeam, false );
	};
	std::vector<tf_bot_flank::Link> tails[tf_bot_flank::kMaxCandidates];
	std::vector<float> tailLens[tf_bot_flank::kMaxCandidates];
	const int maxKeep = opt.maxKeep < 1 ? 1 : ( opt.maxKeep > tf_bot_flank::kMaxCandidates ? tf_bot_flank::kMaxCandidates : opt.maxKeep );
	Path *mainP = new Path();
	RouteCost plainCost( tf_nav_world::Graph(), base );
	const SearchResult r1 = search( *mainP, &plainCost );
	if( r1 == SearchResult::Busy )
	{
		delete mainP;
		return Result::Busy;
	}
	if( r1 != SearchResult::Found || mainP->count < 2 )
	{
		delete mainP;
		return Result::NoRoute;
	}
	out.path[0] = mainP;
	out.len[0] = RouteLength( *mainP );
	TailOf( *mainP, tails[0], tailLens[0], opt.trimBothEnds );
	// D10.1: the next routes: every route found so far (kept or not) makes its links dearer, so the next search goes elsewhere; a candidate is kept when it is not too long and distinct
	RouteCost usedCost( tf_nav_world::Graph(), base );
	usedCost.AddRoute( *mainP );
	int routeCount = 1;
	for( int attempt = 0; attempt < opt.attempts && routeCount < maxKeep; attempt++ )
	{
		Path *cand = new Path();
		const SearchResult rk = search( *cand, &usedCost );
		if( rk == SearchResult::Busy )
		{
			delete cand;
			out.Free();
			return Result::Busy;
		}
		if( rk != SearchResult::Found || cand->count < 2 )
		{
			delete cand;
			break;
		}
		usedCost.AddRoute( *cand );
		std::vector<tf_bot_flank::Link> ct;
		std::vector<float> cl;
		TailOf( *cand, ct, cl, opt.trimBothEnds );
		bool distinct = true;
		float worst = 0.0f;
		for( int k = 0; k < routeCount; k++ )
		{
			const float s1 = tf_bot_flank::SharedTailShare( ct.data(), (int)ct.size(), cl.data(), tails[k].data(), (int)tails[k].size());
			const float s2 = tf_bot_flank::SharedTailShare( tails[k].data(), (int)tails[k].size(), tailLens[k].data(), ct.data(), (int)ct.size());
			worst = fmaxf( worst, fmaxf( s1, s2 ));
			if( !( opt.trimBothEnds ? tf_bot_flank::RoutesDistinctMiddle : tf_bot_flank::RoutesDistinct )( ct.data(), (int)ct.size(), cl.data(), tails[k].data(), (int)tails[k].size(), tailLens[k].data(), opt.maxShare ))
				distinct = false;
		}
		const float len = RouteLength( *cand );
		if( !tf_bot_flank::KeepRoute( out.len[0], len, distinct, opt.maxDetour ))
		{
			out.rejected++;
			ALERT( at_console, "TFBOTFLANK candidate rejected len=%.0f main=%.0f distinct=%d shared=%.2f\n", len, out.len[0], distinct ? 1 : 0, worst );
			delete cand;
			continue;
		}
		out.len[routeCount] = len;
		out.shared[routeCount] = worst;
		tails[routeCount] = ct;
		tailLens[routeCount] = cl;
		out.path[routeCount] = cand;
		routeCount++;
	}
	out.n = routeCount;
	out.found = routeCount;
	return Result::Found;
}
}
