/*
tf_bot_map.h - Tactical Force P15o phase C: the bomb sites of the map for the bots (design 6.4)
Built once per map from the bomb targets and the waypoint graph (the pure classifier is game_shared/bot/tf_bot_sites). A map knowledge: the radar shows
the site badges to every player.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_sites.h"

namespace tf_bot_map
{
void RegisterCvars( void );		// test build: tf_bot_sites_nogoals
void LevelInit( void );			// after tf_nav_world::LevelInit: one TFBOT sites line
int SiteCount( void );			// 0 = classic behaviour (no bomb target, or no waypoint graph)
const char *SiteName( int i );
const tf_bot::SiteNodes &Nodes( int i );
Vector Centre( int i );
Vector Floor( int node );
int NodeNear( int site, const Vector &from );		// the node of the site nearest to a point (-1 none)
bool InZoneBox( int site, const Vector &p );
// camp node candidates around a point: camp / sniper nodes within 1024 u, else nodes 256..1024 u with a clear line; indices into the graph
int CampAround( const Vector &centre, int *out, int max );
void NodeFlags( int node, bool &camp, bool &sniper, bool &teamT, bool &teamCt );

// P15ba.6 (D3): the escape route of a VIP round, computed once per map on first use (one TFBOT vip-zone line)
int VipZoneNodes( int *out, int max );			// the goal nodes inside a func_vip_safetyzone box grown by 32 u (else the node nearest the zone in the largest connected part); 0 = none
int NearestVipZoneNode( const Vector &from );
int NearestVipZoneNodeExcept( const Vector &from, unsigned zoneVeto );		// P15cg.1: the nearest zone node whose index is not vetoed (every one vetoed: the nearest)
int VipZoneIndexOfNode( int node );		// P15cg.1: the index of a zone node in VipZoneNodes (-1 when it is none)		// the zone node nearest to a point (-1 none)
bool InVipZone( const Vector &p );			// inside a func_vip_safetyzone box
Vector VipZoneCentre( const Vector &from );		// the centre of the zone box nearest to a point (g_vecZero when there is none)
// P15bb.4: the escape zones one by one (the split decision); the test build can add one virtual zone that only the decision knows
int VipZoneCount( void );
Vector VipZoneCentreOf( int z );			// g_vecZero out of range
int VipZoneNodeOf( int z );			// the node a guard of zone z walks to: the escape goal node nearest the zone's centre (a virtual zone: the node nearest its centre), -1 none
int VipZoneOf( const Vector &p );			// the zone box that holds the point, else the nearest centre within 1024 u, else -1
#ifdef TF_DEV_TESTS
void SetVirtualZone( bool on, const Vector &centre, float radius );
#endif
}
