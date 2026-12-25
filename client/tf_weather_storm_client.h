/*
tf_weather_storm_client.h - Tactical Force P15ck.7: the client side of the lightning strikes (the TFThunder message)
A strike is only a seed (game_shared/tf_weather_storm.h): the pattern of the flash and the thunder follow from it, the same on every client. Each frame (from the weather frame update)
the flash term is recomputed: the style-0 light factor becomes 1 + flash x worldBoost (tf_weather_client::SetLightFlash) and the sky picture is multiplied by SkyFlashTerm(). There is
no 2D overlay and no white-out: the HUD and the flashbang are untouched. The thunder plays once, `thunderDelay` after the flash, with the volume of the viewer's openness
(an outdoor clap is louder than one heard from inside). A missing sound file is one TFWEATHERCL line, never an error.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_weather_storm.h"

namespace tf_weather_storm_client
{
constexpr float kThunderVolume = 0.6f;	// the thunder in the open (indoors: x tf_weather_sound::OpenCurve, a quarter at the least)

// a TFThunder message (or the test): starts a strike now; refused (false) when no active storm plan is current
bool OnStrike( unsigned short seed );
bool OnStrikeAt( unsigned short seed, float now );	// the same with the clock given (self-test)
int MsgTFThunder( const char *pszName, int iSize, void *pbuf );	// the user message hook
// every frame: computes the flash from the clock, drives tf_weather_client::SetLightFlash, plays the thunder when it is due
void Frame( const float *viewOrigin );
// the pure part: `now` is the client clock; playSound false skips the engine sound call (self-test)
void Update( float now, bool playSound, const float *viewOrigin );
float WorldFlashTerm( void );	// 1 + flash x worldBoost (1 outside a strike)
float SkyFlashTerm( void );	// 1 + flash x ( skyBoost - 1 ) (1 outside a strike)
float CurrentFlash( void );	// 0..1
bool StrikeActive( void );	// a strike is under way (flash or thunder still due)
bool ThunderPlayed( void );	// the thunder of the current (or last) strike has been handed to the engine
#ifdef TF_DEV_TESTS
void DevHold( float t );	// tf_dev_thunder_at <seconds>: freeze the current strike at that moment (a negative value releases it); a strike never ends while frozen
#endif
void Reset( void );		// a new map: no strike, no flash
}
