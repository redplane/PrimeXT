/*
tf_rate_of_fire.h - Tactical Force P15x: the rate of fire range of a weapon type and the RPM picked for one weapon instance.
Compiled into both the client and the server DLL (game_shared/weapons/*.cpp). Pure functions, no engine calls, so the client prediction and
the server agree exactly. A weapon has a min / max RPM (0 / 0 = undefined: the weapon keeps its own cycle time); the server picks one whole RPM
in the range when a player first gets the instance, and the shot gap is then 60 / RPM.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_rate_of_fire
{
constexpr int kUndefined = 0;	// 0 / 0 = the weapon's own cycle time (the behaviour before P15x)
constexpr int kMaxRpm = 2000;	// fits the 11-bit weapon_data_t.iuser4 (2047)
constexpr int kNetBits = 11;

struct Range
{
	int minRpm;
	int maxRpm;
};

constexpr Range kNone = { 0, 0 };

Range MakeRange( int minRpm, int maxRpm );	// either <= 0 -> kNone; each clamped to <= kMaxRpm; min > max -> swapped
constexpr bool IsDefined( const Range &r ) { return r.minRpm > 0 && r.maxRpm >= r.minRpm; }
int Pick( const Range &r, int roll );		// undefined -> 0; else roll clamped to [min, max] (the server rolls RANDOM_LONG( min, max ) or tf_dev_rof_force)
bool NeedsPick( const Range &r, int current );	// IsDefined( r ) && current == 0
int FromState( const Range &r, int raw );	// a net / save value: undefined range -> 0; raw <= 0 -> 0; else clamped to [min, max]
float IntervalFor( int rpm );			// rpm > 0 -> 60 / rpm; else 0
float ShotInterval( int rpm, float fallback );	// rpm > 0 -> IntervalFor( rpm ); else fallback
Range RangeFor( int weaponId );			// the per-weapon table: WEAPON_AUGA1 -> { AUGA1_MIN_RPM, AUGA1_MAX_RPM }, every other id kNone
}
