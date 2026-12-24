/*
tf_weather_sound.h - Tactical Force P15ck.5: the rain and wind loops of the weather plan
Rain: weather/rain.wav; a storm or snow adds a wind loop (weather/wind.wav for a storm, weather/coldwind.wav for snow). The volume follows how open the viewer's spot is: full in
the open, a quarter indoors, moderate overall (so footsteps and gunfire stay audible, Q9), smoothed so entering a building has no pop. The files are loaded by name on the client only
(the import script installs them, never committed); a missing file is silence plus one TFWEATHERCL line, never an error.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_weather_rules.h"

namespace tf_weather_sound
{
constexpr float kRainVolume = 0.35f;	// the rain loop in the open (moderate overall)
constexpr float kWindShare = 0.25f;	// wind loop: this share of kRainVolume's curve ... (kWindVolume = 0.25 x the same curve, design D5.6)
constexpr float kIndoorShare = 0.25f;	// the volume indoors, as a share of the open one
constexpr float kFadeInSeconds = 2.0f;	// the loops fade in when weather starts (no pop)

float OpenCurve( float openness );		// kIndoorShare + (1 - kIndoorShare) * openness, openness clamped to 0..1
float RainVolume( float openness );		// kRainVolume * OpenCurve
float WindVolume( float openness );		// kWindShare * OpenCurve (the design's 0.25 x the same curve)
float Smooth( float current, float target, float dt );	// openness smoothing, at most 0.1 per 0.1 s

// which loops a plan plays: bit 0 the rain loop (rain), bit 1 the storm wind (storm), bit 2 the cold wind (snow)
constexpr unsigned kLoopRain = 1, kLoopWind = 2, kLoopColdWind = 4;
unsigned LoopsFor( const tf_weather_rules::Plan &plan );

// every frame the weather draws (once per frame): the smoothed openness is tracked inside; plan inactive -> the loops stop
void Frame( const tf_weather_rules::Plan &plan, bool active, float openness, float frametime, const float *origin );	// origin: the viewed position (3 floats)
void Stop( void );	// map change, plan change, R_ResetWeather
float CurrentOpenness( void );
float CurrentRainVolume( void );	// what was last sent to the engine (stats)
float CurrentWindVolume( void );
}
