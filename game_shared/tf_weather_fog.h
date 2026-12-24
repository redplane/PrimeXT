/*
tf_weather_fog.h - Tactical Force P15ck.6: the weather fog, the packed-fog pack / unpack (the colour bug fix), the fog cull distance and the bot sight cap
Pure rules, compiled into the server, the client DLL and the self-tests. The engine's packed fog is (r << 24) | (g << 16) | (b << 8) | densityByte; the fog shader's visible
share at a distance is exp2( -density * dist ) with density = byte * 0.00005 (the renderer's SKY_FOG_DENSITY_FACTOR).
See TACTICAL_FORCE.md "Dynamic sky and weather (P15ck)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weather_rules.h"

namespace tf_weather_fog
{
unsigned Pack( int r, int g, int b, int densityByte );
// the correct unpack: each channel is (packed >> shift) & 0xFF (the old renderer expression `p & 0xFF000000 >> 24` read the density byte for all three colours)
void Unpack( unsigned packed, int &r, int &g, int &b, int &densityByte );
constexpr float kDensityFactor = 0.00005f;
float Density( int densityByte );					// byte x kDensityFactor
float VisibleShare( int densityByte, float dist );		// exp2( -Density x dist ), 1 for no fog
float DistanceAtVisibleShare( int densityByte, float share );	// the distance where the visible share falls to `share`; +inf for byte 0

constexpr int kLightByte = 16;	// Light: half visible at about 1250 u
constexpr int kDenseByte = 36;	// Dense: the reference plugin's value, half visible at about 555 u
// the time of day colours (sRGB); the map's own light is dimmed by the time of day (tf_weather_light), so night is a dark blue-grey
struct Colour { int r, g, b; };
Colour ColourFor( tf_weather_rules::TimeOfDay t );
int DensityByteFor( tf_weather_rules::Fog f );			// 0 for None
unsigned WeatherFog( tf_weather_rules::Fog f, tf_weather_rules::TimeOfDay t );	// the packed fog of the plan; 0 = none

constexpr float kCullShare = 0.02f;		// a human viewer is not sent a player or NPC that is 98 % hidden
constexpr float kBotSightShare = 0.10f;		// a bot does not see a target that is 90 % hidden
float CullDistance( int densityByte );			// +inf for byte 0
bool CullsAt( int densityByte, float dist );		// the server does not send the entity to a human (never for byte 0)
float BotSightDistance( int densityByte );		// +inf for byte 0
bool BotSightBlocked( int densityByte, float dist );	// a bot cannot see a target at dist (never for byte 0)
}
