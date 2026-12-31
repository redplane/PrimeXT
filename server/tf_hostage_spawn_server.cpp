/*
tf_hostage_spawn_server.cpp - Tactical Force P15ct.3: the Rebel spawn points of a hostage round (see tf_hostage_spawn_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_hostage_spawn_server.h"
#include "tf_hostage_server.h"
#include "tf_spawn_file_server.h"
#include "tf_spawn_file.h"
#include "nav/tf_nav_world.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <chrono>

namespace hs = tf_hostage_spawn;
namespace sf = tf_spawn_file;

// the hidden spawn spot of one Rebel point: no model (never sent to clients), SOLID_NOT; not a mapper entity (not in the FGD)
class CTfHostageSpawnPoint : public CPointEntity
{
	DECLARE_CLASS( CTfHostageSpawnPoint, CPointEntity );
};
LINK_ENTITY_TO_CLASS( tf_hostage_spawn_point, CTfHostageSpawnPoint );

namespace tf_hostage_spawn_server
{
namespace
{
constexpr int kMaxZ = 16, kMaxH = tf_hostage_server::kMaxRecords;
EHANDLE g_ents[hs::kMaxPoints];
int g_nEnts = 0;
bool g_built = false;		// built for this map (a hostage map or the swap=0 note)
bool g_wantedNav = false;	// the build reached the navigation source while no graph was ready
bool g_rebuilt = false;
hs::Source g_last = hs::Source::None;
// P15cv.1 (H121, H122)
bool g_swapped = true;		// Special Force start at the map's Rebel spawns (the default until the decision is made)
float g_routeM = -1.0f;		// the average route from Special Force's own spawns to the nearest hostage, metres (-1: none)
int g_step = 0;			// the band step the Rebel points were chosen at
float g_keepM = hs::kKeepRouteM;	// the test build can change it (tf_dev_hostage_spawn_keep)
constexpr int kMaxSf = 48;
float g_sf[kMaxSf][3];		// the Special Force spawns in use (hull centres)
int g_nSf = 0;
bool g_graph = false;		// the route tables below are valid
float g_zoneD[tf_nav::kMaxNodes], g_sfD[tf_nav::kMaxNodes], g_hostD[tf_nav::kMaxNodes];
tf_hostage_rules::Zone g_zones[16];
int g_nZones = 0;
float g_hosts[tf_hostage_server::kMaxRecords][3];
int g_nHosts = 0;

const char *MapName( void ) { return gpGlobals && gpGlobals->mapname ? STRING( gpGlobals->mapname ) : ""; }

void RemoveAll( void )
{
	for( int i = 0; i < g_nEnts; i++ )
		if( CBaseEntity *e = g_ents[i] )
			UTIL_Remove( e );
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, hs::kPointClass )) != nullptr )
		UTIL_Remove( e );
	for( int i = 0; i < hs::kMaxPoints; i++ )
		g_ents[i] = nullptr;
	g_nEnts = 0;
}

// maps/<map>.<suffix>; false for a bad map name (the same rule as the CSDM file name)
bool FilePath( const char *suffix, char *out, int size )
{
	char probe[128];
	if( !sf::FileName( MapName(), probe, sizeof( probe )))
		return false;
	return snprintf( out, size, "maps/%s.%s", MapName(), suffix ) < size;
}

// reads a spawn file into points (the world checks keep the usable ones); teamOk: Rebel or any for our file, any for the CSDM file
int ReadFile( const char *suffix, bool rebelOnly, hs::Source src, hs::Point *out, int cap )
{
	char path[160];
	if( !FilePath( suffix, path, sizeof( path )))
		return 0;
	int len = 0;
	byte *data = g_engfuncs.pfnLoadFileForMe( path, &len );
	if( !data )
		return 0;
	static sf::Point pts[sf::kMaxPoints];
	sf::ParseStats stats;
	int n = 0;
	if( len > 0 && len <= sf::kMaxFileBytes )
	{
		const int parsed = sf::Parse( (const char *)data, len, pts, sf::kMaxPoints, stats );
		for( int i = 0; i < parsed && n < cap; i++ )
		{
			if( rebelOnly && pts[i].team == tf_teams::Team::SpecialForce )
				continue;
			Vector o;
			const tf_spawn_file_server::WorldCheck wc = tf_spawn_file_server::CheckPoint( Vector( pts[i].origin[0], pts[i].origin[1], pts[i].origin[2] ), o );
			if( wc == tf_spawn_file_server::WorldCheck::Solid || wc == tf_spawn_file_server::WorldCheck::NoFloor )
				continue;
			const sf::SpawnView v = sf::ViewFor( pts[i] );
			hs::Point &p = out[n++];
			p.origin[0] = o.x; p.origin[1] = o.y; p.origin[2] = o.z;
			p.yaw = v.angles[1];
			p.hasView = true;
			p.view[0] = v.angles[0]; p.view[1] = v.angles[1]; p.view[2] = 0.0f;
			p.source = src;
		}
	}
	g_engfuncs.pfnFreeFile( data );
	return n;
}

// yaw (degrees) from a point toward the nearest hostage record
float YawToHostages( const float o[3], const float ( *hostages )[3], int nh )
{
	float best = 1.0e9f, yaw = 0.0f;
	for( int i = 0; i < nh; i++ )
	{
		const float dx = hostages[i][0] - o[0], dy = hostages[i][1] - o[1], d = dx * dx + dy * dy;
		if( d < best )
		{
			best = d;
			yaw = atan2f( dy, dx ) * 180.0f / 3.14159265f;
		}
	}
	return yaw;
}

void Face( hs::Point &p, const float ( *hostages )[3], int nh )
{
	if( p.hasView )
		return;
	p.yaw = YawToHostages( p.origin, hostages, nh );
	p.view[0] = 0.0f; p.view[1] = p.yaw; p.view[2] = 0.0f;
	p.hasView = true;
}

const char *NavSourceName( void )
{
	if( !tf_nav_world::Loaded() || tf_nav_world::Graph().Count() == 0 )
		return "none";
	return tf_nav_world::Source() == tf_nav_source::Source::Waypoints ? "waypoints" : "mesh";
}

bool NavReady( void )
{
	return tf_nav_world::Loaded() && !tf_nav_world::Building() && tf_nav_world::Graph().Count() > 0;
}

// ---- Addendum A: the generator ----
struct GenStats { int navCand, samples, accepted, rejSolid, rejLedge, rejLiquid, rejHurt, rejSpacing, rejUnreach, paths; };
GenStats g_gs;
int g_genCount = 0;		// generations this map (the self-test reads it)

bool LiquidOrSky( const Vector &o )
{
	const int c1 = UTIL_PointContents( o ), c2 = UTIL_PointContents( o - Vector( 0, 0, 34.0f ));
	auto bad = []( int c ) { return c == CONTENTS_WATER || c == CONTENTS_SLIME || c == CONTENTS_LAVA || c == CONTENTS_SKY || c == CONTENTS_SOLID; };
	return bad( c1 ) || bad( c2 );
}

bool InHurt( const Vector &o )
{
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "trigger_hurt" )) != nullptr )
		if( o.x >= e->pev->absmin.x - 16 && o.x <= e->pev->absmax.x + 16 && o.y >= e->pev->absmin.y - 16 && o.y <= e->pev->absmax.y + 16 && o.z >= e->pev->absmin.z - 36 && o.z <= e->pev->absmax.z + 36 )
			return true;
	return false;
}

// a floor within one step (18 u) under each of the four hull corners: no ledge edge
bool LedgeOk( const Vector &o )
{
	static const float dx[4] = { 16, -16, 16, -16 }, dy[4] = { 16, 16, -16, -16 };
	for( int i = 0; i < 4; i++ )
	{
		TraceResult tr;
		UTIL_TraceLine( Vector( o.x + dx[i], o.y + dy[i], o.z - 30.0f ), Vector( o.x + dx[i], o.y + dy[i], o.z - 36.0f - 18.0f - 4.0f ), ignore_monsters, nullptr, &tr );
		if( tr.flFraction >= 1.0f || tr.fStartSolid )
			return false;
	}
	return true;
}

// the cheap checks of one candidate origin (a standing hull centre); fills `fixed` (the lifted origin)
bool CheckCandidate( const float o[3], const tf_hostage_rules::Zone *zones, int nz, const float ( *hostages )[3], int nh, Vector &fixed )
{
	if( !hs::Allowed( o, zones, nz, hostages, nh ))
	{
		g_gs.rejSpacing += 0;
		return false;
	}
	const tf_spawn_file_server::WorldCheck wc = tf_spawn_file_server::CheckPoint( Vector( o[0], o[1], o[2] ), fixed );
	if( wc != tf_spawn_file_server::WorldCheck::Ok && wc != tf_spawn_file_server::WorldCheck::Lifted )
	{
		g_gs.rejSolid++;
		return false;
	}
	if( LiquidOrSky( fixed ))
	{
		g_gs.rejLiquid++;
		return false;
	}
	if( InHurt( fixed ))
	{
		g_gs.rejHurt++;
		return false;
	}
	if( !LedgeOk( fixed ))
	{
		g_gs.rejLedge++;
		return false;
	}
	return true;
}

// ---- P15cv.1: what a candidate point measures against the band ----
int NodeOf( const float o[3] )
{
	return tf_nav_world::NearestReachableNode( Vector( o[0], o[1], o[2] - 36.0f ), tf_nav::kAbilityPlayerLike, nullptr );
}

float OffsetToNode( const float o[3], int node )
{
	const tf_nav::Node &nd = tf_nav_world::Graph().At( node );
	const float dx = o[0] - nd.floor.x, dy = o[1] - nd.floor.y, dz = o[2] - 36.0f - nd.floor.z;
	return sqrtf( dx * dx + dy * dy + dz * dz );
}

hs::Metrics MeasureAt( const float o[3] )
{
	hs::Metrics m;
	const float M = hs::kUnitsPerMeter;
	m.zoneRouteM = m.sfRouteM = 1.0e9f;
	m.sfFlatM = m.hostageM = 1.0e9f;
	m.sfSight = false;
	const float flatZone = hs::ZoneDistance( o, g_zones, g_nZones );
	if( g_graph )
	{
		const int node = NodeOf( o );
		if( node >= 0 )
		{
			const float off = OffsetToNode( o, node );
			if( g_zoneD[node] < 1.0e8f )
				m.zoneRouteM = ( g_zoneD[node] + off ) / M;
			if( g_sfD[node] < 1.0e8f )
				m.sfRouteM = ( g_sfD[node] + off ) / M;
		}
		if( g_nSf == 0 )
			m.sfRouteM = 1.0e9f;
	}
	else
	{
		m.zoneRouteM = flatZone / M;	// no navigation graph: the straight line stands for the route
		m.sfRouteM = 1.0e9f;
	}
	const Vector eye( o[0], o[1], o[2] + 17.0f );
	for( int i = 0; i < g_nSf; i++ )
	{
		const float dx = o[0] - g_sf[i][0], dy = o[1] - g_sf[i][1];
		const float flat = sqrtf( dx * dx + dy * dy ) / M;
		if( flat < m.sfFlatM )
			m.sfFlatM = flat;
		if( !g_graph )
			m.sfRouteM = m.sfFlatM;
		if( !m.sfSight )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, Vector( g_sf[i][0], g_sf[i][1], g_sf[i][2] + 17.0f ), ignore_monsters, nullptr, &tr );
			m.sfSight = tr.flFraction >= 1.0f;
		}
	}
	for( int i = 0; i < g_nHosts; i++ )
	{
		const float dx = o[0] - g_hosts[i][0], dy = o[1] - g_hosts[i][1], dz = o[2] - g_hosts[i][2];
		const float d = sqrtf( dx * dx + dy * dy + dz * dz ) / M;
		if( d < m.hostageM )
			m.hostageM = d;
	}
	return m;
}

// the lowest band step a point fits (kBandSteps: none), Allowed included
int StepOfPoint( const hs::Point &p )
{
	if( !hs::Allowed( p.origin, g_zones, g_nZones, g_hosts, g_nHosts ))
		return hs::kBandSteps;
	return hs::StepOf( MeasureAt( p.origin ));
}

bool AcceptBand( const hs::Cand &c, void *user )
{
	return hs::BandOk( hs::BandFor( *(int *)user ), MeasureAt( c.p.origin ));
}

// the Special Force spawns in use: the map's info_player_start, or (swapped) its info_player_deathmatch
void CollectSf( bool swapped )
{
	g_nSf = 0;
	CBaseEntity *e = nullptr;
	while( g_nSf < kMaxSf && ( e = UTIL_FindEntityByClassname( e, tf_teams::SpawnClass( swapped ? tf_teams::Team::Rebel : tf_teams::Team::SpecialForce ))) != nullptr )
	{
		if( e->GetAbsOrigin() == g_vecZero )
			continue;
		g_sf[g_nSf][0] = e->pev->origin.x; g_sf[g_nSf][1] = e->pev->origin.y; g_sf[g_nSf][2] = e->pev->origin.z;
		g_nSf++;
	}
}

// the route tables of this map (nothing when there is no graph): from the hostages, from the rescue zones and from the Special Force spawns in use
void BuildTables( bool swapped )
{
	g_graph = false;
	CollectSf( swapped );
	if( !NavReady())
		return;
	g_graph = true;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int src[tf_nav::kMaxNodes + 16], ns = 0;
	for( int i = 0; i < g.Count() && ns < tf_nav::kMaxNodes; i++ )
	{
		const tf_nav::Node &nd = g.At( i );
		const float o[3] = { nd.floor.x, nd.floor.y, nd.floor.z + tf_nav::kStandOffset };
		if( g.NodeAllowed( i, tf_nav::kAbilityPlayerLike ) && tf_hostage_rules::InsideAny( g_zones, g_nZones, o ))
			src[ns++] = i;
	}
	for( int z = 0; z < g_nZones; z++ )
	{
		Vector zp;
		if( tf_hostage_server::ZonePoint( z, zp ))
		{
			const int node = tf_nav_world::NearestReachableNode( zp, tf_nav::kAbilityPlayerLike, nullptr );
			if( node >= 0 && ns < tf_nav::kMaxNodes + 16 )
				src[ns++] = node;
		}
	}
	hs::RouteDistances( g, tf_nav::kAbilityPlayerLike, src, ns, g_zoneD, tf_nav::kMaxNodes );
	ns = 0;
	for( int i = 0; i < g_nSf; i++ )
	{
		const int node = NodeOf( g_sf[i] );
		if( node >= 0 )
			src[ns++] = node;
	}
	hs::RouteDistances( g, tf_nav::kAbilityPlayerLike, src, ns, g_sfD, tf_nav::kMaxNodes );
}

// H121: the average route from Special Force's own spawns (info_player_start) to the nearest hostage; false when no spawn has a route
bool AverageRouteToHostages( float &avgM )
{
	if( !NavReady())
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int src[kMaxH], ns = 0;
	for( int i = 0; i < g_nHosts && ns < kMaxH; i++ )
	{
		const int node = NodeOf( g_hosts[i] );
		if( node >= 0 )
			src[ns++] = node;
	}
	if( ns == 0 )
		return false;
	hs::RouteDistances( g, tf_nav::kAbilityPlayerLike, src, ns, g_hostD, tf_nav::kMaxNodes );
	double sum = 0.0;
	int n = 0;
	CBaseEntity *e = nullptr;
	while( n < 64 && ( e = UTIL_FindEntityByClassname( e, tf_teams::SpawnClass( tf_teams::Team::SpecialForce ))) != nullptr )
	{
		if( e->GetAbsOrigin() == g_vecZero )
			continue;
		const float o[3] = { e->pev->origin.x, e->pev->origin.y, e->pev->origin.z };
		const int node = NodeOf( o );
		if( node < 0 || g_hostD[node] >= 1.0e8f )
			continue;
		sum += ( g_hostD[node] + OffsetToNode( o, node )) / hs::kUnitsPerMeter;
		n++;
	}
	if( n == 0 )
		return false;
	avgM = (float)( sum / n );
	return true;
}

// appends the points of `in` that fit step s (stepOf[i] <= s), skipping one within the keep gap of a kept point; returns the new count
int CollectStep( const hs::Point *in, const int *stepOf, int n, int s, hs::Point *out, int have, int cap )
{
	for( int i = 0; i < n && have < cap; i++ )
	{
		if( stepOf[i] > s )
			continue;
		bool close = false;
		for( int k = 0; k < have && !close; k++ )
		{
			const float dx = in[i].origin[0] - out[k].origin[0], dy = in[i].origin[1] - out[k].origin[1];
			close = dx * dx + dy * dy < hs::kKeepGap * hs::kKeepGap;
		}
		if( !close )
			out[have++] = in[i];
	}
	return have;
}

int CountStep( const int *stepOf, int n, int s )
{
	int c = 0;
	for( int i = 0; i < n; i++ )
		c += stepOf[i] <= s ? 1 : 0;
	return c;
}

int g_zoneOfNode( const float p[3], const tf_hostage_rules::Zone *zones, int nz )
{
	int best = 0;
	float bd = 1.0e9f;
	for( int i = 0; i < nz; i++ )
	{
		const float d = hs::ZoneDistance( p, &zones[i], 1 );
		if( d < bd )
		{
			bd = d;
			best = i;
		}
	}
	return best;
}

// candidates: the navigation nodes near a zone and random floor samples in a ring round every zone
int BuildCandidates( hs::Cand *out, int cap, const tf_hostage_rules::Zone *zones, int nz, const float ( *hostages )[3], int nh, unsigned seed )
{
	int n = 0;
	g_gs.navCand = g_gs.samples = 0;
	if( NavReady())
	{
		const tf_nav::Graph &g = tf_nav_world::Graph();
		for( int i = 0; i < g.Count() && n < 1024; i++ )
		{
			const tf_nav::Node &nd = g.At( i );
			if(( nd.flags & ( tf_nav::kNodeLadder | tf_nav::kNodeLift )) || ( nd.derived & ( tf_nav::kDerivedInWater | tf_nav::kDerivedNoFloor )))
				continue;
			const float o[3] = { nd.floor.x, nd.floor.y, nd.floor.z + tf_nav::kStandOffset };
			const float zr = g_graph && g_zoneD[i] < 1.0e8f ? g_zoneD[i] / hs::kUnitsPerMeter : 1.0e9f;
			if( !hs::NearZoneWithin( o, zones, nz, hs::BandFor( hs::kBandSteps - 1 ).zoneMaxM * hs::kUnitsPerMeter ) || zr < hs::BandFor( hs::kBandSteps - 1 ).zoneMinM || zr > hs::BandFor( hs::kBandSteps - 1 ).zoneMaxM )
				continue;
			Vector fixedOrigin;
			if( !CheckCandidate( o, zones, nz, hostages, nh, fixedOrigin ))
				continue;
			hs::Cand &c = out[n++];
			c.p.origin[0] = fixedOrigin.x; c.p.origin[1] = fixedOrigin.y; c.p.origin[2] = fixedOrigin.z;
			c.p.yaw = 0.0f; c.p.hasView = false; c.p.view[0] = c.p.view[1] = c.p.view[2] = 0.0f; c.p.source = hs::Source::ZoneGen;
			c.zone = g_zoneOfNode( c.p.origin, zones, nz );
			c.kind = 0;
			g_gs.navCand++;
		}
	}
	for( int z = 0; z < nz && z < kMaxZ; z++ )
		for( int k = 0; k < hs::kGenSamples && n < cap; k++ )
		{
			float xy[2];
			hs::SampleRing( seed, zones[z], z, k, xy, hs::BandFor( hs::kBandSteps - 1 ).zoneMaxM * hs::kUnitsPerMeter );
			g_gs.samples++;
			TraceResult tr;
			const Vector top( xy[0], xy[1], zones[z].maxs[2] + hs::kZoneHeight ), bottom( xy[0], xy[1], zones[z].mins[2] - hs::kZoneHeight - 256.0f );
			UTIL_TraceHull( top, bottom, ignore_monsters, human_hull, nullptr, &tr );
			if( tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f )
			{
				g_gs.rejSolid++;
				continue;
			}
			if( tr.vecEndPos.z > zones[z].maxs[2] + hs::kZoneHeight || tr.vecEndPos.z < zones[z].mins[2] - hs::kZoneHeight )
			{
				g_gs.rejSolid++;
				continue;
			}
			const float o[3] = { tr.vecEndPos.x, tr.vecEndPos.y, tr.vecEndPos.z };
			Vector fixedOrigin;
			if( !hs::NearZoneWithin( o, zones, nz, hs::BandFor( hs::kBandSteps - 1 ).zoneMaxM * hs::kUnitsPerMeter ) || !CheckCandidate( o, zones, nz, hostages, nh, fixedOrigin ))
				continue;
			hs::Cand &c = out[n++];
			c.p.origin[0] = fixedOrigin.x; c.p.origin[1] = fixedOrigin.y; c.p.origin[2] = fixedOrigin.z;
			c.p.yaw = 0.0f; c.p.hasView = false; c.p.view[0] = c.p.view[1] = c.p.view[2] = 0.0f; c.p.source = hs::Source::ZoneGen;
			c.zone = z;
			c.kind = 1;
		}
	return n;
}

unsigned MapCrc( void )
{
	char path[160];
	snprintf( path, sizeof( path ), "maps/%s.bsp", MapName());
	int len = 0;
	byte *data = g_engfuncs.pfnLoadFileForMe( path, &len );
	if( !data )
		return 0;
	const unsigned crc = hs::Crc32( data, len );
	g_engfuncs.pfnFreeFile( data );
	return crc;
}

char g_fileText[sf::kMaxFileBytes + 1];

// reads the map's own hostage file: exists, header, the text kept in g_fileText
bool ReadOwnFile( int &len, hs::Header &hdr )
{
	len = 0;
	memset( &hdr, 0, sizeof( hdr ));
	char path[160];
	if( !FilePath( "hostage-spawns.cfg", path, sizeof( path )))
		return false;
	int n = 0;
	byte *data = g_engfuncs.pfnLoadFileForMe( path, &n );
	if( !data )
		return false;
	if( n > sf::kMaxFileBytes )
		n = sf::kMaxFileBytes;
	memcpy( g_fileText, data, n );
	g_fileText[n] = 0;
	g_engfuncs.pfnFreeFile( data );
	len = n;
	hs::ParseHeader( g_fileText, len, hdr );
	return true;
}

// the points of the text in g_fileText as candidates (world checked)
int PointsOfText( int len, hs::Source src, bool rebelOnly, hs::Point *out, int cap )
{
	static sf::Point pts[sf::kMaxPoints];
	sf::ParseStats stats;
	const int parsed = sf::Parse( g_fileText, len, pts, sf::kMaxPoints, stats );
	int n = 0;
	for( int i = 0; i < parsed && n < cap; i++ )
	{
		if( rebelOnly && pts[i].team == tf_teams::Team::SpecialForce )
			continue;
		Vector o;
		const tf_spawn_file_server::WorldCheck wc = tf_spawn_file_server::CheckPoint( Vector( pts[i].origin[0], pts[i].origin[1], pts[i].origin[2] ), o );
		if( wc == tf_spawn_file_server::WorldCheck::Solid || wc == tf_spawn_file_server::WorldCheck::NoFloor )
			continue;
		const sf::SpawnView v = sf::ViewFor( pts[i] );
		hs::Point &p = out[n++];
		p.origin[0] = o.x; p.origin[1] = o.y; p.origin[2] = o.z;
		p.yaw = v.angles[1];
		p.hasView = true;
		p.view[0] = v.angles[0]; p.view[1] = v.angles[1]; p.view[2] = 0.0f;
		p.source = src;
	}
	return n;
}

bool g_forceGen = false, g_forceHand = false, g_dryRun = false;
char g_lastSavedPath[160] = "";

bool WriteFile( const hs::Header &h, const hs::Point *pts, int n )
{
	char path[160];
	if( !FilePath( "hostage-spawns.cfg", path, sizeof( path )))
		return false;
	static char buf[hs::kMaxPoints * 80 + 256];
	int at = hs::FormatHeader( h, buf, sizeof( buf ));
	if( !at )
		return false;
	for( int i = 0; i < n; i++ )
		at += snprintf( buf + at, sizeof( buf ) - at, "%.0f %.0f %.0f 0 %.0f 0 1 %.0f %.0f 0\n", pts[i].origin[0], pts[i].origin[1], pts[i].origin[2], pts[i].view[1], pts[i].view[0], pts[i].view[1] );
	const bool ok = SAVE_FILE( path, buf, at ) != 0;
	if( ok )
		snprintf( g_lastSavedPath, sizeof( g_lastSavedPath ), "%s", path );
	return ok;
}

void Build( const char *why )
{
	RemoveAll();
	g_last = hs::Source::None;
	g_wantedNav = false;
	g_step = 0;
	g_routeM = -1.0f;
	g_graph = false;
	g_nSf = 0;
	const char *map = MapName();
	if( tf_hostage_server::RecordCount() == 0 )
	{
		g_swapped = false;
		ALERT( at_console, "TFHOSTAGE spawns swap=0 hostages=0 map=%s\n", map );
		return;
	}
	g_nZones = tf_hostage_server::Zones( g_zones, kMaxZ );
	g_nHosts = tf_hostage_server::RecordOrigins( g_hosts, kMaxH );
	if( tf_nav_world::Building())
	{
		// the decision needs the route graph: until the mesh is ready Special Force are swapped and the Rebels use the map's other spawns (the next EnsureBuilt after it is ready builds again)
		g_swapped = true;
		g_wantedNav = true;
		ALERT( at_console, "TFHOSTAGE spawns swap=1 route=none provisional=1 nav-source=building map=%s%s%s\n", map, why && *why ? " why=" : "", why ? why : "" );
		return;
	}
	const bool navAvail = NavReady();
	const char *navSource = NavSourceName();
	// H121: keep Special Force's own spawns unless their average route to the hostages is over the limit (or there is none)
	float avg = 0.0f;
	const bool haveRoute = AverageRouteToHostages( avg );
	g_routeM = haveRoute ? avg : -1.0f;
	g_swapped = hs::SwapSf( haveRoute, avg, g_keepM );
	BuildTables( g_swapped );
	const tf_hostage_rules::Zone *zones = g_zones;
	const int nz = g_nZones;
	const float ( *hostages )[3] = g_hosts;
	const int nh = g_nHosts;

	static hs::Point res[hs::kBandSteps][hs::kMaxPoints], cand[256], csdm[256], tmp[256];
	static int candStep[256], csdmStep[256];
	int resN[hs::kBandSteps] = {}, resFile[hs::kBandSteps] = {}, resCsdm[hs::kBandSteps] = {}, resGen[hs::kBandSteps] = {};
	bool resSave[hs::kBandSteps] = {};
	const char *resWhy[hs::kBandSteps] = { "", "", "" };

	// our own file: valid when it is ours (generated) and still fits this map, or a hand file
	hs::Header hdr;
	int len = 0;
	bool exists = ReadOwnFile( len, hdr );
	bool hand = !( hdr.present && hdr.generated );
	if( exists && g_forceHand )	// tf_dev_hostage_spawn_regen force: the hand file is ignored and overwritten
	{
		exists = false;
		hand = false;
	}
	const unsigned mapCrc = MapCrc(), zonesCrc = hs::ZonesCrc( zones, nz );
	int nFileRaw = exists ? PointsOfText( len, hs::Source::ZoneFile, true, cand, 256 ) : 0;
	for( int i = 0; i < nFileRaw; i++ )
		candStep[i] = StepOfPoint( cand[i] );
	// the CSDM points
	const int csdmRaw = ReadFile( "spawns.cfg", false, hs::Source::ZoneCsdm, csdm, 256 );
	for( int i = 0; i < csdmRaw; i++ )
		csdmStep[i] = StepOfPoint( csdm[i] );

	// a valid generated file is used as it is, at the step it was written for
	const char *stale = "";
	bool valid = false;
	int step = 0;
	if( exists && !hand )
	{
		const int s0 = hdr.step < 0 ? 0 : ( hdr.step >= hs::kBandSteps ? hs::kBandSteps - 1 : hdr.step );
		valid = hs::GeneratedFileValid( hdr, mapCrc, zonesCrc, navAvail, CountStep( candStep, nFileRaw, s0 ), &stale, g_swapped ? 1 : 0 );
		if( valid && g_forceGen )
		{
			valid = false;
			stale = "forced";
		}
		if( valid )
		{
			step = s0;
			resN[s0] = CollectStep( cand, candStep, nFileRaw, s0, res[s0], 0, hs::kMaxPoints );
			resFile[s0] = resN[s0];
		}
	}
	bool saved = false, completeHand = false;
	const char *saveWhy = "none-needed";
	unsigned seed = 0;
	double ms = 0.0;
	int genRuns = 0;
	static hs::Cand cands[1024 + kMaxZ * hs::kGenSamples];
	int nc = -1;
	const char *genWhy = "";
	if( !valid )
	{
		for( step = 0; step < hs::kBandSteps; step++ )
		{
			const hs::Plan plan = hs::PlanBuild( exists, hand, false, stale, CountStep( candStep, nFileRaw, step ), CountStep( csdmStep, csdmRaw, step ));
			int have = 0;
			if( plan.useFile )
			{
				have = CollectStep( cand, candStep, nFileRaw, step, res[step], have, hs::kMaxPoints );
				resFile[step] = have;
			}
			if( plan.useCsdm )
			{
				const int before = have;
				have = CollectStep( csdm, csdmStep, csdmRaw, step, res[step], have, hs::kMaxPoints );
				resCsdm[step] = have - before;
			}
			const bool hc = plan.useFile && hand && have < hs::kMinPoints;	// a hand file plus its CSDM points still short: completed in memory
			if(( plan.generate || hc ) && have < hs::kGenTarget )
			{
				const auto t0 = std::chrono::steady_clock::now();
				if( nc < 0 )
				{
					memset( &g_gs, 0, sizeof( g_gs ));
					seed = ( hc || !strcmp( plan.why, "hand-file" )) ? mapCrc : (unsigned)RANDOM_LONG( 1, 0x7FFFFFFF );
					nc = BuildCandidates( cands, 1024 + kMaxZ * hs::kGenSamples, zones, nz, hostages, nh, seed );
				}
				static hs::Point gen[hs::kGenTarget];
				const int ng = hs::SelectGenerated( cands, nc, res[step], have, nz, hs::kGenTarget, seed, gen, hs::kGenTarget, AcceptBand, &step );
				for( int i = 0; i < ng && have < hs::kMaxPoints; i++ )
					res[step][have++] = gen[i];
				resGen[step] = ng;
				genRuns++;
				ms += std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - t0 ).count();
				resSave[step] = plan.save;
				genWhy = hc ? "hand-file" : ( plan.why[0] ? plan.why : "missing" );
				completeHand = completeHand || hc;
			}
			resN[step] = have;
			resWhy[step] = plan.why;
			if( have >= hs::kMinPoints )
				break;
		}
		if( step >= hs::kBandSteps )
			step = hs::ChooseStep( resN );
	}
	if( genRuns )
		g_genCount++;
	g_step = step;
	hs::Point *pts = res[step];
	int have = resN[step];
	const int nFile = resFile[step], nCsdm = resCsdm[step], nGen = resGen[step];
	if( genRuns )
	{
		if( resSave[step] && !g_dryRun )
		{
			hs::Header out = {};
			out.present = true; out.version = hs::kFileVersion; out.generated = true; out.crcOk = true; out.mapCrc = mapCrc; out.zonesCrc = zonesCrc; out.seed = seed; out.points = have;
			out.step = step; out.swap = g_swapped ? 1 : 0;
			snprintf( out.nav, sizeof( out.nav ), "%s", navSource );
			if( have >= hs::kMinPoints )
			{
				saved = WriteFile( out, pts, have );
				saveWhy = saved ? "" : "write-failed";
			}
			else
				saveWhy = "too-few-valid";
		}
		else if( g_dryRun )
			saveWhy = "dry-run";
		else
			saveWhy = resWhy[step][0] ? resWhy[step] : "none-needed";
		ALERT( at_console, "TFHOSTAGE spawngen map=%s have=%d target=%d nav-cand=%d samples=%d accepted=%d rej-solid=%d rej-ledge=%d rej-liquid=%d rej-hurt=%d rej-spacing=%d rej-unreachable=%d ms=%.1f seed=%u step=%d saved=%s why=%s%s%s\n",
			map, have - nGen, hs::kGenTarget, g_gs.navCand, g_gs.samples, nGen, g_gs.rejSolid, g_gs.rejLedge, g_gs.rejLiquid, g_gs.rejHurt, g_gs.rejSpacing, g_gs.rejUnreach, ms, seed, step,
			saved ? g_lastSavedPath : "no", genWhy[0] ? genWhy : "missing", saved || !saveWhy[0] ? "" : " no-save=", saved || !saveWhy[0] ? "" : saveWhy );
	}
	// the last resort: the map's spawns of the class Special Force do not use (not required in the band)
	bool inside = false;
	int nMap = 0;
	if( hs::WantMore( have ))
	{
		int n = 0;
		CBaseEntity *e = nullptr;
		const char *cls = tf_teams::SpawnClass( g_swapped ? tf_teams::Team::SpecialForce : tf_teams::Team::Rebel );
		const hs::Source src = g_swapped ? hs::Source::CtSpawn : hs::Source::MapSpawn;
		while( n < 256 && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
		{
			if( e->GetAbsOrigin() == g_vecZero )
				continue;
			hs::Point &p = tmp[n++];
			p.origin[0] = e->pev->origin.x; p.origin[1] = e->pev->origin.y; p.origin[2] = e->pev->origin.z;
			p.yaw = e->pev->angles.y; p.hasView = false; p.view[0] = p.view[1] = p.view[2] = 0.0f;
			p.source = src;
		}
		const int before = have;
		have = hs::Collect( tmp, n, false, zones, nz, hostages, nh, pts, have, hs::kMaxPoints );
		if( have == before && have == 0 && n > 0 )	// every such spawn is inside a zone (the fallback zone of a map with no zone entity): use them anyway, a Rebel in a zone changes nothing
		{
			for( int i = 0; i < n && have < hs::kMaxPoints; i++ )
				pts[have++] = tmp[i];
			inside = true;
		}
		nMap = have - before;
	}

	for( int i = 0; i < have; i++ )
		Face( pts[i], hostages, nh );
	for( int i = 0; i < have; i++ )
	{
		char cls[] = "tf_hostage_spawn_point";
		CBaseEntity *e = CBaseEntity::Create( cls, Vector( pts[i].origin[0], pts[i].origin[1], pts[i].origin[2] ), Vector( 0, pts[i].yaw, 0 ));
		if( !e )
			break;
		e->pev->v_angle = Vector( pts[i].view[0], pts[i].view[1], 0.0f );
		e->pev->iuser1 = (int)pts[i].source;
		g_ents[g_nEnts++] = e;
	}
	g_last = hs::LastSource( pts, have );
	const char *kind = valid ? "generated" : ( exists && hand ? "hand" : ( saved ? "generated" : "none" ));
	ALERT( at_console, "TFHOSTAGE spawns swap=%d route=%.1f keep=%.0f sf=%s sf-spawns=%d rebel=%s band=%s points=%d map=%s file=%d csdm=%d gen=%d map-spawn=%d file-kind=%s nav-source=%s%s%s%s\n", g_swapped ? 1 : 0,
		g_routeM, g_keepM, tf_hostage_spawn::SpawnClassFor( tf_game_mode::Mode::HostageRescue, true, true, g_swapped, tf_teams::Team::SpecialForce ), g_nSf, hs::SourceName( g_last ), hs::BandName( step ), g_nEnts, map, nFile, nCsdm, nGen, nMap, kind,
		navSource, inside ? " inside-zone=1" : "", why && *why ? " why=" : "", why ? why : "" );
	( void )completeHand;
}

bool LostPoints( void )
{
	for( int i = 0; i < g_nEnts; i++ )
		if( !g_ents[i].Get() || ( g_ents[i]->pev->flags & FL_KILLME ))
			return true;
	return false;
}
}

void Clear( void )
{
	RemoveAll();
	g_built = g_wantedNav = g_rebuilt = false;
	g_swapped = true;
	g_step = 0;
	g_routeM = -1.0f;
	g_graph = false;
	g_nSf = 0;
	g_keepM = hs::kKeepRouteM;
	g_last = hs::Source::None;
	g_genCount = 0;
}

void EnsureBuilt( void )
{
	if( !g_built )
	{
		g_built = true;
		Build( "" );
		return;
	}
	if(( g_wantedNav && !g_rebuilt && !tf_nav_world::Building()) || ( g_nEnts > 0 && LostPoints()))
	{
		const bool navWait = g_wantedNav;
		g_rebuilt = g_rebuilt || navWait;
		Build( navWait ? "nav-ready" : "points-lost" );
	}
}

const char *SpawnClass( void )
{
	return hs::SpawnClassFor( tf_game_mode::Mode::HostageRescue, true, g_nEnts > 0, g_swapped, tf_teams::Team::Rebel );
}

bool SfSwapped( void ) { return g_swapped; }
float SfRouteM( void ) { return g_routeM; }
int BandStep( void ) { return g_step; }
int SfSpawnCount( void ) { return g_nSf; }

bool Measure( const Vector &o, hs::Metrics &out )
{
	if( g_nZones == 0 )
		return false;
	const float p[3] = { o.x, o.y, o.z };
	out = MeasureAt( p );
	return true;
}

int Count( void ) { return g_nEnts; }
int GenerationCount( void ) { return g_genCount; }

bool IsPoint( const CBaseEntity *spot )
{
	return spot && spot->pev && FStrEq( STRING( spot->pev->classname ), hs::kPointClass );
}

void ApplySpawnView( CBasePlayer *pl, CBaseEntity *spot )
{
	const Vector view = spot->pev->v_angle;
	pl->pev->v_angle = view;
	pl->SetAbsAngles( view );
	pl->pev->fixangle = TRUE;
}

const char *SpotSourceName( const CBaseEntity *spot )
{
	if( !spot || !spot->pev )
		return "other";
	if( IsPoint( spot ))
		return hs::SourceName( (hs::Source)spot->pev->iuser1 );
	if( FStrEq( STRING( spot->pev->classname ), tf_teams::SpawnClass( tf_teams::Team::Rebel )))
		return "rebel-spawn";
	if( FStrEq( STRING( spot->pev->classname ), tf_teams::SpawnClass( tf_teams::Team::SpecialForce )))
		return "ct-spawn";
	return "other";
}

float ZoneDistanceM( const Vector &p )
{
	tf_hostage_rules::Zone zones[kMaxZ];
	const int nz = tf_hostage_server::Zones( zones, kMaxZ );
	const float o[3] = { p.x, p.y, p.z };
	const float d = hs::ZoneDistance( o, zones, nz );
	return d > 1.0e8f ? -1.0f : d / hs::kUnitsPerMeter;
}

hs::Source LastBuiltSource( void ) { return g_last; }
}

#ifdef TF_DEV_TESTS
// ---------------------------------------------------------------------------------------------------------------------------------------
// test build only: tf_dev_hostage_spawn_add / _list / _clear / _save / _draw (the author's tool for maps/<map>.hostage-spawns.cfg)
// ---------------------------------------------------------------------------------------------------------------------------------------
namespace tf_hostage_spawn_server
{
namespace
{
struct Edit { float origin[3], yaw, pitch; };
Edit g_edit[hs::kMaxPoints];
int g_nEdit = 0;
bool g_editLoaded = false;

CBasePlayer *Host( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	return p && p->IsPlayer() && p->IsAlive() ? p : nullptr;
}

void LoadEditFromFile( void )
{
	if( g_editLoaded )
		return;
	g_editLoaded = true;
	hs::Point tmp[hs::kMaxPoints];
	const int n = ReadFile( "hostage-spawns.cfg", true, hs::Source::ZoneFile, tmp, hs::kMaxPoints );
	for( int i = 0; i < n && g_nEdit < hs::kMaxPoints; i++ )
	{
		Edit &e = g_edit[g_nEdit++];
		e.origin[0] = tmp[i].origin[0]; e.origin[1] = tmp[i].origin[1]; e.origin[2] = tmp[i].origin[2];
		e.yaw = tmp[i].view[1]; e.pitch = tmp[i].view[0];
	}
}

void Cmd_Add_f( void )
{
	CBasePlayer *h = Host();
	if( !h )
	{
		ALERT( at_console, "TFHOSTAGESPAWN add: no living host\n" );
		return;
	}
	LoadEditFromFile();
	if( g_nEdit >= hs::kMaxPoints )
	{
		ALERT( at_console, "TFHOSTAGESPAWN add: list full (%d)\n", g_nEdit );
		return;
	}
	Edit &e = g_edit[g_nEdit++];
	e.origin[0] = h->pev->origin.x; e.origin[1] = h->pev->origin.y; e.origin[2] = h->pev->origin.z;	// feet + 36, as the CSDM files store
	e.yaw = h->pev->v_angle.y;
	e.pitch = h->pev->v_angle.x;
	tf_hostage_rules::Zone zones[kMaxZ];
	const int nz = tf_hostage_server::Zones( zones, kMaxZ );
	float hostages[kMaxH][3];
	const int nh = tf_hostage_server::RecordOrigins( hostages, kMaxH );
	const bool isNear = hs::NearZone( e.origin, zones, nz ) && hs::Allowed( e.origin, zones, nz, hostages, nh );
	ALERT( at_console, "TFHOSTAGESPAWN add n=%d at=(%.0f %.0f %.0f) yaw=%.0f dist-zone=%.1f near=%d\n", g_nEdit, e.origin[0], e.origin[1], e.origin[2], e.yaw, ZoneDistanceM( h->pev->origin ), isNear ? 1 : 0 );
}

void Cmd_List_f( void )
{
	LoadEditFromFile();
	for( int i = 0; i < g_nEdit; i++ )
		ALERT( at_console, "TFHOSTAGESPAWN point %d at=(%.0f %.0f %.0f) yaw=%.0f pitch=%.0f dist-zone=%.1f\n", i + 1, g_edit[i].origin[0], g_edit[i].origin[1], g_edit[i].origin[2], g_edit[i].yaw, g_edit[i].pitch,
			ZoneDistanceM( Vector( g_edit[i].origin[0], g_edit[i].origin[1], g_edit[i].origin[2] )));
	ALERT( at_console, "TFHOSTAGESPAWN list edit=%d built=%d source=%s\n", g_nEdit, g_nEnts, hs::SourceName( g_last ));
}

void Cmd_Clear_f( void )
{
	g_nEdit = 0;
	g_editLoaded = true;
	ALERT( at_console, "TFHOSTAGESPAWN clear\n" );
}

void Cmd_Draw_f( void );
// tf_dev_hostage_spawn_keep <metres>: the route limit of the swap decision (default 60), decided again at once (evidence of the kept and the swapped case on one map)
void Cmd_Keep_f( void )
{
	g_keepM = CMD_ARGC() > 1 ? (float)atof( CMD_ARGV( 1 )) : hs::kKeepRouteM;
	g_built = true;
	Build( "keep-changed" );
}

void Cmd_Save_f( void )
{
	LoadEditFromFile();
	if( g_nEdit == 0 )
	{
		ALERT( at_console, "TFHOSTAGESPAWN save: nothing to save (points=%d)\n", g_nEdit );
		return;
	}
	hs::Point out[hs::kMaxPoints];
	for( int i = 0; i < g_nEdit; i++ )
	{
		out[i] = hs::Point();
		out[i].origin[0] = g_edit[i].origin[0]; out[i].origin[1] = g_edit[i].origin[1]; out[i].origin[2] = g_edit[i].origin[2];
		out[i].yaw = g_edit[i].yaw; out[i].hasView = true; out[i].view[0] = g_edit[i].pitch; out[i].view[1] = g_edit[i].yaw; out[i].source = hs::Source::ZoneFile;
	}
	hs::Header h = {};
	h.present = true; h.version = hs::kFileVersion; h.generated = false;
	const bool saved = WriteFile( h, out, g_nEdit );
	ALERT( at_console, "TFHOSTAGESPAWN save %s points=%d file=%s kind=hand\n", saved ? "ok" : "FAILED", g_nEdit, g_lastSavedPath );
	if( saved )
	{
		g_built = true;
		Build( "file-saved" );
	}
}

// tf_dev_hostage_spawn_regen [force]: generate again now, ignoring a generated file; a hand file is refused unless "force" is given
void Cmd_Regen_f( void )
{
	const bool force = CMD_ARGC() > 1 && !strcmp( CMD_ARGV( 1 ), "force" );
	int len = 0;
	hs::Header hdr;
	const bool exists = ReadOwnFile( len, hdr );
	if( exists && !( hdr.present && hdr.generated ) && !force )
	{
		ALERT( at_console, "TFHOSTAGESPAWN regen refused: the map has a hand-recorded file (give force to replace it)\n" );
		return;
	}
	g_forceGen = true;
	g_forceHand = force;
	g_built = true;
	Build( "regen" );
	g_forceGen = g_forceHand = false;
}

// tf_dev_hostage_spawn_gen_dryrun: generate and draw, no file is written
void Cmd_DryRun_f( void )
{
	g_forceGen = g_forceHand = g_dryRun = true;
	g_built = true;
	Build( "dry-run" );
	g_forceGen = g_forceHand = g_dryRun = false;
	Cmd_Draw_f();
}


// tf_test_hostage spawngen (Addendum A4): the file life cycle, each step a fresh "map load" (Clear + EnsureBuilt reads the file from disk as a load does)
bool RunGenTestImpl( const char *what )
{
	if( strcmp( what, "spawngen" ))
		return false;
	char gd[128] = "", full[300];
	GET_GAME_DIR( gd );
	snprintf( full, sizeof( full ), "%s/maps/%s.hostage-spawns.cfg", gd, MapName());
	auto sum = []( const hs::Point *p, int n ) { double s = 0; for( int i = 0; i < n; i++ ) s += p[i].origin[0] * 3.0 + p[i].origin[1] * 7.0 + p[i].origin[2]; return s; };
	static hs::Point pts[256];
	int len = 0, n1 = 0, n2 = 0;
	hs::Header hdr;
	bool ok1, ok2, ok3, ok4;
	remove( full );
	Clear();
	EnsureBuilt();
	const int gen1 = g_genCount;
	const bool exists1 = ReadOwnFile( len, hdr );
	n1 = exists1 ? PointsOfText( len, hs::Source::ZoneFile, true, pts, 256 ) : 0;
	const double h1 = sum( pts, n1 );
	const bool csdmEnough = !exists1 && gen1 == 0;
	ok1 = csdmEnough || ( gen1 == 1 && exists1 && hdr.generated && n1 >= hs::kMinPoints );
	Clear();
	EnsureBuilt();
	ok2 = csdmEnough || ( g_genCount == 0 && g_last == hs::Source::ZoneFile && ReadOwnFile( len, hdr ) && hdr.generated && Count() == n1 && sum( pts, n1 ) == h1 );
	ok3 = ok4 = csdmEnough;
	unsigned crcBefore = 0;
	if( !csdmEnough )
	{
		ReadOwnFile( len, hdr );
		char *at = strstr( g_fileText, "map-crc=" );
		if( at )
		{
			memcpy( at + 8, "00000000", 8 );
			char rel[160];
			snprintf( rel, sizeof( rel ), "maps/%s.hostage-spawns.cfg", MapName());
			SAVE_FILE( rel, g_fileText, len );
		}
		Clear();
		EnsureBuilt();
		ok3 = at && g_genCount == 1;
		// a hand file of 3 points: never rewritten, completed in memory
		hs::Point three[3];
		for( int i = 0; i < 3 && i < n1; i++ )
			three[i] = pts[i];
		hs::Header h = {};
		h.present = true; h.version = hs::kFileVersion; h.generated = false;
		WriteFile( h, three, 3 );
		ReadOwnFile( len, hdr );
		crcBefore = hs::Crc32( g_fileText, len );
		Clear();
		EnsureBuilt();
		ReadOwnFile( len, hdr );
		ok4 = hs::Crc32( g_fileText, len ) == crcBefore && !( hdr.present && hdr.generated ) && Count() >= hs::kMinPoints && g_genCount <= 1;
	}
	remove( full );
	Clear();
	EnsureBuilt();	// the map's own state again
	ALERT( at_console, "TFHOSTAGETEST %s spawngen: %s missing=%d reload-no-regen=%d stale-map=%d hand-kept=%d%s points=%d map=%s\n", gpGlobals->maxClients > 1 ? "multiplayer" : "single-player",
		ok1 && ok2 && ok3 && ok4 ? "ok" : "FAIL", ok1, ok2, ok3, ok4, csdmEnough ? " (the CSDM points are enough here: no generation)" : "", Count(), MapName());
	return true;
}

// vertical beams over the built points (green) and the editing list (yellow), once, 20 s
void Cmd_Draw_f( void )
{
	CBasePlayer *h = Host();
	if( !h )
		return;
	LoadEditFromFile();
	auto beam = [&]( const float *o, int r, int g, int b )
	{
		MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, nullptr, h->edict());
			WRITE_BYTE( TE_BEAMPOINTS );
			WRITE_COORD( o[0] ); WRITE_COORD( o[1] ); WRITE_COORD( o[2] - 36.0f );
			WRITE_COORD( o[0] ); WRITE_COORD( o[1] ); WRITE_COORD( o[2] + 120.0f );
			WRITE_SHORT( g_sModelIndexLaser );
			WRITE_BYTE( 0 ); WRITE_BYTE( 10 ); WRITE_BYTE( 200 ); WRITE_BYTE( 16 ); WRITE_BYTE( 0 );
			WRITE_BYTE( r ); WRITE_BYTE( g ); WRITE_BYTE( b );
			WRITE_BYTE( 255 ); WRITE_BYTE( 10 );
		MESSAGE_END();
	};
	for( int i = 0; i < g_nEnts; i++ )
		if( CBaseEntity *e = g_ents[i] )
		{
			const float o[3] = { e->pev->origin.x, e->pev->origin.y, e->pev->origin.z };
			beam( o, 60, 255, 90 );
		}
	for( int i = 0; i < g_nEdit; i++ )
		beam( g_edit[i].origin, 255, 220, 40 );
	ALERT( at_console, "TFHOSTAGESPAWN draw built=%d edit=%d\n", g_nEnts, g_nEdit );
}
}

bool RunGenTest( const char *what ) { return RunGenTestImpl( what ); }

void RegisterCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_add", Cmd_Add_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_list", Cmd_List_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_clear", Cmd_Clear_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_save", Cmd_Save_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_draw", Cmd_Draw_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_keep", Cmd_Keep_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_regen", Cmd_Regen_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_gen_dryrun", Cmd_DryRun_f );
}
}
#endif
