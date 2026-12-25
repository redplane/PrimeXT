/*
tf_weather_storm_client.cpp - Tactical Force P15ck.7: the client side of the lightning strikes (see tf_weather_storm_client.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "event_api.h"
#include "tf_weather_storm_client.h"
#include "tf_weather_client.h"
#include "tf_weather_sound.h"

namespace tf_weather_storm_client
{
namespace
{
bool g_have = false;
tf_weather_storm::Strike g_strike;
float g_start = 0.0f;
bool g_thunderDone = false;
float g_flash = 0.0f;
#ifdef TF_DEV_TESTS
float g_devHold = -1.0f;	// >= 0: the strike time every frame uses (tf_dev_thunder_at); < 0 off
#endif
int g_exists[tf_weather_storm::kThunderSounds] = { -1, -1, -1 };	// per sound: -1 unknown, 0 missing, 1 present

bool Present( int index )
{
	if( g_exists[index] < 0 )
	{
		char path[96];
		snprintf( path, sizeof( path ), "sound/%s", tf_weather_storm::ThunderSample( index ));
		path[sizeof( path ) - 1] = 0;
		int len = 0;
		byte *f = gEngfuncs.COM_LoadFile( path, 5, &len );
		g_exists[index] = ( f && len > 0 ) ? 1 : 0;
		if( f ) gEngfuncs.COM_FreeFile( f );
		if( !g_exists[index] )
			gEngfuncs.Con_DPrintf( "TFWEATHERCL sound-missing=%s\n", tf_weather_storm::ThunderSample( index ));
	}
	return g_exists[index] == 1;
}

void PlayThunder( const float *viewOrigin )
{
	const int i = g_strike.thunder;
	if( i < 0 || i >= tf_weather_storm::kThunderSounds || !Present( i ))
		return;
	cl_entity_t *p = gEngfuncs.GetLocalPlayer();
	const float vol = kThunderVolume * tf_weather_sound::OpenCurve( tf_weather_sound::CurrentOpenness());
	gEngfuncs.pEventAPI->EV_PlaySound( p ? p->index : 0, (float *)viewOrigin, CHAN_AUTO, tf_weather_storm::ThunderSample( i ), vol, ATTN_NONE, 0, PITCH_NORM );
	gEngfuncs.Con_DPrintf( "TFWEATHERCL thunder-play sample=%s volume=%.3f openness=%.2f\n", tf_weather_storm::ThunderSample( i ), vol, tf_weather_sound::CurrentOpenness());
}
}

bool OnStrikeAt( unsigned short seed, float now )
{
	if( !tf_weather_client::Active() || !( tf_weather_client::Flags() & tf_weather_rules::kFlagStorm ))
	{
		gEngfuncs.Con_DPrintf( "TFWEATHERCL thunder seed=%d ignored (no storm plan)\n", (int)seed );
		return false;
	}
	g_strike = tf_weather_storm::StrikeFrom( seed );
#ifdef TF_DEV_TESTS
	g_devHold = -1.0f;
#endif
	g_start = now;
	g_have = true;
	g_thunderDone = false;
	gEngfuncs.Con_DPrintf( "TFWEATHERCL thunder seed=%d pulses=%d thunder=%d delay=%.2f\n", (int)seed, g_strike.pulses, g_strike.thunder, g_strike.thunderDelay );
	return true;
}

bool OnStrike( unsigned short seed )
{
	return OnStrikeAt( seed, gEngfuncs.GetClientTime());
}

int MsgTFThunder( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	unsigned char b[tf_weather_storm::kWireBytes] = {};
	const int n = iSize < tf_weather_storm::kWireBytes ? iSize : tf_weather_storm::kWireBytes;
	for( int i = 0; i < n; i++ )
		b[i] = (unsigned char)READ_BYTE();
	END_READ();
	unsigned short seed = 0;
	if( tf_weather_storm::DecodeStrike( b, iSize, seed ))
		OnStrike( seed );
	else
		gEngfuncs.Con_DPrintf( "TFWEATHERCL thunder refuse len=%d\n", iSize );
	return 1;
}

void Update( float now, bool playSound, const float *viewOrigin )
{
	if( !g_have || !tf_weather_client::Active())
	{
		g_flash = 0.0f;
		tf_weather_client::SetLightFlash( 1.0f );
		return;
	}
#ifdef TF_DEV_TESTS
	const float t = g_devHold >= 0.0f ? g_devHold : now - g_start;	// tf_dev_thunder_at: the strike is frozen at one moment (evidence screenshots)
#else
	const float t = now - g_start;
#endif
	if( t < 0.0f )	// the clock went back (a map or demo restart): drop the strike
	{
		Reset();
		tf_weather_client::SetLightFlash( 1.0f );
		return;
	}
	g_flash = tf_weather_storm::FlashAt( g_strike, t );
	tf_weather_client::SetLightFlash( WorldFlashTerm());
	if( !g_thunderDone && t >= g_strike.thunderDelay )
	{
		g_thunderDone = true;
		if( playSound )
			PlayThunder( viewOrigin );
	}
	const float lastEnd = g_strike.start[g_strike.pulses - 1] + g_strike.length[g_strike.pulses - 1];
	if( g_thunderDone && t >= lastEnd )
	{
		g_have = false;	// the strike is over: the light is the time-of-day level exactly (flash 0, boost 1)
		g_flash = 0.0f;
		tf_weather_client::SetLightFlash( 1.0f );
	}
}

void Frame( const float *viewOrigin )
{
	Update( gEngfuncs.GetClientTime(), true, viewOrigin );
}

float WorldFlashTerm( void ) { return g_have && g_flash > 0.0f ? 1.0f + g_flash * g_strike.worldBoost : 1.0f; }
float SkyFlashTerm( void ) { return g_have && g_flash > 0.0f ? 1.0f + g_flash * ( g_strike.skyBoost - 1.0f ) : 1.0f; }
float CurrentFlash( void ) { return g_have ? g_flash : 0.0f; }
bool StrikeActive( void ) { return g_have; }
bool ThunderPlayed( void ) { return g_have && g_thunderDone; }

void Reset( void )
{
	g_have = false;
	g_thunderDone = false;
	g_flash = 0.0f;
#ifdef TF_DEV_TESTS
	g_devHold = -1.0f;
#endif
}

#ifdef TF_DEV_TESTS
void DevHold( float t ) { g_devHold = t; }
#endif
}
