/*
tf_navmesh_compile.cpp - Tactical Force P15cb.1: navigation mesh -> waypoint graph compiler (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_navmesh_compile.h"
#include <map>
#include <set>
#include <algorithm>
#include <math.h>

using namespace tf_nav;
using namespace tf_navmesh;

namespace tf_navmesh_compile
{
namespace
{
const float kTouchEps = 0.5f;

// a group of one or more original areas that share one node
struct Group
{
	int members;
	float size;				// summed area (x * y)
	Vec3 lo, hi;			// bounding box (x, y)
	float sumX, sumY, sumZ;	// size-weighted centre sums
	int root;				// the surviving original area index
};

float Overlap( float a0, float a1, float b0, float b1 )
{
	return std::min( a1, b1 ) - std::max( a0, b0 );
}

// length of the shared border of two rectangles (0 when they do not touch)
float SharedEdge( const Vec3 &alo, const Vec3 &ahi, const Vec3 &blo, const Vec3 &bhi )
{
	const bool touchX = fabsf( ahi.x - blo.x ) <= kTouchEps || fabsf( bhi.x - alo.x ) <= kTouchEps;
	const bool touchY = fabsf( ahi.y - blo.y ) <= kTouchEps || fabsf( bhi.y - alo.y ) <= kTouchEps;
	const float oy = Overlap( alo.y, ahi.y, blo.y, bhi.y ), ox = Overlap( alo.x, ahi.x, blo.x, bhi.x );
	float len = 0.0f;
	if( touchX && oy > 0.0f ) len = std::max( len, oy );
	if( touchY && ox > 0.0f ) len = std::max( len, ox );
	return len;
}

// middle of the shared border; false when the rectangles do not touch
bool EdgeMiddle( const Vec3 &alo, const Vec3 &ahi, const Vec3 &blo, const Vec3 &bhi, float &x, float &y )
{
	const float oy = Overlap( alo.y, ahi.y, blo.y, bhi.y ), ox = Overlap( alo.x, ahi.x, blo.x, bhi.x );
	if( oy > 0.0f )
	{
		if( fabsf( ahi.x - blo.x ) <= kTouchEps ) { x = ahi.x; y = ( std::max( alo.y, blo.y ) + std::min( ahi.y, bhi.y )) * 0.5f; return true; }
		if( fabsf( bhi.x - alo.x ) <= kTouchEps ) { x = alo.x; y = ( std::max( alo.y, blo.y ) + std::min( ahi.y, bhi.y )) * 0.5f; return true; }
	}
	if( ox > 0.0f )
	{
		if( fabsf( ahi.y - blo.y ) <= kTouchEps ) { y = ahi.y; x = ( std::max( alo.x, blo.x ) + std::min( ahi.x, bhi.x )) * 0.5f; return true; }
		if( fabsf( bhi.y - alo.y ) <= kTouchEps ) { y = alo.y; x = ( std::max( alo.x, blo.x ) + std::min( ahi.x, bhi.x )) * 0.5f; return true; }
	}
	return false;
}

struct Cand { int to; uint16_t flags; uint8_t derived; float dist; };

int Octant( const Vec3 &from, const Vec3 &to )
{
	const float dx = to.x - from.x, dy = to.y - from.y;
	if( dx == 0.0f && dy == 0.0f )
		return 0;
	const float pi = 3.14159265358979f;
	int o = (int)floorf(( atan2f( dy, dx ) + pi ) / ( pi / 4.0f ));
	return o < 0 ? 0 : ( o > 7 ? 7 : o );
}

bool CandLess( const Cand &a, const Cand &b )
{
	if( a.dist != b.dist ) return a.dist < b.dist;
	return a.to < b.to;
}

// keeps at most `slots` of the normal candidates: the nearest one of every occupied octant first, then the nearest remaining
void PickLinks( const Vec3 &from, const Graph &g, std::vector<Cand> &normal, int slots, std::vector<Cand> &kept )
{
	if( slots <= 0 )
		return;
	if( (int)normal.size() <= slots )
	{
		kept.insert( kept.end(), normal.begin(), normal.end());
		return;
	}
	std::vector<char> taken( normal.size(), 0 );
	std::vector<int> best( 8, -1 );
	for( size_t i = 0; i < normal.size(); i++ )
	{
		const int o = Octant( from, g.At( normal[i].to ).floor );
		if( best[o] < 0 || CandLess( normal[i], normal[best[o]] ))
			best[o] = (int)i;
	}
	std::vector<int> picks;
	for( int o = 0; o < 8; o++ )
		if( best[o] >= 0 ) picks.push_back( best[o] );
	std::sort( picks.begin(), picks.end(), [&]( int a, int b ) { return CandLess( normal[a], normal[b] ); } );
	if( (int)picks.size() > slots )
		picks.resize( slots );
	for( int i : picks ) taken[i] = 1;
	int left = slots - (int)picks.size();
	std::vector<int> rest;
	for( size_t i = 0; i < normal.size(); i++ )
		if( !taken[i] ) rest.push_back( (int)i );
	std::sort( rest.begin(), rest.end(), [&]( int a, int b ) { return CandLess( normal[a], normal[b] ); } );
	for( int i = 0; i < left && i < (int)rest.size(); i++ ) taken[rest[i]] = 1;
	for( size_t i = 0; i < normal.size(); i++ )
		if( taken[i] ) kept.push_back( normal[i] );
}
}

bool Compile( const Mesh &m, const CompileParams &p, const IReachProbe *probe, Graph &out, CompileReport &rep )
{
	out.Clear();
	rep = CompileReport();
	const int N = (int)m.areas.size();
	if( N == 0 )
		return false;
	const int maxNodes = std::max( 1, std::min( p.maxNodes, kMaxNodes ));

	// ---- groups (coarsening) ----
	std::vector<int> parent( N );
	std::vector<Group> grp( N );
	for( int i = 0; i < N; i++ )
	{
		const Area &a = m.areas[i];
		const Vec3 c = AreaCentre( a );
		const float sz = std::max( 1.0f, ( a.hi.x - a.lo.x ) * ( a.hi.y - a.lo.y ));
		parent[i] = i;
		grp[i].members = 1;
		grp[i].size = sz;
		grp[i].lo = a.lo; grp[i].hi = a.hi;
		grp[i].sumX = c.x * sz; grp[i].sumY = c.y * sz; grp[i].sumZ = c.z * sz;
		grp[i].root = i;
	}
	auto Find = [&]( int i ) { while( parent[i] != i ) { parent[i] = parent[parent[i]]; i = parent[i]; } return i; };

	std::vector<int> ladderIdx;
	for( size_t i = 0; i < m.ladders.size(); i++ )
		if( m.ladders[i].bottomArea < (uint32_t)N && m.ladders[i].topArea < (uint32_t)N )
			ladderIdx.push_back( (int)i );

	std::set<std::pair<int, int>> walk;
	for( const Connection &c : m.conns )
		if( c.kind == ConnKind::Walk && c.from < (uint32_t)N && c.to < (uint32_t)N && c.from != c.to )
			walk.insert( std::make_pair( (int)c.from, (int)c.to ));
	std::vector<std::map<int, float>> adj( N );
	for( const std::pair<int, int> &w : walk )
	{
		if( w.first > w.second || !walk.count( std::make_pair( w.second, w.first )))
			continue;
		const Area &a = m.areas[w.first], &b = m.areas[w.second];
		float len = SharedEdge( a.lo, a.hi, b.lo, b.hi );
		if( len <= 0.0f ) len = 1.0f;
		adj[w.first][w.second] = len;
		adj[w.second][w.first] = len;
	}

	int alive = N;
	const int ladderNodes = 2 * (int)ladderIdx.size();
	int anchorWant = 0;
	for( const Connection &c : m.conns )
		if( c.hasPos && c.kind != ConnKind::Walk && c.kind != ConnKind::Ladder ) // jumps, crouch-jumps and drops
			anchorWant++;
	const int portalWant = probe ? N / 5 : 0;			// portals: about one per five areas on the measured maps (15 to 21 %)
	const int reserve = std::min( anchorWant + portalWant, maxNodes / 2 );		// room for the take-off nodes and the portals; they are only added while the budget allows
	while( alive + ladderNodes + reserve > maxNodes )
	{
		int src = -1, dst = -1;
		for( int g = 0; g < N; g++ )
		{
			if( parent[g] != g )
				continue;
			if( src >= 0 && grp[g].size >= grp[src].size )
				continue;					// not smaller than the best source so far (ties keep the lowest index)
			int bestN = -1;
			float bestLen = 0.0f;
			for( const std::pair<const int, float> &e : adj[g] )
				if( m.areas[e.first].attrs == m.areas[g].attrs && ( bestN < 0 || e.second > bestLen ))
				{
					bestN = e.first;
					bestLen = e.second;
				}
			if( bestN >= 0 )
			{
				src = g;
				dst = bestN;
			}
		}
		if( src < 0 )
			break;							// nothing left that may be merged
		parent[src] = dst;
		Group &t = grp[dst], &s = grp[src];
		t.members += s.members;
		t.size += s.size;
		t.lo.x = std::min( t.lo.x, s.lo.x ); t.lo.y = std::min( t.lo.y, s.lo.y );
		t.hi.x = std::max( t.hi.x, s.hi.x ); t.hi.y = std::max( t.hi.y, s.hi.y );
		t.sumX += s.sumX; t.sumY += s.sumY; t.sumZ += s.sumZ;
		for( const std::pair<const int, float> &e : adj[src] )
		{
			adj[e.first].erase( src );
			if( e.first == dst )
				continue;
			adj[dst][e.first] += e.second;
			adj[e.first][dst] = adj[dst][e.first];
		}
		adj[src].clear();
		alive--;
		rep.coarsened++;
	}

	// ---- nodes ----
	std::vector<int> nodeOfGroup( N, -1 );
	rep.nodeOfArea.assign( N, -1 );
	for( int g = 0; g < N; g++ )
	{
		if( parent[g] != g )
			continue;
		const Area &a = m.areas[g];
		const Group &gr = grp[g];
		Vec3 floor;
		float half;
		if( gr.members == 1 )
		{
			const Vec3 c = AreaCentre( a );
			floor = MakeVec3( c.x, c.y, AreaFloorZ( a, c.x, c.y ));
			half = std::min( a.hi.x - a.lo.x, a.hi.y - a.lo.y ) * 0.5f;
		}
		else
		{
			floor = MakeVec3( gr.sumX / gr.size, gr.sumY / gr.size, gr.sumZ / gr.size );
			half = std::min( gr.hi.x - gr.lo.x, gr.hi.y - gr.lo.y ) * 0.5f;
		}
		Node n = {};
		n.floor = floor;
		n.origin = MakeVec3( floor.x, floor.y, floor.z + (( a.attrs & kAreaCrouch ) ? kCrouchOffset : kStandOffset ));
		n.radius = std::max( p.minRadius, std::min( p.maxRadius, half ));
		if( a.attrs & kAreaCrouch ) n.flags |= kNodeCrouch;
		if( a.attrs & ( kAreaBombSite | kAreaVipZone )) n.flags |= kNodeGoal;
		if( a.attrs & kAreaRescue ) n.flags |= kNodeRescue;
		if( a.attrs & kAreaSpawnT ) n.flags |= kNodeTerrorist;
		if( a.attrs & kAreaSpawnCT ) n.flags |= kNodeCounter;
		const int id = out.AddNode( n );			// an area node is never held back by maxNodes (the coarsening aims at it); only the graph limit refuses it
		if( id < 0 ) rep.nodesSkipped++;
		nodeOfGroup[g] = id;
		if( id >= 0 )
			rep.areaOfNode.push_back( g );
	}
	for( const Spot &s : m.spots )
	{
		if( p.spotNodes || s.area >= (uint32_t)N )
			continue;
		const int id = nodeOfGroup[Find( (int)s.area )];
		if( id < 0 )
			continue;
		if( s.flags & kSpotCover ) out.Mutable( id ).flags |= kNodeCamp;
		if( s.flags & ( kSpotSniper | kSpotIdealSniper )) out.Mutable( id ).flags |= kNodeSniper;
	}
	for( int a = 0; a < N; a++ )
		rep.nodeOfArea[a] = nodeOfGroup[Find( a )];
	const int groupNodes = out.Count();

	// ---- directed group links (best kind per pair: Walk, then JumpUp, then Drop) ----
	struct DirLink { ConnKind kind; Vec3 out; bool hasPos; };
	std::map<std::pair<int, int>, DirLink> dir;
	for( const Connection &c : m.conns )
	{
		if( c.kind == ConnKind::Ladder || c.from >= (uint32_t)N || c.to >= (uint32_t)N || (uint8_t)c.kind > (uint8_t)ConnKind::CrouchJump )
			continue;
		const int a = Find( (int)c.from ), b = Find( (int)c.to );
		if( a == b || nodeOfGroup[a] < 0 || nodeOfGroup[b] < 0 )
			continue;
		const std::pair<int, int> key = std::make_pair( a, b );
		std::map<std::pair<int, int>, DirLink>::iterator it = dir.find( key );
		if( it == dir.end() || (uint8_t)c.kind < (uint8_t)it->second.kind )
		{
			DirLink dl = { c.kind, c.outPos, c.hasPos != 0 };
			dir[key] = dl;
		}
	}

	// ---- ladder nodes ----
	struct LadderNodes { int bottom, top, bottomArea, topArea; };
	std::vector<LadderNodes> lad;
	for( int li : ladderIdx )
	{
		const Ladder &l = m.ladders[li];
		LadderNodes ln = { -1, -1, Find( (int)l.bottomArea ), Find( (int)l.topArea ) };
		Node nb = {}, nt = {};
		nb.floor = l.bottom; nb.origin = MakeVec3( l.bottom.x, l.bottom.y, l.bottom.z + kStandOffset );
		nt.floor = l.top; nt.origin = MakeVec3( l.top.x, l.top.y, l.top.z + kStandOffset );
		nb.flags = nt.flags = kNodeLadder;
		nb.radius = nt.radius = p.minRadius;
		ln.bottom = out.AddNode( nb );
		ln.top = out.AddNode( nt );
		if( ln.bottom < 0 ) rep.nodesSkipped++;
		if( ln.top < 0 ) rep.nodesSkipped++;
		if( ln.bottom >= 0 ) { rep.areaOfNode.push_back( -1 ); rep.ladderNodes++; }
		if( ln.top >= 0 ) { rep.areaOfNode.push_back( -1 ); rep.ladderNodes++; }
		lad.push_back( ln );
	}

	// ---- take-off nodes: where a jump or a drop really starts ----
	std::map<std::pair<int, int>, int> anchorOf;
	struct AnchorInfo { int node, toNode, fromNode; uint16_t flags; uint8_t derived; };
	std::vector<AnchorInfo> anchors;
	for( const std::pair<const std::pair<int, int>, DirLink> &e : dir )
	{
		const DirLink &dl = e.second;
		if( dl.kind == ConnKind::Walk || !dl.hasPos )
			continue;
		const Node &na = out.At( nodeOfGroup[e.first.first] ), &nb = out.At( nodeOfGroup[e.first.second] );
		const bool jump = dl.kind == ConnKind::JumpUp || dl.kind == ConnKind::CrouchJump;
		const bool cjump = dl.kind == ConnKind::CrouchJump;
		if( !jump && !( probe && !probe->Direct( na.floor, nb.floor )))
			continue;					// a drop that is a straight walk off the edge needs no node
		Node tn = {};
		tn.floor = dl.out;
		tn.origin = MakeVec3( dl.out.x, dl.out.y, dl.out.z + kStandOffset );
		tn.radius = p.minRadius;
		const int id = out.Count() < maxNodes ? out.AddNode( tn ) : -1;
		if( id < 0 )
		{
			rep.anchorsSkipped++;
			continue;
		}
		rep.areaOfNode.push_back( -1 );
		rep.anchors++;
		anchorOf[e.first] = id;
		AnchorInfo ai = { id, nodeOfGroup[e.first.second], nodeOfGroup[e.first.first], cjump ? (uint16_t)( kLinkJump | kLinkCrouchJump ) : ( jump ? (uint16_t)kLinkJump : (uint16_t)0 ), jump ? (uint8_t)0 : (uint8_t)kLinkDerivedDrop };
		anchors.push_back( ai );
	}

	// ---- portal nodes (only with a probe) ----
	std::map<std::pair<int, int>, int> redirect;		// directed group link -> portal node it goes through
	struct PortalInfo { int node, a, b; bool ab, ba; };
	std::vector<PortalInfo> portals;
	if( probe )
	{
		std::set<std::pair<int, int>> pairs;
		for( const std::pair<const std::pair<int, int>, DirLink> &e : dir )
			if( e.second.kind == ConnKind::Walk )
				pairs.insert( std::make_pair( std::min( e.first.first, e.first.second ), std::max( e.first.first, e.first.second )));
		for( const std::pair<int, int> &pr : pairs )
		{
			const int a = pr.first, b = pr.second;
			std::map<std::pair<int, int>, DirLink>::const_iterator iab = dir.find( std::make_pair( a, b )), iba = dir.find( std::make_pair( b, a ));
			const bool ab = iab != dir.end() && iab->second.kind == ConnKind::Walk, ba = iba != dir.end() && iba->second.kind == ConnKind::Walk;
			const Node &na = out.At( nodeOfGroup[a] ), &nb = out.At( nodeOfGroup[b] );
			const bool ok = ( !ab || probe->Direct( na.floor, nb.floor )) && ( !ba || probe->Direct( nb.floor, na.floor ));
			if( ok )
				continue;
			Vec3 floor = MakeVec3(( na.floor.x + nb.floor.x ) * 0.5f, ( na.floor.y + nb.floor.y ) * 0.5f, ( na.floor.z + nb.floor.z ) * 0.5f );
			float ex, ey;
			if( EdgeMiddle( grp[a].lo, grp[a].hi, grp[b].lo, grp[b].hi, ex, ey ))
			{
				floor.x = ex;
				floor.y = ey;
			}
			Node pn = {};
			pn.floor = floor;
			pn.origin = MakeVec3( floor.x, floor.y, floor.z + kStandOffset );
			pn.radius = p.minRadius;
			const int id = out.Count() < maxNodes ? out.AddNode( pn ) : -1;
			if( id < 0 )
			{
				rep.portalsSkipped++;		// no room: the direct link stays, and it is counted and logged
				continue;
			}
			rep.areaOfNode.push_back( -1 );
			rep.portals++;
			PortalInfo pi = { id, a, b, ab, ba };
			portals.push_back( pi );
			if( ab ) redirect[std::make_pair( a, b )] = id;
			if( ba ) redirect[std::make_pair( b, a )] = id;
		}
	}

	// ---- spot nodes (P15cb.3): a leaf node at each cover or sniper spot, only while the budget allows ----
	std::vector<std::vector<int>> spotsOf( groupNodes );
	if( p.spotNodes )
	{
		for( const Spot &s : m.spots )
		{
			if( s.area >= (uint32_t)N || !( s.flags & ( kSpotCover | kSpotSniper | kSpotIdealSniper )))
				continue;
			const int an = nodeOfGroup[Find( (int)s.area )];
			if( an < 0 )
				continue;
			if( out.Count() >= maxNodes )
			{
				rep.spotNodesSkipped++;
				continue;
			}
			const bool crouch = ( m.areas[s.area].attrs & kAreaCrouch ) != 0;
			Node sn = {};
			sn.floor = s.pos;
			sn.origin = MakeVec3( s.pos.x, s.pos.y, s.pos.z + ( crouch ? kCrouchOffset : kStandOffset ));
			sn.radius = p.minRadius;
			if( crouch ) sn.flags |= kNodeCrouch;
			if( s.flags & kSpotCover ) sn.flags |= kNodeCamp;
			if( s.flags & ( kSpotSniper | kSpotIdealSniper )) sn.flags |= kNodeSniper;
			const int id = out.AddNode( sn );
			if( id < 0 )
			{
				rep.spotNodesSkipped++;
				continue;
			}
			rep.areaOfNode.push_back( -1 );
			rep.spotNodes++;
			spotsOf[an].push_back( id );
		}
	}

	// ---- links ----
	auto Add = [&]( int from, int to, uint16_t flags, uint8_t derived ) {
		Link l = {};
		l.to = (int16_t)to;
		l.flags = flags;
		l.derived = derived;
		l.distance = Dist3( out.At( from ).floor, out.At( to ).floor );
		if( out.AddLink( from, l )) rep.links++;
		else rep.droppedLinks++;
	};
	std::vector<std::vector<Cand>> normal( groupNodes ), mandatory( groupNodes );
	auto MakeCand = [&]( int fromNode, int toNode, uint16_t flags, uint8_t derived ) {
		Cand c = { toNode, flags, derived, Dist3( out.At( fromNode ).floor, out.At( toNode ).floor ) };
		return c;
	};
	for( const std::pair<const std::pair<int, int>, DirLink> &e : dir )
	{
		const int fromNode = nodeOfGroup[e.first.first];
		int toNode = nodeOfGroup[e.first.second];
		std::map<std::pair<int, int>, int>::const_iterator r = redirect.find( e.first );
		if( r != redirect.end() )
			toNode = r->second;
		const uint16_t fl = e.second.kind == ConnKind::CrouchJump ? (uint16_t)( kLinkJump | kLinkCrouchJump ) : ( e.second.kind == ConnKind::JumpUp ? (uint16_t)kLinkJump : (uint16_t)0 );
		const uint8_t dv = e.second.kind == ConnKind::Drop ? (uint8_t)kLinkDerivedDrop : (uint8_t)0;
		std::map<std::pair<int, int>, int>::const_iterator an = anchorOf.find( e.first );
		if( an != anchorOf.end() )
			normal[fromNode].push_back( MakeCand( fromNode, an->second, 0, 0 ));		// the take-off node is reached by a plain walk
		else
			normal[fromNode].push_back( MakeCand( fromNode, toNode, fl, dv ));
	}
	for( const LadderNodes &ln : lad )
	{
		if( ln.bottom < 0 || ln.top < 0 )
			continue;
		const int ab = nodeOfGroup[ln.bottomArea], at = nodeOfGroup[ln.topArea];
		if( ab >= 0 ) mandatory[ab].push_back( MakeCand( ab, ln.bottom, 0, 0 ));
		if( at >= 0 ) mandatory[at].push_back( MakeCand( at, ln.top, 0, 0 ));
		Add( ln.bottom, ln.top, 0, 0 );
		Add( ln.top, ln.bottom, 0, 0 );
		if( ab >= 0 ) Add( ln.bottom, ab, 0, 0 );
		if( at >= 0 ) Add( ln.top, at, 0, 0 );
	}
	for( int n = 0; n < groupNodes; n++ )
	{
		std::vector<Cand> &mand = mandatory[n];
		int slots = kMaxLinks - (int)spotsOf[n].size();		// room for the links to the spot nodes
		for( size_t i = 0; i < mand.size(); i++ )
		{
			if( slots > 0 ) { Add( n, mand[i].to, mand[i].flags, mand[i].derived ); slots--; }
			else rep.droppedLinks++;
		}
		std::vector<Cand> kept;
		PickLinks( out.At( n ).floor, out, normal[n], slots, kept );
		rep.droppedLinks += (int)normal[n].size() - (int)kept.size();
		std::sort( kept.begin(), kept.end(), []( const Cand &a, const Cand &b ) { return a.to < b.to; } );
		for( const Cand &c : kept )
			Add( n, c.to, c.flags, c.derived );
		for( int sid : spotsOf[n] )
		{
			Add( n, sid, 0, 0 );
			Add( sid, n, 0, 0 );
		}
	}
	for( const AnchorInfo &ai : anchors )
	{
		Add( ai.node, ai.toNode, ai.flags, ai.derived );
		// P15cm.9: a take-off node lies on the floor of the area it leaves, and an agent that stands nearest to it (a hostage that cannot take the jump) starts its search there: a plain walk back to the area's node
		// (cs_militia mesh: a hostage stood 21 u from the take-off of a crouch jump, its nearest node, and had no route at all)
		if( ai.fromNode >= 0 )
			Add( ai.node, ai.fromNode, 0, 0 );
	}
	for( const PortalInfo &pi : portals )
	{
		if( pi.ab ) Add( pi.node, nodeOfGroup[pi.b], 0, 0 );
		if( pi.ba ) Add( pi.node, nodeOfGroup[pi.a], 0, 0 );
	}

	rep.nodes = out.Count();
	rep.wanted = rep.nodes + rep.nodesSkipped + rep.anchorsSkipped + rep.portalsSkipped + rep.spotNodesSkipped;
	for( int i = 0; i < out.Count(); i++ )
	{
		const uint32_t f = out.At( i ).flags;
		if( f & kNodeGoal ) rep.goalNodes++;
		if( f & kNodeRescue ) rep.rescueNodes++;
		if( f & kNodeCamp ) rep.campNodes++;
		if( f & kNodeSniper ) rep.sniperNodes++;
	}
	return true;
}
}
