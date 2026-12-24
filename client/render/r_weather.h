/*
r_weather.cpp - rain and snow code based on original code by BUzer
Copyright (C) 2011 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#ifndef R_WEATHER_H
#define R_WEATHER_H

#define DRIPSPEED			900	// speed of raindrips (pixel per secs)
#define SNOWSPEED			200	// speed of snowflakes
#define SNOWFADEDIST		80

#define MAX_RAIN_VERTICES		65536	// snowflakes and waterrings draw as quads
#define MAX_RAIN_INDICES		MAX_RAIN_VERTICES * 4

// this limits can be blindly increased
#define MAXDRIPS			40000	// max raindrops
#define MAXFX			20000	// max effects

#include "tf_weather_precip.h"	// RainParams (P15ck.5)

#define MODE_RAIN			0
#define MODE_SNOW			1

#define DRIP_SPRITE_HALFHEIGHT	46
#define DRIP_SPRITE_HALFWIDTH		8
#define SNOW_SPRITE_HALFSIZE		3
#define MAX_RING_HALFSIZE		25	

typedef struct cl_drip
{
	float		birthTime;
	float		startZ;		// the height it was created at (the snow fade-in starts there; P15ck.5)
	float		minHeight;	// minimal height to kill raindrop
	Vector		origin;
	float		alpha;

	float		xDelta;		// side speed
	float		yDelta;
	int		landInWater;
} cl_drip_t;

typedef struct cl_rainfx
{
	float		birthTime;
	float		life;
	Vector		origin;
	float		alpha;
} cl_rainfx_t;

void R_InitWeather( void );
void R_ResetWeather( void );
void R_DrawWeather( void );
void R_ParseRainMessage( void );

// P15ck.5: the weather plan's rain and snow. A non-null p takes over the rain system (the map's own env_rain values are kept aside), nullptr gives control back to RainData / the rain file.
void R_SetWeatherParams( const RainParams *p );
// One drop candidate at (x, y): false when no drop is made there (a Closed or not yet resolved column, a start inside a solid, a water error). Every trace is world-only (PM_WORLD_ONLY): no entity stops a drop.
// tf: the plan's columns decide where drops may start (and from what height); not tf: the map's env_rain, from Rain.globalHeight.
bool R_WeatherDropFrom( float x, float y, float viewZ, bool tf, float xDelta, float yDelta, Vector &start, float &deathHeight, bool &inWater );
bool R_WeatherTfActive( void );

#ifdef TF_DEV_TESTS
struct WeatherStats
{
	int dripsAlive, fxAlive, spawnedLastSecond, droppedLastSecond, mode, dripsPerSecond;
	bool tfActive;
};
void R_WeatherGetStats( WeatherStats &out );
void R_WeatherFpsBegin( float seconds );	// logs TFWEATHERFPS (frames, seconds, fps) after that many seconds of client time
#endif

#endif//R_WEATHER_H
