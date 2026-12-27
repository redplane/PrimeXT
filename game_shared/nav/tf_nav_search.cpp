/*
tf_nav_search.cpp - Tactical Force P14b: A* path search (engine-free)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/source/navigate.cpp (PriorityQueue, Bot::FindPath, GF_Cost).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_search.h"

namespace tf_nav
{
namespace
{
struct HeapItem { float f; int node; };
constexpr int kHeapMax = kMaxNodes * kMaxLinks + 1;
}

struct SearchScratch
{
	float g[kMaxNodes];
	int parent[kMaxNodes];
	bool closed[kMaxNodes];
	HeapItem heap[kHeapMax];
	int heapSize;

	void Push( float f, int node )
	{
		int i = heapSize++;
		while( i > 0 )
		{
			const int p = ( i - 1 ) / 2;
			if( heap[p].f <= f )
				break;
			heap[i] = heap[p];
			i = p;
		}
		heap[i].f = f;
		heap[i].node = node;
	}

	HeapItem Pop( void )
	{
		const HeapItem top = heap[0];
		const HeapItem last = heap[--heapSize];
		int i = 0;
		while( true )
		{
			int c = i * 2 + 1;
			if( c >= heapSize )
				break;
			if( c + 1 < heapSize && heap[c + 1].f < heap[c].f )
				c++;
			if( heap[c].f >= last.f )
				break;
			heap[i] = heap[c];
			i = c;
		}
		if( heapSize > 0 )
			heap[i] = last;
		return top;
	}
};

SearchScratch *CreateScratch( void ) { return new SearchScratch(); }
void DestroyScratch( SearchScratch *s ) { delete s; }

const char *SearchResultName( SearchResult r )
{
	switch( r )
	{
	case SearchResult::Found: return "Found";
	case SearchResult::NoPath: return "NoPath";
	case SearchResult::BadStart: return "BadStart";
	case SearchResult::BadGoal: return "BadGoal";
	case SearchResult::Disabled: return "Disabled";
	case SearchResult::Busy: return "Busy";
	}
	return "Unknown";
}

SearchResult FindPath( const Graph &g, int start, int goal, AbilityMask m, const IEdgeFilter *filter, SearchScratch &s, Path &out )
{
	return FindPath( g, start, goal, m, filter, nullptr, s, out );
}

SearchResult FindPath( const Graph &g, int start, int goal, AbilityMask m, const IEdgeFilter *filter, const ILinkCost *linkCost, SearchScratch &s, Path &out )
{
	out.count = 0;
	out.cost = 0.0f;
	if( !( m & kAbilityFootOnly ))
		return SearchResult::Disabled;
	if( !g.NodeAllowed( start, m ))
		return SearchResult::BadStart;
	if( !g.NodeAllowed( goal, m ))
		return SearchResult::BadGoal;
	if( start == goal )
	{
		out.nodes[0] = start;
		out.count = 1;
		return SearchResult::Found;
	}

	const int n = g.Count();
	for( int i = 0; i < n; i++ )
	{
		s.g[i] = 1e30f;
		s.parent[i] = -1;
		s.closed[i] = false;
	}
	s.heapSize = 0;
	const Vec3 goalOrigin = g.At( goal ).origin;
	s.g[start] = 0.0f;
	s.Push( Dist3( g.At( start ).origin, goalOrigin ), start );

	while( s.heapSize > 0 )
	{
		const int v = s.Pop().node;
		if( s.closed[v] )
			continue;
		s.closed[v] = true;
		if( v == goal )
		{
			int len = 0;
			for( int c = goal; c != -1; c = s.parent[c] )
				len++;
			out.count = len;
			out.cost = s.g[goal];
			int idx = len;
			for( int c = goal; c != -1; c = s.parent[c] )
				out.nodes[--idx] = c;
			return SearchResult::Found;
		}
		const Node &a = g.At( v );
		for( int slot = 0; slot < a.linkCount; slot++ )
		{
			if( !g.LinkAllowed( v, slot, m ))
				continue;
			if( filter && !filter->Allowed( v, slot ))
				continue;
			if( linkCost && !linkCost->Allowed( v, slot ))
				continue;
			const Link &l = a.links[slot];
			const Node &b = g.At( l.to );
			if( s.closed[l.to] )
				continue;
			float cost = l.distance > 0.0f ? l.distance : Dist3( a.origin, b.origin );
			if(( a.flags | b.flags ) & kNodeCrouch )
				cost *= kCrouchCostScale;
			if( linkCost )
				cost += linkCost->ExtraCost( v, slot );
			const float ng = s.g[v] + cost;
			if( ng < s.g[l.to] )
			{
				s.g[l.to] = ng;
				s.parent[l.to] = v;
				s.Push( ng + Dist3( b.origin, goalOrigin ), l.to );
			}
		}
	}
	return SearchResult::NoPath;
}

SearchResult FindPathToAny( const Graph &g, int start, const unsigned char *goal, AbilityMask m, const IEdgeFilter *filter, const ILinkCost *linkCost, SearchScratch &s, Path &out )
{
	out.count = 0;
	out.cost = 0.0f;
	if( !( m & kAbilityFootOnly ))
		return SearchResult::Disabled;
	if( !g.NodeAllowed( start, m ))
		return SearchResult::BadStart;
	const int n = g.Count();
	bool any = false;
	for( int i = 0; i < n && !any; i++ )
		any = goal && goal[i] && g.NodeAllowed( i, m );
	if( !any )
		return SearchResult::BadGoal;
	for( int i = 0; i < n; i++ )
	{
		s.g[i] = 1e30f;
		s.parent[i] = -1;
		s.closed[i] = false;
	}
	s.heapSize = 0;
	s.g[start] = 0.0f;
	s.Push( 0.0f, start );
	while( s.heapSize > 0 )
	{
		const int v = s.Pop().node;
		if( s.closed[v] )
			continue;
		s.closed[v] = true;
		if( goal[v] )
		{
			int len = 0;
			for( int c = v; c != -1; c = s.parent[c] )
				len++;
			out.count = len;
			out.cost = s.g[v];
			int idx = len;
			for( int c = v; c != -1; c = s.parent[c] )
				out.nodes[--idx] = c;
			return SearchResult::Found;
		}
		const Node &a = g.At( v );
		for( int slot = 0; slot < a.linkCount; slot++ )
		{
			if( !g.LinkAllowed( v, slot, m ))
				continue;
			if( filter && !filter->Allowed( v, slot ))
				continue;
			if( linkCost && !linkCost->Allowed( v, slot ))
				continue;
			const Link &l = a.links[slot];
			const Node &b = g.At( l.to );
			if( s.closed[l.to] )
				continue;
			float cost = l.distance > 0.0f ? l.distance : Dist3( a.origin, b.origin );
			if(( a.flags | b.flags ) & kNodeCrouch )
				cost *= kCrouchCostScale;
			if( linkCost )
				cost += linkCost->ExtraCost( v, slot );
			const float ng = s.g[v] + cost;
			if( ng < s.g[l.to] )
			{
				s.g[l.to] = ng;
				s.parent[l.to] = v;
				s.Push( ng, l.to );
			}
		}
	}
	return SearchResult::NoPath;
}

void EdgeBlacklist::Add( int from, int to, float until )
{
	int slot = -1;
	for( int i = 0; i < m_cap; i++ )
		if( m_e[i].used && m_e[i].from == from && m_e[i].to == to )
			slot = i;						// refresh the same link
	if( slot < 0 )
		for( int i = 0; i < m_cap && slot < 0; i++ )
			if( !m_e[i].used )
				slot = i;
	if( slot < 0 )
	{
		slot = 0;							// full: replace the oldest
		for( int i = 1; i < m_cap; i++ )
			if( m_e[i].serial < m_e[slot].serial )
				slot = i;
	}
	m_e[slot].from = from;
	m_e[slot].to = to;
	m_e[slot].until = until;
	m_e[slot].serial = ++m_serial;
	m_e[slot].used = true;
}

bool EdgeBlacklist::Blocked( int from, int to, float now ) const
{
	for( int i = 0; i < m_cap; i++ )
		if( m_e[i].used && m_e[i].from == from && m_e[i].to == to && now < m_e[i].until )
			return true;
	return false;
}

int EdgeBlacklist::ForgetTouching( const int *nodes, int count )
{
	int n = 0;
	if( !nodes || count <= 0 )
		return 0;
	for( int i = 0; i < m_cap; i++ )
	{
		if( !m_e[i].used )
			continue;
		for( int k = 0; k < count; k++ )
			if( m_e[i].from == nodes[k] || m_e[i].to == nodes[k] )
			{
				m_e[i].used = false;
				n++;
				break;
			}
	}
	return n;
}

void EdgeBlacklist::Remove( int from, int to )
{
	for( int i = 0; i < m_cap; i++ )
		if( m_e[i].used && m_e[i].from == from && m_e[i].to == to )
			m_e[i].used = false;
}

void EdgeBlacklist::Clear( void )
{
	for( int i = 0; i < m_cap; i++ )
		m_e[i].used = false;
	m_serial = 0;
}
}
