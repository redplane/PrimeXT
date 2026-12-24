/*
tf_weather_sound.cpp - Tactical Force P15ck.5: the rain and wind loops of the weather plan (see tf_weather_sound.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "tf_weather_sound.h"
#include "render/tf_weather_columns.h"

#ifndef SND_CHANGE_VOL
#define SND_CHANGE_VOL ( 1 << 6 )
#endif

namespace tf_weather_sound
{
namespace
{
struct Loop
{
	const char *sample;	// relative to sound/
	const char *path;	// relative to the game folder, for the existence check
	int exists;		// -1 unknown, 0 missing, 1 present
	float sent;		// the volume last handed to the engine, < 0 when not playing
	float lastCall;	// the time of the last call (the sound is refreshed at least once a second)
};

Loop g_loops[3] = {
	{ "weather/rain.wav", "sound/weather/rain.wav", -1, -1.0f, 0.0f },
	{ "weather/wind.wav", "sound/weather/wind.wav", -1, -1.0f, 0.0f },
	{ "weather/coldwind.wav", "sound/weather/coldwind.wav", -1, -1.0f, 0.0f },
};
float g_openness = 0.0f;
float g_fade = 0.0f;
float g_time = 0.0f;
bool g_primed = false;

float Clamp01( float v ) { return v < 0.0f ? 0.0f : ( v > 1.0f ? 1.0f : v ); }

bool Present( Loop &l )
{
	if( l.exists < 0 )
	{
		int len = 0;
		byte *f = gEngfuncs.COM_LoadFile( l.path, 5, &len );
		l.exists = ( f && len > 0 ) ? 1 : 0;
		if( f ) gEngfuncs.COM_FreeFile( f );
		if( !l.exists )
			gEngfuncs.Con_DPrintf( "TFWEATHERCL sound-missing=%s\n", l.sample );
	}
	return l.exists == 1;
}

int PlayerIndex( void )
{
	cl_entity_t *p = gEngfuncs.GetLocalPlayer();
	return p ? p->index : 0;
}

void StopLoop( Loop &l )
{
	if( l.sent < 0.0f )
		return;
	gEngfuncs.pEventAPI->EV_StopSound( PlayerIndex(), CHAN_STATIC, l.sample );
	l.sent = -1.0f;
}

// start the loop, or change its volume (SND_CHANGE_VOL starts it when it is not playing)
void Drive( Loop &l, float vol, const Vector &origin )
{
	if( !Present( l ))
		return;
	const int q = (int)( vol * 255.0f + 0.5f );
	const bool same = l.sent >= 0.0f && (int)( l.sent * 255.0f + 0.5f ) == q;
	if( same && g_time - l.lastCall < 1.0f )
		return;
	l.lastCall = g_time;
	l.sent = vol;
	gEngfuncs.pEventAPI->EV_PlaySound( PlayerIndex(), (float *)&origin.x, CHAN_STATIC, l.sample, vol, ATTN_NONE, SND_CHANGE_VOL, PITCH_NORM );
}
}

float OpenCurve( float openness )
{
	return kIndoorShare + ( 1.0f - kIndoorShare ) * Clamp01( openness );
}

float RainVolume( float openness ) { return kRainVolume * OpenCurve( openness ); }
float WindVolume( float openness ) { return kWindShare * OpenCurve( openness ); }

float Smooth( float current, float target, float dt )
{
	if( !( dt > 0.0f )) return current;
	const float step = dt * 1.0f;	// 0.1 per 0.1 s
	if( target > current + step ) return current + step;
	if( target < current - step ) return current - step;
	return target;
}

unsigned LoopsFor( const tf_weather_rules::Plan &plan )
{
	using namespace tf_weather_rules;
	if( !Active( plan ))
		return 0;
	unsigned m = 0;
	if( plan.precip == Precip::Rain )
	{
		m |= kLoopRain;
		if( plan.storm )
			m |= kLoopWind;
	}
	else if( plan.precip == Precip::Snow )
		m |= kLoopColdWind;
	return m;
}

float CurrentOpenness( void ) { return g_openness; }
float CurrentRainVolume( void ) { return g_loops[0].sent < 0.0f ? 0.0f : g_loops[0].sent; }
float CurrentWindVolume( void )
{
	const float a = g_loops[1].sent < 0.0f ? 0.0f : g_loops[1].sent, b = g_loops[2].sent < 0.0f ? 0.0f : g_loops[2].sent;
	return a > b ? a : b;
}

void Stop( void )
{
	for( int i = 0; i < 3; i++ )
		StopLoop( g_loops[i] );
	g_fade = 0.0f;
	g_primed = false;
	g_openness = 0.0f;
}

void Frame( const tf_weather_rules::Plan &plan, bool active, float openness, float frametime, const float *origin )
{
	const unsigned want = active ? LoopsFor( plan ) : 0;
	if( !want )
	{
		Stop();
		return;
	}
	if( frametime < 0.0f ) frametime = 0.0f;
	if( frametime > 0.1f ) frametime = 0.1f;
	g_time += frametime;
	if( !g_primed )
	{
		g_openness = Clamp01( openness );	// the first value is taken as it is: no slow start from a wrong place
		g_primed = true;
	}
	else
		g_openness = Smooth( g_openness, Clamp01( openness ), frametime );
	g_fade += frametime / kFadeInSeconds;
	if( g_fade > 1.0f ) g_fade = 1.0f;

	const Vector at( origin[0], origin[1], origin[2] );
	for( int i = 0; i < 3; i++ )
	{
		const unsigned bit = 1u << i;
		if( !( want & bit ))
		{
			StopLoop( g_loops[i] );
			continue;
		}
		const float vol = ( i == 0 ? RainVolume( g_openness ) : WindVolume( g_openness )) * g_fade;
		Drive( g_loops[i], vol, at );
	}
}
}
