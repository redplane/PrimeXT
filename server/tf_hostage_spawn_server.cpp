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

struct Reach { bool haveGraph; int goalNode[kMaxZ]; int paths; };

bool AcceptReach( const hs::Cand &c, void *user )
{
	Reach &r = *(Reach *)user;
	if( !r.haveGraph || c.zone < 0 || c.zone >= kMaxZ || r.goalNode[c.zone] < 0 )
		return true;
	const Vector feet( c.p.origin[0], c.p.origin[1], c.p.origin[2] - 36.0f );
	const int node = tf_nav_world::NearestReachableNode( feet, tf_nav::kAbilityPlayerLike, nullptr );	// a hull trace links it to a node within 512 u
	if( node < 0 )
	{
		g_gs.rejUnreach++;
		return false;
	}
	if( r.paths >= 24 )
		return true;	// the search budget is spent: accepted on the link alone
	r.paths++;
	g_gs.paths++;
	static tf_nav::Path path;
	const tf_nav::SearchResult sr = tf_nav_world::FindPath( node, r.goalNode[c.zone], tf_nav::kAbilityPlayerLike, nullptr, gpGlobals->time, path );
	if( sr == tf_nav::SearchResult::Found || sr == tf_nav::SearchResult::Busy )
		return true;
	g_gs.rejUnreach++;
	return false;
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
			if( !hs::NearZone( o, zones, nz ))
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
			hs::SampleRing( seed, zones[z], z, k, xy );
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
			if( !hs::NearZone( o, zones, nz ) || !CheckCandidate( o, zones, nz, hostages, nh, fixedOrigin ))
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
	const char *map = MapName();
	if( tf_hostage_server::RecordCount() == 0 )
	{
		ALERT( at_console, "TFHOSTAGE spawns swap=0 map=%s\n", map );
		return;
	}
	tf_hostage_rules::Zone zones[kMaxZ];
	const int nz = tf_hostage_server::Zones( zones, kMaxZ );
	float hostages[kMaxH][3];
	const int nh = tf_hostage_server::RecordOrigins( hostages, kMaxH );

	static hs::Point pts[hs::kMaxPoints], cand[256], tmp[256];
	int have = 0, nFile = 0, nCsdm = 0, nGen = 0, nCt = 0;
	const char *navSource = NavSourceName();
	const bool navAvail = NavReady();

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
	int nFileValid = 0;
	int nFileRaw = exists ? PointsOfText( len, hs::Source::ZoneFile, true, cand, 256 ) : 0;
	nFileValid = exists ? hs::Collect( cand, nFileRaw, true, zones, nz, hostages, nh, tmp, 0, 256 ) : 0;
	const char *stale = "";
	bool valid = exists && !hand && hs::GeneratedFileValid( hdr, mapCrc, zonesCrc, navAvail, nFileValid, &stale );
	if( exists && !hand && valid && g_forceGen )
	{
		valid = false;
		stale = "forced";
	}
	// the CSDM points near a zone
	int csdmRaw = ReadFile( "spawns.cfg", false, hs::Source::ZoneCsdm, tmp, 256 );
	static hs::Point csdm[256];
	memcpy( csdm, tmp, sizeof( hs::Point ) * csdmRaw );
	const int csdmNear = hs::Collect( csdm, csdmRaw, true, zones, nz, hostages, nh, tmp, 0, 256 );
	const hs::Plan plan = hs::PlanBuild( exists, hand, valid, stale, nFileValid, csdmNear );
	const char *genWhy = plan.why;

	if( plan.useFile )
	{
		have = hs::Collect( cand, nFileRaw, true, zones, nz, hostages, nh, pts, have, hs::kMaxPoints );
		nFile = have;
	}
	if( plan.useCsdm )
	{
		const int before = have;
		have = hs::Collect( csdm, csdmRaw, true, zones, nz, hostages, nh, pts, have, hs::kMaxPoints );
		nCsdm = have - before;
	}
	bool saved = false;
	const char *saveWhy = plan.save ? "" : ( plan.why[0] ? plan.why : "none-needed" );
	unsigned seed = 0;
	double ms = 0.0;
	bool deferred = false;
	const bool completeHand = plan.useFile && hand && have < hs::kMinPoints;	// a hand file plus its CSDM points still short (the 64 u rule removed some): completed in memory
	if(( plan.generate || completeHand ) && have < hs::kGenTarget )
	{
		if( tf_nav_world::Building())
		{
			deferred = true;	// the generator waits for the navigation mesh (the next EnsureBuilt after it is ready builds again)
			g_wantedNav = true;
		}
		else
		{
			const auto t0 = std::chrono::steady_clock::now();
			memset( &g_gs, 0, sizeof( g_gs ));
			seed = ( completeHand || !strcmp( plan.why, "hand-file" )) ? mapCrc : (unsigned)RANDOM_LONG( 1, 0x7FFFFFFF );
			static hs::Cand cands[1024 + kMaxZ * hs::kGenSamples];
			const int nc = BuildCandidates( cands, 1024 + kMaxZ * hs::kGenSamples, zones, nz, hostages, nh, seed );
			Reach reach = {};
			reach.haveGraph = navAvail;
			for( int z = 0; z < nz && z < kMaxZ; z++ )
			{
				reach.goalNode[z] = -1;
				Vector zp;
				if( navAvail && tf_hostage_server::ZonePoint( z, zp ))
					reach.goalNode[z] = tf_nav_world::NearestReachableNode( zp, tf_nav::kAbilityPlayerLike, nullptr );
			}
			static hs::Point gen[hs::kGenTarget];
			const int ng = hs::SelectGenerated( cands, nc, pts, have, nz, hs::kGenTarget, seed, gen, hs::kGenTarget, AcceptReach, &reach );
			for( int i = 0; i < ng && have < hs::kMaxPoints; i++ )
				pts[have++] = gen[i];
			nGen = ng;
			g_gs.accepted = ng;
			ms = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - t0 ).count();
			g_genCount++;
			if( plan.save && !g_dryRun )
			{
				hs::Header out = {};
				out.present = true; out.version = 1; out.generated = true; out.crcOk = true; out.mapCrc = mapCrc; out.zonesCrc = zonesCrc; out.seed = seed; out.points = have;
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
			ALERT( at_console, "TFHOSTAGE spawngen map=%s have=%d target=%d nav-cand=%d samples=%d accepted=%d rej-solid=%d rej-ledge=%d rej-liquid=%d rej-hurt=%d rej-spacing=%d rej-unreachable=%d ms=%.1f seed=%u saved=%s why=%s%s%s\n",
				map, have - nGen, hs::kGenTarget, g_gs.navCand, g_gs.samples, g_gs.accepted, g_gs.rejSolid, g_gs.rejLedge, g_gs.rejLiquid, g_gs.rejHurt, g_gs.rejSpacing, g_gs.rejUnreach, ms, seed,
				saved ? g_lastSavedPath : "no", completeHand ? "hand-file" : ( genWhy[0] ? genWhy : "missing" ), saved || !saveWhy[0] ? "" : " no-save=", saved || !saveWhy[0] ? "" : saveWhy );
		}
	}
	// the last resort: the map's info_player_start points (not required near the zone)
	bool inside = false;
	if( hs::WantMore( have ) && !deferred )
	{
		int n = 0;
		CBaseEntity *e = nullptr;
		while( n < 256 && ( e = UTIL_FindEntityByClassname( e, tf_teams::SpawnClass( tf_teams::Team::SpecialForce ))) != nullptr )
		{
			if( e->GetAbsOrigin() == g_vecZero )
				continue;
			hs::Point &p = cand[n++];
			p.origin[0] = e->pev->origin.x; p.origin[1] = e->pev->origin.y; p.origin[2] = e->pev->origin.z;
			p.yaw = e->pev->angles.y; p.hasView = false; p.view[0] = p.view[1] = p.view[2] = 0.0f;
			p.source = hs::Source::CtSpawn;
		}
		const int before = have;
		have = hs::Collect( cand, n, false, zones, nz, hostages, nh, pts, have, hs::kMaxPoints );
		if( have == before && have == 0 && n > 0 )	// every CT spawn is inside a zone (the fallback zone of a map with no zone entity): use them anyway, a Rebel in a zone changes nothing
		{
			for( int i = 0; i < n && have < hs::kMaxPoints; i++ )
				pts[have++] = cand[i];
			inside = true;
		}
		nCt = have - before;
	}
	else if( deferred && have == 0 )	// until the mesh is ready the CT spawns serve
	{
		CBaseEntity *e = nullptr;
		while( have < hs::kMaxPoints && ( e = UTIL_FindEntityByClassname( e, tf_teams::SpawnClass( tf_teams::Team::SpecialForce ))) != nullptr )
		{
			hs::Point &p = pts[have++];
			p.origin[0] = e->pev->origin.x; p.origin[1] = e->pev->origin.y; p.origin[2] = e->pev->origin.z;
			p.yaw = 0; p.hasView = false; p.view[0] = p.view[1] = p.view[2] = 0.0f; p.source = hs::Source::CtSpawn;
			nCt++;
		}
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
	const char *kind = plan.useFile ? ( hand ? "hand" : "generated" ) : ( saved ? "generated" : "none" );
	ALERT( at_console, "TFHOSTAGE spawns swap=1 sf=%s rebel=%s points=%d map=%s file=%d csdm=%d gen=%d ct=%d file-kind=%s nav-source=%s%s%s%s\n", tf_teams::SpawnClass( tf_teams::Team::Rebel ),
		hs::SourceName( g_last ), g_nEnts, map, nFile, nCsdm, nGen, nCt, kind, navSource, inside ? " inside-zone=1" : "", why && *why ? " why=" : "", why ? why : "" );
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
	return g_nEnts > 0 ? hs::kPointClass : tf_teams::SpawnClass( tf_teams::Team::SpecialForce );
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
	h.present = true; h.version = 1; h.generated = false;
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
		h.present = true; h.version = 1; h.generated = false;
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
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_regen", Cmd_Regen_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_spawn_gen_dryrun", Cmd_DryRun_f );
}
}
#endif
