/*
tf_weather_fog.cpp - Tactical Force P15ck.6: the weather fog rules (see tf_weather_fog.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_fog.h"
#include <math.h>

namespace tf_weather_fog
{
unsigned Pack( int r, int g, int b, int densityByte )
{
	return ( (unsigned)( r & 0xFF ) << 24 ) | ( (unsigned)( g & 0xFF ) << 16 ) | ( (unsigned)( b & 0xFF ) << 8 ) | (unsigned)( densityByte & 0xFF );
}

void Unpack( unsigned packed, int &r, int &g, int &b, int &densityByte )
{
	r = (int)( ( packed >> 24 ) & 0xFFu );
	g = (int)( ( packed >> 16 ) & 0xFFu );
	b = (int)( ( packed >> 8 ) & 0xFFu );
	densityByte = (int)( packed & 0xFFu );
}

float Density( int densityByte ) { return densityByte > 0 ? (float)densityByte * kDensityFactor : 0.0f; }

float VisibleShare( int densityByte, float dist )
{
	const float d = Density( densityByte );
	if( d <= 0.0f || dist <= 0.0f )
		return 1.0f;
	return exp2f( -d * dist );
}

float DistanceAtVisibleShare( int densityByte, float share )
{
	const float d = Density( densityByte );
	if( d <= 0.0f )
		return INFINITY;
	return log2f( 1.0f / share ) / d;
}

Colour ColourFor( tf_weather_rules::TimeOfDay t )
{
	using tf_weather_rules::TimeOfDay;
	switch( t )
	{
	case TimeOfDay::Dawn: return { 140, 126, 126 };
	case TimeOfDay::Dusk: return { 132, 112, 98 };
	case TimeOfDay::Night: return { 40, 46, 60 };
	default: return { 128, 128, 132 };
	}
}

int DensityByteFor( tf_weather_rules::Fog f )
{
	switch( f )
	{
	case tf_weather_rules::Fog::Light: return kLightByte;
	case tf_weather_rules::Fog::Dense: return kDenseByte;
	default: return 0;
	}
}

unsigned WeatherFog( tf_weather_rules::Fog f, tf_weather_rules::TimeOfDay t )
{
	const int byte = DensityByteFor( f );
	if( byte == 0 )
		return 0;
	const Colour c = ColourFor( t );
	return Pack( c.r, c.g, c.b, byte );
}

float CullDistance( int densityByte ) { return DistanceAtVisibleShare( densityByte, kCullShare ); }
bool CullsAt( int densityByte, float dist ) { return densityByte > 0 && dist > CullDistance( densityByte ); }
float BotSightDistance( int densityByte ) { return DistanceAtVisibleShare( densityByte, kBotSightShare ); }
bool BotSightBlocked( int densityByte, float dist ) { return densityByte > 0 && dist > BotSightDistance( densityByte ); }
}
