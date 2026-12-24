/*
tf_weather_skies.h - Tactical Force P15ck.3: the sky slots of the dynamic weather, which sky a plan uses, and how dark it is drawn
Compiled into the server and the client DLL. No engine calls (the server lists the installed files and passes them in), so the self-tests check every branch.
The skies themselves are third-party images installed by scripts\import-dev-assets.bat (scripts\assets\tf_skies.py, manifest scripts\assets\tf-skies.tsv); a slot is
named tf_<slot> and lives in gfx\env\tf_<slot>{rt,lf,up,dn,ft,bk}.tga. See TACTICAL_FORCE.md "Dynamic sky and weather (P15ck)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weather_rules.h"
#include <vector>

namespace tf_weather_skies
{
enum class Pool : unsigned char { Dawn, Dusk, Night, Storm, Overcast, SnowDay, SnowDusk, SnowNight };

struct Slot
{
	const char *name;	// the installed name, tf_<slot>
	Pool pool;
	bool darkenByTime;	// drawn darker by the time of day (one storm or overcast sky serves every time)
	bool urbanOnly;		// only on a map the data file marks urban (the city night sky)
	int faceSize;		// 256 or 1024 (pixels)
};

int SlotCount( void );
const Slot &SlotAt( int i );
int FindSlot( const char *name );	// -1 unknown (letter case ignored)

// the six face suffixes the engine loads
constexpr int kSideCount = 6;
const char *SideName( int i );		// "rt", "lf", "up", "dn", "ft", "bk"

// Candidate slot indices for the plan, catalogue order; empty = the plan keeps the map's own sky (Original and clear)
std::vector<int> PoolFor( const tf_weather_rules::Plan &p, bool urban );

// The chosen slot among the installed candidates, -1 = the map's own sky. installed has SlotCount() entries.
// *missing (optional) gets every candidate that is not installed (catalogue order). *fallback (optional) is true when there were candidates but none is installed.
int Pick( const std::vector<int> &candidates, const bool *installed, unsigned short seed, std::vector<int> *missing, bool *fallback = nullptr );

// How bright the sky is drawn (1.0 = the image as it is): a darkenByTime sky, or the map's own sky with the plan's darkness, by the time of day
float SkyBrightness( tf_weather_rules::TimeOfDay t, bool darkened );	// 1.0 when !darkened
// The same brightness as the sky shader multiplies it in: the renderer applies a display gamma after the sky is drawn, so the factor is the perceived brightness to the power 2.2
constexpr float kSkyShaderGamma = 2.2f;
float SkyShaderFactor( tf_weather_rules::TimeOfDay t, bool darkened );
}
