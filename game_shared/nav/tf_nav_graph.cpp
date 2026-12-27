/*
tf_nav_graph.cpp - Tactical Force P14b: the waypoint graph (engine-free)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/source/waypoint.cpp (Waypoint::FindNearest).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_graph.h"
#include "tf_nav_takeoff.h"
#include "tf_nav_blockers.h"
#include <string.h>

namespace tf_nav
{
const char *AbilityName( Ability a )
{
	switch( a )
	{
	case kAbilityWalk: return "walk";
	case kAbilityRun: return "run";
	case kAbilityCrouchMove: return "crouch";
	case kAbilityJump: return "jump";
	case kAbilitySwim: return "swim";
	case kAbilityLadder: return "ladder";
	case kAbilityDrop: return "drop";
	}
	return "";
}

int FormatAbilities( AbilityMask m, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = 0;
	int len = 0;
	const Ability all[] = { kAbilityWalk, kAbilityRun, kAbilityCrouchMove, kAbilityJump, kAbilitySwim, kAbilityLadder, kAbilityDrop };
	for( Ability a : all )
	{
		if( !( m & a ))
			continue;
		const char *name = AbilityName( a );
		const int nameLen = (int)strlen( name );
		if( len + nameLen + ( len ? 1 : 0 ) >= size )
			break;
		if( len )
			out[len++] = '|';
		memcpy( out + len, name, nameLen );
		len += nameLen;
		out[len] = 0;
	}
	if( !len && size > 4 )
	{
		memcpy( out, "none", 5 );
		len = 4;
	}
	return len;
}

void Graph::Clear( void )
{
	m_nodes.clear();
	m_ignored = m_badPath = 0;
}

int Graph::AddNode( const Node &n )
{
	if( (int)m_nodes.size() >= kMaxNodes )
		return -1;
	m_nodes.push_back( n );
	return (int)m_nodes.size() - 1;
}

bool Graph::AddLink( int from, const Link &l )
{
	if( !Valid( from ) || m_nodes[from].linkCount >= kMaxLinks )
		return false;
	m_nodes[from].links[m_nodes[from].linkCount++] = l;
	return true;
}

bool Graph::NodeAllowed( int node, AbilityMask m ) const
{
	if( !Valid( node ) || !( m & kAbilityFootOnly ))
		return false;
	const Node &n = m_nodes[node];
	if( n.flags & kNodeLift )
		return false;							// no lift support yet
	if(( n.flags & kNodeCrouch ) && !( m & kAbilityCrouchMove ))
		return false;
	if(( n.flags & kNodeLadder ) && !( m & kAbilityLadder ))
		return false;
	if(( n.derived & kDerivedInWater ) && !( m & kAbilitySwim ))
		return false;
	return true;
}

bool Graph::LinkAllowed( int from, int slot, AbilityMask m ) const
{
	if( !NodeAllowed( from, m ) || slot < 0 || slot >= m_nodes[from].linkCount )
		return false;
	const Link &l = m_nodes[from].links[slot];
	if( !NodeAllowed( l.to, m ))
		return false;
	if(( l.flags & ( kLinkJump | kLinkDouble )) && !( m & kAbilityJump ))
		return false;
	if(( l.flags & kLinkCrouchJump ) && !( m & kAbilityCrouchMove ))
		return false;		// P15cb.6: the duck in the air needs a crouching agent
	if(( l.derived & kLinkDerivedDrop ) && !( m & kAbilityDrop ))
		return false;
	return true;
}

int Graph::NearestCandidates( const Vec3 &p, AbilityMask m, float maxDist, int *out, int maxOut ) const
{
	if( !out || maxOut <= 0 )
		return 0;
	if( maxOut > 64 )
		maxOut = 64;
	float dist[64];
	int count = 0;
	for( int i = 0; i < Count(); i++ )
	{
		if( !NodeAllowed( i, m ))
			continue;
		const float d = Dist3( p, m_nodes[i].floor );
		if( d > maxDist )
			continue;
		if( count == maxOut && d >= dist[count - 1] )
			continue;
		int pos = count < maxOut ? count++ : count - 1;
		while( pos > 0 && dist[pos - 1] > d )
		{
			dist[pos] = dist[pos - 1];
			out[pos] = out[pos - 1];
			pos--;
		}
		dist[pos] = d;
		out[pos] = i;
	}
	return count;
}

// iterative Tarjan over the allowed subgraph
int Graph::Components( AbilityMask m, std::vector<int> &comp ) const
{
	return Components( m, nullptr, comp );
}

int Graph::Components( AbilityMask m, const ILinkCost *cost, std::vector<int> &comp ) const
{
	const int n = Count();
	comp.assign( n, -1 );
	std::vector<int> index( n, -1 ), low( n, 0 ), stack, callNode, callSlot;
	std::vector<char> onStack( n, 0 );
	int counter = 0, comps = 0;
	for( int root = 0; root < n; root++ )
	{
		if( index[root] != -1 || !NodeAllowed( root, m ))
			continue;
		callNode.push_back( root );
		callSlot.push_back( 0 );
		index[root] = low[root] = counter++;
		stack.push_back( root );
		onStack[root] = 1;
		while( !callNode.empty())
		{
			const int v = callNode.back();
			const int s = callSlot.back();
			if( s < m_nodes[v].linkCount )
			{
				callSlot.back() = s + 1;
				if( !LinkAllowed( v, s, m ) || ( cost && !cost->Allowed( v, s )))
					continue;
				const int w = m_nodes[v].links[s].to;
				if( index[w] == -1 )
				{
					index[w] = low[w] = counter++;
					stack.push_back( w );
					onStack[w] = 1;
					callNode.push_back( w );
					callSlot.push_back( 0 );
				}
				else if( onStack[w] && index[w] < low[v] )
					low[v] = index[w];
			}
			else
			{
				if( low[v] == index[v] )
				{
					int w;
					do
					{
						w = stack.back();
						stack.pop_back();
						onStack[w] = 0;
						comp[w] = comps;
					} while( w != v );
					comps++;
				}
				callNode.pop_back();
				callSlot.pop_back();
				if( !callNode.empty())
				{
					const int parent = callNode.back();
					if( low[v] < low[parent] )
						low[parent] = low[v];
				}
			}
		}
	}
	return comps;
}

Graph::Coverage Graph::Analyse( AbilityMask m ) const
{
	Coverage c = {};
	std::vector<int> comp;
	c.components = Components( m, comp );
	std::vector<int> sizes( c.components, 0 );
	for( int id : comp )
	{
		if( id < 0 )
			continue;
		c.allowedNodes++;
		if( ++sizes[id] > c.largest )
			c.largest = sizes[id];
	}
	return c;
}

LoadReport Graph::Report( void ) const
{
	LoadReport r = {};
	r.nodes = Count();
	for( const Node &n : m_nodes )
	{
		r.links += n.linkCount;
		for( int s = 0; s < n.linkCount; s++ )
			if( n.links[s].flags & ( kLinkJump | kLinkDouble ))
				r.jump++;
		if( n.flags & kNodeCrouch ) r.crouch++;
		if( n.flags & kNodeLadder ) r.ladder++;
		if( n.flags & kNodeLift ) r.lift++;
		if( n.derived & kDerivedInWater ) r.water++;
		if( n.derived & kDerivedNoFloor ) r.noFloor++;
	}
	r.ignoredLinks = m_ignored;
	r.badPathNumber = m_badPath;
	return r;
}

MoveStyle StyleFor( const Graph &g, int from, int slot, AbilityMask m )
{
	const MoveStyle plain = ( m & kAbilityRun ) ? MoveStyle::Run : MoveStyle::Walk;
	if( !g.Valid( from ) || slot < 0 || slot >= g.At( from ).linkCount )
		return plain;
	const Node &a = g.At( from );
	const Link &l = a.links[slot];
	if( !g.Valid( l.to ))
		return plain;
	const Node &b = g.At( l.to );
	if( l.flags & kLinkCrouchJump )
		return MoveStyle::CrouchJump;
	if( l.flags & ( kLinkJump | kLinkDouble ))
		return LinkNeedsCrouchJump( b.floor.z - a.floor.z ) ? MoveStyle::CrouchJump : MoveStyle::Jump;		// a ledge above a standing jump is crouch-jumped, whoever made the link
	if( l.derived & kLinkDerivedDrop )
		return MoveStyle::Drop;
	if(( a.flags | b.flags ) & kNodeLadder )
		return MoveStyle::Ladder;
	if(( a.derived | b.derived ) & kDerivedInWater )
		return MoveStyle::Swim;
	if(( a.flags | b.flags ) & kNodeCrouch )
		return MoveStyle::Crouch;
	return plain;
}

int PickRandomNode( const Graph &g, int from, AbilityMask m, float minDist, float roll )
{
	if( !g.NodeAllowed( from, m ))
		return -1;
	std::vector<int> comp;
	g.Components( m, comp );
	std::vector<int> cand;
	for( int i = 0; i < g.Count(); i++ )
	{
		if( i == from || comp[i] != comp[from] )
			continue;
		if( Dist3( g.At( i ).floor, g.At( from ).floor ) < minDist )
			continue;
		cand.push_back( i );
	}
	if( cand.empty())
		return -1;
	if( !( roll >= 0.0f ))
		roll = 0.0f;
	int pick = (int)( roll * (float)cand.size());
	if( pick >= (int)cand.size())
		pick = (int)cand.size() - 1;
	return cand[pick];
}
}
