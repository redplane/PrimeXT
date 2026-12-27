/*
tf_nav_graph.h - Tactical Force P14b: the waypoint graph, ability rules, nearest search, coverage (engine-free)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/source/waypoint.cpp (Waypoint::FindNearest).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_nav_types.h"
#include <vector>

namespace tf_nav
{
class ILinkCost;
struct Link { int16_t to; uint16_t flags; uint8_t derived; float distance; Vec3 jumpVelocity; };
// origin: the waypoint as stored in the file (player hull centre); floor: where an agent's feet go (the adapter derives it)
struct Node { Vec3 origin; Vec3 floor; uint32_t flags; float radius; uint8_t derived; uint8_t linkCount; Link links[kMaxLinks]; };
struct LoadReport { int nodes, links, jump, crouch, ladder, lift, water, noFloor, ignoredLinks, badPathNumber; };

class Graph
{
public:
	void Clear( void );
	int Count( void ) const { return (int)m_nodes.size(); }
	bool Valid( int node ) const { return node >= 0 && node < (int)m_nodes.size(); }
	const Node &At( int node ) const { return m_nodes[node]; }
	Node &Mutable( int node ) { return m_nodes[node]; }		// adapter only: floor, derived flags
	int AddNode( const Node &n );							// loader and tests; -1 when full (kMaxNodes)
	bool AddLink( int from, const Link &l );				// false when the node is full or invalid
	void SetLoadCounters( int ignoredLinks, int badPathNumber ) { m_ignored = ignoredLinks; m_badPath = badPathNumber; }

	bool NodeAllowed( int node, AbilityMask m ) const;
	bool LinkAllowed( int from, int slot, AbilityMask m ) const;
	// allowed nodes whose floor point is within maxDist of p, nearest first (at most maxOut, 64 max); returns the count
	int NearestCandidates( const Vec3 &p, AbilityMask m, float maxDist, int *out, int maxOut ) const;
	struct Coverage { int allowedNodes; int components; int largest; };
	Coverage Analyse( AbilityMask m ) const;				// strongly connected components of the allowed subgraph
	LoadReport Report( void ) const;
	// component id per node for the allowed subgraph (-1 = not allowed); returns the component count
	int Components( AbilityMask m, std::vector<int> &compOut ) const;
	// P15cm.7c: the same for an agent with a link view (a link the cost does not allow is not an edge): the components a hostage walks, not the ones a player does
	int Components( AbilityMask m, const ILinkCost *cost, std::vector<int> &compOut ) const;

private:
	std::vector<Node> m_nodes;
	int m_ignored = 0, m_badPath = 0;
};

MoveStyle StyleFor( const Graph &g, int from, int slot, AbilityMask m );
// a random allowed node in the same strongly connected component as `from`, at least minDist away (3D, floor points);
// roll in [0,1) picks among the candidates in index order; -1 if none
int PickRandomNode( const Graph &g, int from, AbilityMask m, float minDist, float roll );
}
