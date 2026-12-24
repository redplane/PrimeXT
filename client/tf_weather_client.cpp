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

namespace tf_weather_client
{
namespace
{
tf_weather_rules::Plan g_plan;
unsigned char g_flags = 0;
}

const tf_weather_rules::Plan &Current( void ) { return g_plan; }
unsigned char Flags( void ) { return g_flags; }
bool Active( void ) { return ( g_flags & tf_weather_rules::kFlagActive ) != 0 && tf_weather_rules::Active( g_plan ); }

void Reset( void )
{
	g_plan = tf_weather_rules::Plan();
	g_flags = 0;
}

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
