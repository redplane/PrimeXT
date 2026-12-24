/*
tf_weather_light.cpp - Tactical Force P15ck.4: the darkness and colour of the time of day (see tf_weather_light.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_light.h"
#include <math.h>

namespace tf_weather_light
{
using tf_weather_rules::TimeOfDay;

float StyleFactor( TimeOfDay t )
{
	switch( t )
	{
	case TimeOfDay::Dawn: return 0.85f;
	case TimeOfDay::Dusk: return 0.62f;
	case TimeOfDay::Night: return 0.32f;
	default: return 1.0f;
	}
}

float ShaderFactor( float perceived )
{
	return perceived >= 1.0f ? 1.0f : powf( perceived, kStyleGamma );
}

float StyleShaderFactor( TimeOfDay t )
{
	return ShaderFactor( StyleFactor( t ));
}

float PlayerFloorShader( void )
{
	return ShaderFactor( kPlayerFloor );
}

float ModelStyleScale( float shaderFactor, bool isPlayer, float floorShader )
{
	if( !isPlayer || shaderFactor >= 1.0f )
		return shaderFactor;
	const float floor = floorShader >= 0.0f ? floorShader : PlayerFloorShader();
	return shaderFactor > floor ? shaderFactor : floor;
}

float MinimapStyleScale( void )
{
	return 1.0f;
}

Tint TintFor( TimeOfDay t )
{
	switch( t )
	{
	case TimeOfDay::Dawn: return Tint{ 1.10f, 0.96f, 0.98f, 1.00f };
	case TimeOfDay::Dusk: return Tint{ 1.12f, 0.94f, 0.80f, 0.95f };
	case TimeOfDay::Night: return Tint{ 0.72f, 0.88f, 1.22f, 0.55f };
	default: return Tint{ 1.0f, 1.0f, 1.0f, 1.0f };
	}
}

bool TintApplies( bool weatherActive, bool postfxEnabled )
{
	( void )postfxEnabled;
	return weatherActive;
}
}
