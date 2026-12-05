/*
tf_aim_distance.h - Tactical Force P15ad: the dev aim-distance tool, the pure part (no engine calls)
Unit conversion, the readout text "<xxx> Unit - <yyyy> meter", the barrel / hand decision and the hand point. Compiled into both DLLs; only the test
build's client tool (client/hud_aim_distance.cpp, tf_dev_aimdist) and the self-test call it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "weapons/tf_weapon_registry.h"

namespace tf_aim_distance
{
constexpr float kTraceLength = 16384.0f;		// u
constexpr int kMaxMuzzleAgeFrames = 2;
constexpr float kHandForward = 16.0f, kHandRight = 6.0f, kHandUp = -6.0f;	// view frame, u: where a hand-held thing is drawn
constexpr float kMetersPerUnit = 0.0254f;		// 1 u = 1 inch, exactly (the project scale: 39.37 u per metre)
constexpr int kMinTextTop = 24;				// px under the screen centre

struct V3 { float x, y, z; };

enum class Mode { Off = 0, Eye = 1, Barrel = 2 };
Mode ModeFromCvar( float value );			// <= 0 or NaN -> Off; 2 -> Barrel; any other value > 0 -> Eye

enum class Source { Muzzle, Hand };
// Grenade and Equipment (the C4) have no barrel (the M61's attachment 0 is its camera bone); no weapon, no capture or a stale capture -> Hand
Source SourceFor( tf_weapon_registry::WeaponClass weaponClass, bool hasWeapon, bool hasMuzzleCapture, int muzzleAgeFrames );
const char *SourceName( Source s );			// "muzzle" / "hand"

V3 HandPoint( const V3 &eye, const V3 &forward, const V3 &right, const V3 &up );	// eye + forward * 16 + right * 6 + up * -6

float UnitsToMeters( float units );			// units * 0.0254
// hit: "%d Unit - %.2f meter" (units rounded to a whole number, metres from the unrounded units); not a hit, or a negative / NaN distance: "--- Unit - --- meter".
// Truncated to outSize - 1 characters, always terminated; returns the length written (0 for outSize <= 0).
int FormatReadout( char *out, int outSize, bool hit, float units );
int TextTopOffset( int crosshairExtentPx );		// max( 24, extent + 8 ): the readout's top below the screen centre
}
