/*
tf_weather_client.cpp - Tactical Force P15ck.2: the client's copy of the server's weather plan (see tf_weather_client.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_weather_client.h"
#include "tf_weather_light.h"
#include "tf_weather_storm_client.h"

namespace tf_weather_client
{
namespace
{
tf_weather_rules::Plan g_plan;
unsigned char g_flags = 0;
float g_flash = 1.0f;
#ifdef TF_DEV_TESTS
float g_devFactor = -1.0f, g_devFloor = -1.0f;
tf_weather_light::Tint g_devTint = { -1.0f, 1.0f, 1.0f, 1.0f };
#endif
}

const tf_weather_rules::Plan &Current( void ) { return g_plan; }
unsigned char Flags( void ) { return g_flags; }
bool Active( void ) { return ( g_flags & tf_weather_rules::kFlagActive ) != 0 && tf_weather_rules::Active( g_plan ); }

void Reset( void )
{
	g_plan = tf_weather_rules::Plan();
	g_flags = 0;
	g_flash = 1.0f;
	tf_weather_storm_client::Reset();	// P15ck.7: no strike survives a map change
}

float LightFactor( void )
{
	if( !Active( ))
		return 1.0f;
#ifdef TF_DEV_TESTS
	if( g_devFactor >= 0.0f )
		return tf_weather_light::ShaderFactor( g_devFactor ) * g_flash;
#endif
	return tf_weather_light::StyleShaderFactor( g_plan.time ) * g_flash;
}

float ModelLightFactor( bool isPlayer )
{
	float floorShader = -1.0f;
#ifdef TF_DEV_TESTS
	if( g_devFloor >= 0.0f )
		floorShader = tf_weather_light::ShaderFactor( g_devFloor );
#endif
	return tf_weather_light::ModelStyleScale( LightFactor(), isPlayer && Active(), floorShader );
}

void SetLightFlash( float boost )
{
	g_flash = boost > 0.0f ? boost : 1.0f;
}

tf_weather_light::Tint TintCurrent( void )
{
	if( !Active( ))
		return tf_weather_light::TintFor( tf_weather_rules::TimeOfDay::Original );
#ifdef TF_DEV_TESTS
	if( g_devTint.r >= 0.0f )
		return g_devTint;
#endif
	return tf_weather_light::TintFor( g_plan.time );
}

bool TintActive( void )
{
	if( !tf_weather_light::TintApplies( Active(), true ))
		return false;
#ifdef TF_DEV_TESTS
	if( g_devTint.r >= 0.0f )
		return true;
#endif
	return g_plan.time != tf_weather_rules::TimeOfDay::Original;
}

#ifdef TF_DEV_TESTS
void DevLightOverride( float perceivedFactor, float perceivedFloor )
{
	g_devFactor = perceivedFactor;
	g_devFloor = perceivedFloor;
}

void DevTintOverride( float r, float g, float b, float saturation )
{
	g_devTint = tf_weather_light::Tint{ r, g, b, saturation };
}

bool DevLightOverridden( void ) { return g_devFactor >= 0.0f || g_devFloor >= 0.0f; }
#endif

bool Feed( const unsigned char *bytes, int len )
{
	tf_weather_rules::Plan p;
	unsigned char flags = 0;
	if( !tf_weather_rules::Decode( bytes, len, p, flags ))
	{
		gEngfuncs.Con_DPrintf( "TFWEATHERCL refuse len=%d\n", len );
		return false;
	}
	g_plan = p;
	g_flags = flags;
	gEngfuncs.Con_DPrintf( "TFWEATHERCL family=%s time=%s precip=%s fog=%s storm=%d seed=%d active=%d\n", tf_weather_rules::FamilyName( p.family ), tf_weather_rules::TimeName( p.time ),
		tf_weather_rules::PrecipName( p.precip ), tf_weather_rules::FogName( p.fog ), p.storm ? 1 : 0, (int)p.seed, Active() ? 1 : 0 );
	{
		const tf_weather_light::Tint t = tf_weather_light::TintFor( p.time );
		gEngfuncs.Con_DPrintf( "TFWEATHERCL light time=%s factor=%.3f floor=%.3f tint=%.2f,%.2f,%.2f,%.2f\n", tf_weather_rules::TimeName( p.time ), tf_weather_light::StyleShaderFactor( p.time ),
			tf_weather_light::PlayerFloorShader(), t.r, t.g, t.b, t.saturation );
	}
	return true;
}

int MsgTFWeather( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	unsigned char b[tf_weather_rules::kWireBytes] = {};
	const int n = iSize < tf_weather_rules::kWireBytes ? iSize : tf_weather_rules::kWireBytes;
	for( int i = 0; i < n; i++ )
		b[i] = (unsigned char)READ_BYTE();
	END_READ();
	Feed( b, iSize );
	return 1;
}
}
