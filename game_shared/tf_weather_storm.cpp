/*
tf_weather_storm.cpp - Tactical Force P15ck.7: the lightning strikes of a thunderstorm (see tf_weather_storm.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_storm.h"

namespace tf_weather_storm
{
namespace
{
unsigned Next( unsigned &s )
{
	if( !s )
		s = 0x2545F491u;
	s ^= s << 13;
	s ^= s >> 17;
	s ^= s << 5;
	return s;
}

float Unit( unsigned &s ) { return (float)( Next( s ) >> 8 ) / 16777216.0f; }	// [0, 1)
float Between( unsigned &s, float lo, float hi ) { return lo + ( hi - lo ) * Unit( s ); }

unsigned Seeded( unsigned short seed )
{
	unsigned s = (unsigned)seed * 2654435761u + 0x9E3779B9u;
	if( !s )
		s = 1;
	Next( s );
	Next( s );
	return s;
}
}

Strike StrikeFrom( unsigned short seed )
{
	unsigned s = Seeded( seed );
	Strike k = {};
	k.pulses = 1 + (int)( Unit( s ) * 3.0f );
	if( k.pulses > kMaxPulses )
		k.pulses = kMaxPulses;
	float at = 0.0f;
	for( int i = 0; i < kMaxPulses; i++ )
	{
		const float len = Between( s, kMinPulse, kMaxPulse );
		const float pause = Between( s, kMinPause, kMaxPause );	// always drawn: the rest of the strike does not depend on the pulse count
		k.start[i] = at;
		k.length[i] = len;
		at += len + pause;
	}
	k.worldBoost = Between( s, kMinWorldBoost, kMaxWorldBoost );
	k.skyBoost = Between( s, kMinSkyBoost, kMaxSkyBoost );
	k.thunder = (int)( Unit( s ) * (float)kThunderSounds );
	if( k.thunder >= kThunderSounds )
		k.thunder = kThunderSounds - 1;
	k.thunderDelay = Between( s, kMinThunderDelay, kMaxThunderDelay );
	return k;
}

float FlashAt( const Strike &s, float t )
{
	float best = 0.0f;
	for( int i = 0; i < s.pulses && i < kMaxPulses; i++ )
	{
		const float u = t - s.start[i];
		if( u < 0.0f || u >= s.length[i] )
			continue;
		float v;
		if( u < kRiseTime )
			v = u / kRiseTime;
		else
			v = 1.0f - ( u - kRiseTime ) / ( s.length[i] - kRiseTime );
		if( v > best )
			best = v;
	}
	return best < 0.0f ? 0.0f : ( best > 1.0f ? 1.0f : best );
}

float NextGap( unsigned &rngState )
{
	return Between( rngState, kMinGap, kMaxGap );
}

const char *ThunderSample( int index )
{
	switch( index )
	{
	case 0: return "weather/thunder1.wav";
	case 1: return "weather/thunder2.wav";
	case 2: return "weather/thunder_clap.wav";
	default: return "";
	}
}

void EncodeStrike( unsigned short seed, unsigned char out[kWireBytes] )
{
	out[0] = (unsigned char)( seed & 0xFF );
	out[1] = (unsigned char)( seed >> 8 );
}

bool DecodeStrike( const unsigned char *in, int len, unsigned short &seed )
{
	if( !in || len != kWireBytes )
		return false;
	seed = (unsigned short)( in[0] | ( in[1] << 8 ));
	return true;
}
}
