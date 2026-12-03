/*
tf_bot_sites.cpp - Tactical Force P15o phase C: bomb sites from waypoints (see tf_bot_sites.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_sites.h"
#include <math.h>
#include <stdio.h>

namespace tf_bot
{
bool InBox( const SiteBox &b, const Vec3 &p )
{
	return p.x >= b.mins.x && p.x <= b.maxs.x && p.y >= b.mins.y && p.y <= b.maxs.y && p.z >= b.mins.z - 8.0f && p.z <= b.maxs.z + 8.0f;
}

float SiteDist( const Vec3 &a, const Vec3 &b )
{
	const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
	return sqrtf( dx * dx + dy * dy + dz * dz );
}

namespace
{
void Add( SiteNodes &s, int node )
{
	if( s.count < kMaxSiteNodes )
		s.nodes[s.count++] = node;
}
}

int ClassifySites( const SiteBox *sites, int nSites, const NodePt *nodes, int nNodes, SiteNodes *out, int *ignored, int ignoredMax, bool ignoreGoals )
{
	if( !out || nSites <= 0 )
		return 0;
	if( nSites > kMaxSites ) nSites = kMaxSites;
	for( int s = 0; s < nSites; s++ )
	{
		out[s].count = 0;
		out[s].source = SiteSource::None;
		out[s].straight = false;
	}
	int ignoredCount = 0;
	if( !sites || !nodes )
		return 0;
	// 1. goal waypoints
	if( !ignoreGoals )
		for( int i = 0; i < nNodes; i++ )
		{
			if( !nodes[i].goal )
				continue;
			int best = -1;
			float bestD = 1e9f;
			for( int s = 0; s < nSites; s++ )
			{
				const float d = SiteDist( nodes[i].floor, sites[s].centre );
				if(( InBox( sites[s], nodes[i].floor ) || d <= kGoalNearSite ) && d < bestD )
				{
					best = s;
					bestD = d;
				}
			}
			if( best < 0 )
			{
				if( ignored && ignoredCount < ignoredMax )
					ignored[ignoredCount] = i;
				ignoredCount++;
				continue;
			}
			Add( out[best], i );
			out[best].source = SiteSource::Pwf;
		}
	// 3. a site without a goal waypoint derives its nodes
	for( int s = 0; s < nSites; s++ )
	{
		if( out[s].count > 0 )
			continue;
		for( int i = 0; i < nNodes; i++ )
			if( nodes[i].usable && InBox( sites[s], nodes[i].floor ))
				Add( out[s], i );
		if( out[s].count > 0 )
		{
			out[s].source = SiteSource::Derived;
			continue;
		}
		int nearest = -1;
		float nearD = kDeriveNear;
		for( int i = 0; i < nNodes; i++ )
		{
			const float d = SiteDist( nodes[i].floor, sites[s].centre );
			if( nodes[i].usable && d <= nearD )
			{
				nearest = i;
				nearD = d;
			}
		}
		if( nearest >= 0 )
		{
			Add( out[s], nearest );
			out[s].source = SiteSource::Derived;
			out[s].straight = true;
		}
	}
	return ignoredCount;
}

void SiteName( int index, const char *label, char *out )
{
	if( !out )
		return;
	if( label && label[0] )
	{
		snprintf( out, 8, "%s", label );
		return;
	}
	if( index >= 0 && index < 26 )
	{
		out[0] = (char)( 'A' + index );
		out[1] = 0;
	}
	else
		snprintf( out, 8, "S%d", index );
}

int CampCandidates( const NodePt *nodes, const float *pathDist, const bool *lineClear, int nNodes, const Vec3 &centre, int *out, int max )
{
	if( !nodes || !pathDist || !out || max <= 0 )
		return 0;
	int n = 0;
	for( int i = 0; i < nNodes && n < max; i++ )
		if( nodes[i].usable && ( nodes[i].camp || nodes[i].sniper ) && pathDist[i] >= 0.0f && pathDist[i] <= kCampReach )
			out[n++] = i;
	if( n > 0 )
		return n;
	for( int i = 0; i < nNodes && n < max; i++ )
	{
		const float d = SiteDist( nodes[i].floor, centre );
		if( nodes[i].usable && lineClear && lineClear[i] && d >= kCampMinFallback && d <= kCampReach )
			out[n++] = i;
	}
	return n;
}
}
