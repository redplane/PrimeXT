/*
tf_weather_precip.h - Tactical Force P15ck.5: the rain and snow amounts of the weather plan
Pure rules (no engine calls): the plan's precipitation, storm flag and wind become the parameters of the PrimeXT rain / snow system (r_weather.cpp).
There is no client setting that changes them: every client sees the amount the server's plan says (Q11).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_weather_rules.h"

// the parameters of the rain / snow system (the fields of the map's env_rain message, r_weather.cpp)
struct RainParams
{
	int dripsPerSecond = 0;
	float distFromPlayer = 0.0f;	// half-width of the square around the viewer (u)
	float windX = 0.0f, windY = 0.0f;	// u/s
	float randX = 0.0f, randY = 0.0f;	// random spread, u/s
	int mode = 0;			// 0 rain, 1 snow (MODE_RAIN, MODE_SNOW)
	float sizeScale = 1.0f;	// multiplies the snowflake size
	float alphaScale = 1.0f;	// multiplies the drop opacity (heavy rain is more visible); 1 = as the map's env_rain
};

namespace tf_weather_precip
{
// tuned on screenshots (P15ck.5)
constexpr int kRainDrips = 5500;		// drops per second, ordinary rain
constexpr int kStormDrips = 8500;		// drops per second, a thunderstorm
constexpr int kSnowDrips = 4000;		// flakes per second
constexpr float kRainRadius = 800.0f;	// u
constexpr float kStormRadius = 800.0f;
constexpr float kSnowRadius = 800.0f;
constexpr float kRainWind = 4.0f;		// u/s per wind unit (plan wind -100..100)
constexpr float kSnowWind = 1.0f;
constexpr float kStormWindMore = 1.5f;	// a storm leans 1.5 times as much
constexpr float kRainRand = 20.0f;		// u/s
constexpr float kSnowRand = 30.0f;
constexpr float kRainAlpha = 2.2f;	// drop opacity scale
constexpr float kStormAlpha = 2.8f;
constexpr float kSnowAlpha = 3.2f;
constexpr float kSnowSize = 1.6f;	// flake size scale (the map snow flake is 6 u wide)
constexpr float kDropHeight = 1500.0f;	// drops start at most this far above the viewer (u)

// false: the plan has no TF rain or snow (no plan, inactive, or precipitation none): the map's own env_rain then works as before
bool ParamsFor( const tf_weather_rules::Plan &plan, RainParams &out );
}
