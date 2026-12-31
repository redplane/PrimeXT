/*
tf_hostage_spawn.cpp - Tactical Force P15ct.3: the reversed spawns of a hostage round (see tf_hostage_spawn.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_spawn.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <functional>
#include <queue>
#include <vector>

namespace tf_hostage_spawn
{
const char *SourceName( Source s )
{
	switch( s )
	{
	case Source::None: return "none";
	case Source::ZoneFile: return "zone-file";
	case Source::ZoneCsdm: return "zone-csdm";
	case Source::ZoneGen: return "zone-gen";
	case Source::CtSpawn: return "ct-spawn";
	case Source::MapSpawn: return "map-spawn";
	}
	return "?";
}

static float FlatToBox( const tf_hostage_rules::Zone &z, const float p[3] )
{
	const float dx = p[0] < z.mins[0] ? z.mins[0] - p[0] : ( p[0] > z.maxs[0] ? p[0] - z.maxs[0] : 0.0f );
	const float dy = p[1] < z.mins[1] ? z.mins[1] - p[1] : ( p[1] > z.maxs[1] ? p[1] - z.maxs[1] : 0.0f );
	return sqrtf( dx * dx + dy * dy );
}

static bool HeightOk( const tf_hostage_rules::Zone &z, const float p[3] )
{
	return p[2] >= z.mins[2] - kZoneHeight && p[2] <= z.maxs[2] + kZoneHeight;
}

bool NearZoneWithin( const float p[3], const tf_hostage_rules::Zone *zones, int nz, float radius )
{
	for( int i = 0; i < nz; i++ )
		if( HeightOk( zones[i], p ) && FlatToBox( zones[i], p ) <= radius )
			return true;
	return false;
}

bool NearZone( const float p[3], const tf_hostage_rules::Zone *zones, int nz )
{
	return NearZoneWithin( p, zones, nz, kZoneRadius );
}

float ZoneDistance( const float p[3], const tf_hostage_rules::Zone *zones, int nz )
{
	float best = 1.0e9f;
	for( int i = 0; i < nz; i++ )
	{
		const float d = FlatToBox( zones[i], p );
		if( d < best )
			best = d;
	}
	return best;
}

bool Allowed( const float p[3], const tf_hostage_rules::Zone *zones, int nz, const float ( *hostages )[3], int nh )
{
	// never inside a zone, with a margin of half a player hull: a Rebel who steps a few units from his spawn must not be in a zone either
	if( tf_hostage_rules::InsideAny( zones, nz, p ))
		return false;
	for( int k = 0; k < 4; k++ )
	{
		const float q[3] = { p[0] + ( k & 1 ? kZoneMargin : -kZoneMargin ), p[1] + ( k & 2 ? kZoneMargin : -kZoneMargin ), p[2] };
		if( tf_hostage_rules::InsideAny( zones, nz, q ))
			return false;
	}
	for( int i = 0; i < nh; i++ )
	{
		const float dx = p[0] - hostages[i][0], dy = p[1] - hostages[i][1], dz = p[2] - hostages[i][2];
		if( dx * dx + dy * dy + dz * dz < kNearHostage * kNearHostage )
			return false;
	}
	return true;
}

static bool Flat( const float a[3], const float b[3], float gap )
{
	const float dx = a[0] - b[0], dy = a[1] - b[1];
	return dx * dx + dy * dy < gap * gap;
}

int Collect( const Point *in, int n, bool requireNear, const tf_hostage_rules::Zone *zones, int nz, const float ( *hostages )[3], int nh, Point *out, int have, int cap )
{
	for( int i = 0; i < n && have < cap; i++ )
	{
		if( requireNear && !NearZone( in[i].origin, zones, nz ))
			continue;
		if( !Allowed( in[i].origin, zones, nz, hostages, nh ))
			continue;
		bool close = false;
		for( int k = 0; k < have && !close; k++ )
			close = Flat( in[i].origin, out[k].origin, kKeepGap );
		if( close )
			continue;
		out[have++] = in[i];
	}
	return have;
}

int ThinOut( Point *pts, int n, float minGap )
{
	int kept = 0;
	for( int i = 0; i < n; i++ )
	{
		bool close = false;
		for( int k = 0; k < kept && !close; k++ )
			close = Flat( pts[i].origin, pts[k].origin, minGap );
		if( !close )
			pts[kept++] = pts[i];
	}
	return kept;
}

Source LastSource( const Point *pts, int n )
{
	return n > 0 ? pts[n - 1].source : Source::None;
}

bool WantMore( int have )
{
	return have < kMinPoints;
}

// ---- Addendum A ----
unsigned Crc32( const void *data, int len, unsigned crc )
{
	static unsigned table[256];
	static bool init = false;
	if( !init )
	{
		for( unsigned i = 0; i < 256; i++ )
		{
			unsigned c = i;
			for( int k = 0; k < 8; k++ )
				c = c & 1 ? 0xEDB88320u ^ ( c >> 1 ) : c >> 1;
			table[i] = c;
		}
		init = true;
	}
	crc = ~crc;
	const unsigned char *p = (const unsigned char *)data;
	for( int i = 0; i < len; i++ )
		crc = table[( crc ^ p[i] ) & 0xFF] ^ ( crc >> 8 );
	return ~crc;
}

unsigned ZonesCrc( const tf_hostage_rules::Zone *zones, int nz )
{
	unsigned crc = 0;
	for( int i = 0; i < nz; i++ )
	{
		int v[6];
		for( int k = 0; k < 3; k++ )
		{
			v[k] = (int)floorf( zones[i].mins[k] + 0.5f );
			v[3 + k] = (int)floorf( zones[i].maxs[k] + 0.5f );
		}
		crc = Crc32( v, sizeof( v ), crc );
	}
	return crc;
}

static bool Word( const char *&p, const char *end, const char *key, const char *&val, int &vlen )
{
	// finds " key=" in [p, end) and returns its value
	const int kl = (int)strlen( key );
	for( const char *s = p; s + kl + 1 <= end; s++ )
		if( ( s == p || s[-1] == ' ' ) && !strncmp( s, key, kl ) && s[kl] == '=' )
		{
			val = s + kl + 1;
			const char *e = val;
			while( e < end && *e != ' ' && *e != '\r' && *e != '\n' )
				e++;
			vlen = (int)( e - val );
			return true;
		}
	return false;
}

static bool Hex8( const char *s, int len, unsigned &out )
{
	if( len != 8 )
		return false;
	unsigned v = 0;
	for( int i = 0; i < 8; i++ )
	{
		const char c = s[i];
		const int d = c >= '0' && c <= '9' ? c - '0' : ( c >= 'a' && c <= 'f' ? c - 'a' + 10 : ( c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1 ));
		if( d < 0 )
			return false;
		v = ( v << 4 ) | (unsigned)d;
	}
	out = v;
	return true;
}

bool ParseHeader( const char *text, int len, Header &out )
{
	memset( &out, 0, sizeof( out ));
	strcpy( out.nav, "none" );
	if( !text || len <= 0 )
		return false;
	const char *end = text;
	while( end < text + len && *end != '\n' )
		end++;
	static const char tag[] = "// tf-hostage-spawns v";
	if( end - text < (int)sizeof( tag ) || strncmp( text, tag, sizeof( tag ) - 1 ))
		return false;
	out.present = true;
	out.version = atoi( text + sizeof( tag ) - 1 );
	const char *p = text + sizeof( tag ) - 1, *val;
	int vl;
	out.generated = Word( p, end, "kind", val, vl ) && vl == 9 && !strncmp( val, "generated", 9 );
	out.crcOk = true;
	if( Word( p, end, "map-crc", val, vl ))
		out.crcOk = Hex8( val, vl, out.mapCrc ) && out.crcOk;
	else
		out.crcOk = false;
	if( Word( p, end, "zones-crc", val, vl ))
		out.crcOk = Hex8( val, vl, out.zonesCrc ) && out.crcOk;
	else
		out.crcOk = false;
	if( Word( p, end, "nav", val, vl ) && vl > 0 && vl < (int)sizeof( out.nav ))
	{
		memcpy( out.nav, val, vl );
		out.nav[vl] = 0;
	}
	if( Word( p, end, "seed", val, vl ))
		out.seed = (unsigned)strtoul( val, nullptr, 10 );
	if( Word( p, end, "points", val, vl ))
		out.points = atoi( val );
	if( Word( p, end, "step", val, vl ))
		out.step = atoi( val );
	if( Word( p, end, "swap", val, vl ))
		out.swap = atoi( val );
	return true;
}

int FormatHeader( const Header &h, char *out, int size )
{
	char line[200];
	if( h.generated )
		snprintf( line, sizeof( line ), "// tf-hostage-spawns v%d kind=generated map-crc=%08x zones-crc=%08x nav=%s seed=%u points=%d step=%d swap=%d\n", h.version, h.mapCrc, h.zonesCrc, h.nav, h.seed, h.points, h.step, h.swap );
	else
		snprintf( line, sizeof( line ), "// tf-hostage-spawns v%d kind=hand\n", h.version );
	const int n = (int)strlen( line );
	if( n + 1 > size )
		return 0;
	memcpy( out, line, n + 1 );
	return n;
}

bool GeneratedFileValid( const Header &h, unsigned mapCrc, unsigned zonesCrc, bool navAvailable, int validPoints, const char **why, int swapNow )
{
	const char *w = "";
	if( !h.present || !h.generated )
		w = "hand";
	else if( h.version != kFileVersion || !h.crcOk )
		w = "stale-version";
	else if( h.mapCrc != mapCrc )
		w = "stale-map";
	else if( h.zonesCrc != zonesCrc )
		w = "stale-zones";
	else if( !strcmp( h.nav, "none" ) && navAvailable )
		w = "nav-now";
	else if( swapNow >= 0 && h.swap != swapNow )
		w = "stale-swap";
	else if( validPoints < kMinPoints )
		w = "too-few-valid";
	if( why )
		*why = w;
	return !*w;
}

static unsigned Mix( unsigned a, unsigned b )
{
	unsigned x = a * 0x9E3779B1u ^ ( b + 0x7F4A7C15u + ( a << 6 ) + ( a >> 2 ));
	x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15;
	return x;
}

static float Unit( unsigned &state )
{
	state = Mix( state, 0x1234567u );
	return (float)( state & 0xFFFFFF ) / 16777216.0f;
}

void SampleRing( unsigned seed, const tf_hostage_rules::Zone &z, int zoneIndex, int k, float out[2], float outer )
{
	unsigned st = Mix( Mix( seed, (unsigned)zoneIndex + 1u ), (unsigned)k + 1u );
	const float x0 = z.mins[0] - outer, x1 = z.maxs[0] + outer, y0 = z.mins[1] - outer, y1 = z.maxs[1] + outer;
	for( int attempt = 0; attempt < 24; attempt++ )
	{
		const float x = x0 + Unit( st ) * ( x1 - x0 ), y = y0 + Unit( st ) * ( y1 - y0 );
		const float dx = x < z.mins[0] ? z.mins[0] - x : ( x > z.maxs[0] ? x - z.maxs[0] : 0.0f );
		const float dy = y < z.mins[1] ? z.mins[1] - y : ( y > z.maxs[1] ? y - z.maxs[1] : 0.0f );
		const float d = sqrtf( dx * dx + dy * dy );
		if( d >= kGenRingInner && d <= outer )
		{
			out[0] = x;
			out[1] = y;
			return;
		}
	}
	// the fallback: 10 m beside the box on a side chosen by the seed (still inside the ring)
	const float side = Unit( st ) < 0.5f ? 1.0f : -1.0f;
	out[0] = ( z.mins[0] + z.maxs[0] ) * 0.5f + side * ( ( z.maxs[0] - z.mins[0] ) * 0.5f + 10.0f * kUnitsPerMeter );
	out[1] = ( z.mins[1] + z.maxs[1] ) * 0.5f;
}

int SelectGenerated( const Cand *c, int n, const Point *kept, int nKept, int nZones, int target, unsigned seed, Point *out, int cap, AcceptFn accept, void *user )
{
	if( n <= 0 || nZones <= 0 || cap <= 0 )
		return 0;
	// a seeded shuffle of the indices
	static int order[4096 + kMaxZonesGen * kGenSamples];
	const int m = n < (int)( sizeof( order ) / sizeof( order[0] )) ? n : (int)( sizeof( order ) / sizeof( order[0] ));
	for( int i = 0; i < m; i++ )
		order[i] = i;
	unsigned st = Mix( seed, 0xABCDu );
	for( int i = m - 1; i > 0; i-- )
	{
		st = Mix( st, (unsigned)i );
		const int j = (int)( st % (unsigned)( i + 1 ));
		const int t = order[i]; order[i] = order[j]; order[j] = t;
	}
	// per zone, nodes (kind 0) before samples (kind 1), each in shuffled order: a cursor per zone and kind
	int cur[kMaxZonesGen][2] = {};
	int got = 0;
	bool progress = true;
	while( nKept + got < target && got < cap && progress )
	{
		progress = false;
		for( int z = 0; z < nZones && z < kMaxZonesGen && nKept + got < target && got < cap; z++ )
		{
			for( int kind = 0; kind < 2; kind++ )
			{
				bool took = false;
				while( cur[z][kind] < m )
				{
					const Cand &cd = c[order[cur[z][kind]++]];
					if( cd.zone != z || cd.kind != kind )
						continue;
					bool close = false;
					for( int k = 0; k < nKept && !close; k++ )
						close = Flat( cd.p.origin, kept[k].origin, kKeepGap );
					for( int k = 0; k < got && !close; k++ )
						close = Flat( cd.p.origin, out[k].origin, kGenGap );
					if( close || ( accept && !accept( cd, user )))
						continue;
					out[got++] = cd.p;
					took = true;
					break;
				}
				if( took )
				{
					progress = true;
					break;
				}
			}
		}
	}
	return got;
}

Plan PlanBuild( bool fileExists, bool fileHand, bool generatedValid, const char *staleWhy, int filePoints, int csdmPoints )
{
	Plan p = { false, false, false, false, "" };
	if( fileExists && fileHand )
	{
		p.useFile = true;
		if( filePoints >= kMinPoints )
			return p;
		p.useCsdm = true;
		if( filePoints + csdmPoints < kMinPoints )
		{
			p.generate = true;
			p.why = "hand-file";	// completed in memory, the file is never written
		}
		return p;
	}
	if( fileExists && generatedValid )
	{
		p.useFile = true;
		return p;
	}
	p.useCsdm = true;
	if( csdmPoints < kMinPoints )
	{
		p.generate = true;
		p.save = true;
		p.why = fileExists && staleWhy && *staleWhy ? staleWhy : "missing";
	}
	return p;
}

const char *SpawnClassFor( tf_game_mode::Mode mode, bool hostagesOnMap, bool rebelPointsBuilt, bool sfSwapped, tf_teams::Team t )
{
	if( mode == tf_game_mode::Mode::HostageRescue && hostagesOnMap )
	{
		// the map's own spawns: Special Force info_player_start (CT), Rebels info_player_deathmatch (T, beside the hostages); swapped: Special Force take the T spawns
		if( t == tf_teams::Team::SpecialForce )
			return tf_teams::SpawnClass( sfSwapped ? tf_teams::Team::Rebel : tf_teams::Team::SpecialForce );
		if( t == tf_teams::Team::Rebel )
			return rebelPointsBuilt ? kPointClass : tf_teams::SpawnClass( sfSwapped ? tf_teams::Team::SpecialForce : tf_teams::Team::Rebel );
	}
	return tf_teams::SpawnClass( t );
}

// ---- P15cv.1 ----
Band BandFor( int step )
{
	static const Band bands[kBandSteps] = { { 15.0f, 40.0f, 30.0f, 20.0f }, { 15.0f, 40.0f, 20.0f, 20.0f }, { 10.0f, 60.0f, 20.0f, 20.0f } };
	return bands[step < 0 ? 0 : ( step >= kBandSteps ? kBandSteps - 1 : step )];
}

const char *BandName( int step )
{
	return step <= 0 ? "default" : ( step == 1 ? "sf-gap-20" : "wide-band" );
}

bool SwapSf( bool haveRoute, float averageRouteM, float keepM )
{
	return !haveRoute || averageRouteM > keepM;
}

bool BandOk( const Band &b, const Metrics &m )
{
	return m.zoneRouteM >= b.zoneMinM && m.zoneRouteM <= b.zoneMaxM && m.sfRouteM >= b.sfGapM && m.sfFlatM >= b.sfGapM && !m.sfSight && m.hostageM >= b.hostageGapM;
}

int StepOf( const Metrics &m )
{
	for( int s = 0; s < kBandSteps; s++ )
		if( BandOk( BandFor( s ), m ))
			return s;
	return kBandSteps;
}

int ChooseStep( const int count[kBandSteps] )
{
	for( int s = 0; s < kBandSteps; s++ )
		if( count[s] >= kMinPoints )
			return s;
	for( int s = kBandSteps - 1; s >= 0; s-- )
		if( count[s] > 0 )
			return s;
	return kBandSteps - 1;
}

int RouteDistances( const tf_nav::Graph &g, tf_nav::AbilityMask mask, const int *sources, int nSources, float *dist, int cap )
{
	const int n = g.Count() < cap ? g.Count() : cap;
	for( int i = 0; i < cap; i++ )
		dist[i] = 1.0e9f;
	typedef std::pair<float, int> Item;
	std::priority_queue<Item, std::vector<Item>, std::greater<Item> > q;
	for( int i = 0; i < nSources; i++ )
		if( sources[i] >= 0 && sources[i] < n && dist[sources[i]] > 0.0f )
		{
			dist[sources[i]] = 0.0f;
			q.push( Item( 0.0f, sources[i] ));
		}
	int reached = 0;
	while( !q.empty())
	{
		const Item it = q.top();
		q.pop();
		if( it.first > dist[it.second] )
			continue;
		reached++;
		const tf_nav::Node &nd = g.At( it.second );
		for( int k = 0; k < nd.linkCount; k++ )
		{
			if( !g.LinkAllowed( it.second, k, mask ))
				continue;
			const int to = nd.links[k].to;
			if( to < 0 || to >= n )
				continue;
			const float d = it.first + nd.links[k].distance;
			if( d < dist[to] )
			{
				dist[to] = d;
				q.push( Item( d, to ));
			}
		}
	}
	return reached;
}
}
