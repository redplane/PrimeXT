/*
tf_weather_storm.h - Tactical Force P15ck.7: the lightning strikes of a thunderstorm (pure rules, no engine calls)
The server schedules a strike every 6 to 25 s (NextGap) and sends only a 16-bit seed (TFThunder); every client derives the same flash pattern and the same thunder (which sound, how
long after the flash) from that seed with StrikeFrom, so every player sees and hears the same strike. The flash brightens the sky strongly and the map a little (style-0 light);
it is never a white-out. No gameplay effect. See TACTICAL_FORCE.md "Dynamic sky and weather (P15ck)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_weather_storm
{
constexpr float kMinGap = 6.0f, kMaxGap = 25.0f;	// seconds between two strikes (uniform)
constexpr int kMaxPulses = 3;
constexpr float kMinPulse = 0.08f, kMaxPulse = 0.25f;	// one pulse lasts this long
constexpr float kMinPause = 0.05f, kMaxPause = 0.20f;	// the dark pause between two pulses
constexpr float kRiseTime = 0.02f;	// a pulse rises to its peak in 20 ms, then falls linearly
constexpr float kMinWorldBoost = 0.30f, kMaxWorldBoost = 0.50f;	// style-0 light x ( 1 + flash x worldBoost ): the map a little
constexpr float kMinSkyBoost = 2.0f, kMaxSkyBoost = 3.0f;	// the sky picture x ( 1 + flash x ( skyBoost - 1 ) ): the sky strongly
constexpr int kThunderSounds = 3;	// 0 thunder1, 1 thunder2, 2 thunder_clap
constexpr float kMinThunderDelay = 0.3f, kMaxThunderDelay = 3.0f;

struct Strike
{
	int pulses;		// 1..3
	float start[kMaxPulses];	// seconds after the strike began
	float length[kMaxPulses];
	float worldBoost, skyBoost;
	int thunder;		// 0..2
	float thunderDelay;	// seconds after the strike began
};

Strike StrikeFrom( unsigned short seed );
// 0..1: 0 outside the pulses and after the last one, 1 at the peak of a pulse; the same on every machine
float FlashAt( const Strike &s, float t );
// the next gap in seconds (6..25), advancing the generator state (any value; 0 is replaced by a fixed start)
float NextGap( unsigned &rngState );
const char *ThunderSample( int index );	// "weather/thunder1.wav", ... relative to sound/ ; "" for an index out of range

constexpr int kWireBytes = 2;	// the TFThunder message: a short seed (little endian)
void EncodeStrike( unsigned short seed, unsigned char out[kWireBytes] );
bool DecodeStrike( const unsigned char *in, int len, unsigned short &seed );	// false (seed untouched) when the length is not kWireBytes
}
