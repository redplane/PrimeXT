/*
tf_bot_routes.h - Tactical Force P15ct.4: the distinct-route finder of the bot teams (server side, extracted from tf_bot_flank_run.cpp Build, behaviour unchanged)
Up to tf_bot_flank::kMaxRoutes routes from one node to one node (the bomb retake) or to any of a set of goal nodes (the escort routes of a hostage round, from a hostage
group to a rescue zone): route 1 is the plain search; every next one is a search in which the links of every route found so far (kept or tried) cost more; a candidate is kept when it
is at most tf_bot_flank::kMaxDetour x route 1 and its last 15 m share at most 25 % with every kept route (tf_bot_flank::KeepRoute, RoutesDistinct, the H68 rules).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_flank.h"
#include "nav/tf_nav_search.h"
#include "nav/tf_nav_types.h"

namespace tf_bot_routes
{
// the per-link cost of the next route: base (may be null; its Allowed and ExtraCost count) + kBaseLinkExtra + kUsedLinkFactor x length for every kept or tried route that used the link
class RouteCost : public tf_nav::ILinkCost
{
public:
	RouteCost( const tf_nav::Graph &g, const tf_nav::ILinkCost *base );
	void AddRoute( const tf_nav::Path &p );
	bool Allowed( int from, int slot ) const override;
	float ExtraCost( int from, int slot ) const override;
private:
	const tf_nav::Graph &m_g;
	const tf_nav::ILinkCost *m_base;
	struct Impl;
	Impl *m_impl;
public:
	~RouteCost();
	RouteCost( const RouteCost & ) = delete;
	RouteCost &operator=( const RouteCost & ) = delete;
};

struct RouteSet
{
	tf_nav::Path *path[tf_bot_flank::kMaxRoutes] = {};
	int n = 0;
	float len[tf_bot_flank::kMaxRoutes] = {};
	float shared[tf_bot_flank::kMaxRoutes] = {};
	int found = 0, rejected = 0;
	void Free( void );
};
enum class Result : unsigned char { Found = 0, Busy, NoRoute };

// from `from` to the node `to` (goal == nullptr) or to the nearest node flagged in `goal` (one byte per graph node); mask / base: the walker's abilities and link view (base may be null);
// dangerTeam: the tf_teams::Team number for the learned danger cost. Busy = this frame's search budget is spent (nothing kept: ask again); NoRoute = no route 1 (or fewer than 2 nodes)
Result Find( int from, int to, const unsigned char *goal, tf_nav::AbilityMask mask, const tf_nav::ILinkCost *base, int dangerTeam, float now, RouteSet &out );
float RouteLength( const tf_nav::Path &p );		// the length of the floor polyline of a path
void Points( const tf_nav::Path &p, float ( *out )[3], int cap, int &n );	// the node floor points of a path (n = min( count, cap ))
}
