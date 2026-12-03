/*
tf_bot_sites.h - Tactical Force P15o phase C: the bomb sites of the map seen from the waypoint graph (engine-free, design 6.4)
Goal waypoints inside (or within 384 u of the centre of) a bomb target belong to it; a site without one derives its nodes from the graph; the camp
candidates of a site come from the camp / sniper nodes around it. Inputs are plain arrays so the tests need no engine.
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/waypoint.cpp (InitTypes: goal / camp / sniper lists) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot
Development Team. MIT notice: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr int kMaxSites = 4, kMaxSiteNodes = 16;
constexpr float kGoalNearSite = 384.0f, kDeriveNear = 512.0f, kCampReach = 1024.0f, kCampMinFallback = 256.0f;

struct SiteBox { Vec3 centre, mins, maxs; };		// the zone of a bomb target (a brush's bounds, or the point +- 256 u)
struct NodePt { Vec3 floor; bool goal, camp, sniper, usable; unsigned teamFlags; };	// teamFlags: tf_nav kNodeTerrorist / kNodeCounter bits as stored; usable = reachable by a bot
enum class SiteSource : unsigned char { Pwf = 0, Derived, None };
struct SiteNodes { int nodes[kMaxSiteNodes]; int count; SiteSource source; bool straight; };	// straight: the last step is a straight walk to the centre

bool InBox( const SiteBox &b, const Vec3 &p );
float SiteDist( const Vec3 &a, const Vec3 &b );
// Fills out[0..nSites). Returns how many goal nodes matched no site (listed in ignored[], at most ignoredMax). ignoreGoals: the test switch (run C4).
int ClassifySites( const SiteBox *sites, int nSites, const NodePt *nodes, int nNodes, SiteNodes *out, int *ignored, int ignoredMax, bool ignoreGoals );
// The radar's naming: the entity's label when it has one ("A"), else A, B, C ... by entity order. out holds at least 8 chars.
void SiteName( int index, const char *label, char *out );
// Camp candidates for one site: camp / sniper nodes within kCampReach path distance; none -> usable nodes 256..1024 u from the centre with a clear line.
// pathDist[i] < 0 = unreachable; lineClear[i] = a clear line from the node to the centre. Returns the count (at most max).
int CampCandidates( const NodePt *nodes, const float *pathDist, const bool *lineClear, int nNodes, const Vec3 &centre, int *out, int max );
}
