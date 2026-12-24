/*
tf_weather_skies.cpp - Tactical Force P15ck.3: the sky slots of the dynamic weather (see tf_weather_skies.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_skies.h"
#include <string.h>
#include <math.h>

namespace tf_weather_skies
{
namespace
{
using tf_weather_rules::Plan;
using tf_weather_rules::Precip;
using tf_weather_rules::Fog;
using tf_weather_rules::TimeOfDay;

// One row per slot, catalogue order. scripts\assets\tests\test_tf_skies.py parses this table (name, pool, darkenByTime, urbanOnly, faceSize) against scripts\assets\tf-skies.tsv.
const Slot kSlots[] =
{
	{ "tf_dawn1",     Pool::Dawn,      false, false, 256 },
	{ "tf_dawn2",     Pool::Dawn,      false, false, 256 },
	{ "tf_dusk1",     Pool::Dusk,      false, false, 256 },
	{ "tf_dusk2",     Pool::Dusk,      false, false, 256 },
	{ "tf_dusk3",     Pool::Dusk,      false, false, 256 },
	{ "tf_dusk4",     Pool::Dusk,      false, false, 1024 },
	{ "tf_night1",    Pool::Night,     false, false, 256 },
	{ "tf_night2",    Pool::Night,     false, false, 256 },
	{ "tf_night3",    Pool::Night,     false, true,  256 },
	{ "tf_storm1",    Pool::Storm,     true,  false, 256 },
	{ "tf_overcast1", Pool::Overcast,  true,  false, 1024 },
	{ "tf_snow1",     Pool::SnowNight, false, false, 256 },
	{ "tf_snow2",     Pool::SnowDay,   false, false, 256 },
	{ "tf_snow3",     Pool::SnowDusk,  false, false, 1024 },
};
constexpr int kSlotCount = (int)( sizeof( kSlots ) / sizeof( kSlots[0] ));
const char *const kSides[kSideCount] = { "rt", "lf", "up", "dn", "ft", "bk" };

// the pool kinds a plan draws from (D3.2); returns the count
int KindsFor( const Plan &p, Pool out[2] )
{
	if( p.storm )
	{
		out[0] = Pool::Storm;
		return 1;
	}
	if( p.precip == Precip::Snow )
	{
		switch( p.time )
		{
		case TimeOfDay::Night: out[0] = Pool::SnowNight; return 1;
		case TimeOfDay::Dusk: out[0] = Pool::SnowDusk; out[1] = Pool::SnowNight; return 2;
		default: out[0] = Pool::SnowDay; return 1;	// Dawn (and Original, which the fairness limit never lets through)
		}
	}
	if( p.precip == Precip::Rain || p.fog != Fog::None )
	{
		if( p.time == TimeOfDay::Dusk || p.time == TimeOfDay::Night )
		{
			out[0] = Pool::Storm;
			out[1] = Pool::Overcast;
			return 2;
		}
		out[0] = Pool::Overcast;
		return 1;
	}
	switch( p.time )	// clear
	{
	case TimeOfDay::Dawn: out[0] = Pool::Dawn; return 1;
	case TimeOfDay::Dusk: out[0] = Pool::Dusk; return 1;
	case TimeOfDay::Night: out[0] = Pool::Night; return 1;
	default: return 0;	// Original: the map's own sky
	}
}
}

int SlotCount( void ) { return kSlotCount; }
const Slot &SlotAt( int i ) { return kSlots[( i < 0 || i >= kSlotCount ) ? 0 : i]; }

int FindSlot( const char *name )
{
	if( !name )
		return -1;
	for( int i = 0; i < kSlotCount; i++ )
	{
		const char *a = kSlots[i].name, *b = name;
		while( *a && *b && ( *a | 0x20 ) == ( *b | 0x20 ))
			a++, b++;
		if( !*a && !*b )
			return i;
	}
	return -1;
}

const char *SideName( int i ) { return kSides[( i < 0 || i >= kSideCount ) ? 0 : i]; }

std::vector<int> PoolFor( const Plan &p, bool urban )
{
	std::vector<int> out;
	if( !tf_weather_rules::Active( p ))
		return out;
	Pool kinds[2];
	const int n = KindsFor( p, kinds );
	for( int i = 0; i < kSlotCount; i++ )
	{
		if( kSlots[i].urbanOnly && !urban )
			continue;
		for( int k = 0; k < n; k++ )
			if( kSlots[i].pool == kinds[k] )
			{
				out.push_back( i );
				break;
			}
	}
	return out;
}

int Pick( const std::vector<int> &candidates, const bool *installed, unsigned short seed, std::vector<int> *missing, bool *fallback )
{
	std::vector<int> ok;
	if( missing )
		missing->clear();
	for( size_t i = 0; i < candidates.size(); i++ )
	{
		const int c = candidates[i];
		if( c < 0 || c >= kSlotCount )
			continue;
		if( installed && installed[c] )
			ok.push_back( c );
		else if( missing )
			missing->push_back( c );
	}
	if( fallback )
		*fallback = !candidates.empty() && ok.empty();
	if( ok.empty() )
		return -1;
	return ok[seed % ok.size()];
}

float SkyBrightness( TimeOfDay t, bool darkened )
{
	if( !darkened )
		return 1.0f;
	switch( t )
	{
	case TimeOfDay::Dawn: return 0.85f;
	case TimeOfDay::Dusk: return 0.60f;
	case TimeOfDay::Night: return 0.32f;
	default: return 1.0f;
	}
}

float SkyShaderFactor( TimeOfDay t, bool darkened )
{
	const float b = SkyBrightness( t, darkened );
	return b >= 1.0f ? 1.0f : powf( b, kSkyShaderGamma );
}
}
