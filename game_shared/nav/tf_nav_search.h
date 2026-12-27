/*
tf_nav_search.h - Tactical Force P14b: A* path search over the waypoint graph (engine-free)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/source/navigate.cpp (PriorityQueue, Bot::FindPath, GF_Cost).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_nav_graph.h"
#include "tf_nav_blockers.h"

namespace tf_nav
{
class IEdgeFilter { public: virtual ~IEdgeFilter() {} virtual bool Allowed( int from, int slot ) const = 0; };
enum class SearchResult { Found, NoPath, BadStart, BadGoal, Disabled, Busy };
const char *SearchResultName( SearchResult r );
struct Path { int nodes[kMaxNodes]; int count; float cost; };
struct SearchScratch;	// opaque, sized to kMaxNodes; one per caller (no heap churn per search)
SearchScratch *CreateScratch( void );
void DestroyScratch( SearchScratch *s );
constexpr float kCrouchCostScale = 3.0f;
// Disabled: the mask cannot move at all. BadStart / BadGoal: invalid or not allowed for the mask. start == goal: a 1-node path.
SearchResult FindPath( const Graph &g, int start, int goal, AbilityMask m, const IEdgeFilter *filter, SearchScratch &scratch, Path &out );
// P14g: the same with a per-agent link view: a link the cost does not allow is skipped, its ExtraCost is added to the link length (nullptr = no change)
SearchResult FindPath( const Graph &g, int start, int goal, AbilityMask m, const IEdgeFilter *filter, const ILinkCost *cost, SearchScratch &scratch, Path &out );

// P15cm.7c (H50): the cheapest route from start to ANY node whose goal flag (goal[node], one byte per graph node) is set: the nearest goal by route length, not by straight line.
// Same link rules as FindPath; Dijkstra (no heuristic). out ends at that node; BadGoal when no node is flagged or allowed.
SearchResult FindPathToAny( const Graph &g, int start, const unsigned char *goal, AbilityMask m, const IEdgeFilter *filter, const ILinkCost *cost, SearchScratch &scratch, Path &out );

// A short list of links an agent avoids until a time (capacity 4 by default, up to kMaxBlacklist; the oldest entry is replaced when full)
constexpr int kMaxBlacklist = 16;
class EdgeBlacklist
{
public:
	explicit EdgeBlacklist( int capacity = 4 ) : m_cap( capacity < 1 ? 1 : ( capacity > kMaxBlacklist ? kMaxBlacklist : capacity )) {}
	void Remove( int from, int to );						// P15cg.1: drops one link
	int Capacity( void ) const { return m_cap; }
	void Add( int from, int to, float until );
	bool Blocked( int from, int to, float now ) const;
	void Clear( void );
	int ForgetTouching( const int *nodes, int count );	// drops every entry whose from or to is one of the nodes (an NPC died there: the spot is free); returns how many
private:
	struct Entry { int from, to; float until; int serial; bool used; };
	Entry m_e[kMaxBlacklist] = {};
	int m_cap = 4;
	int m_serial = 0;
};
}
