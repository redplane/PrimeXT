/*
tf_aim_distance.h - Tactical Force P15ad / P15ae: the dev weapon_meter, the pure part (no engine calls)
Unit conversion, the readout text "<xxx> Unit - <yyyy> meter", the barrel / hand decision and the hand point, and (P15ae) the two-point measuring rules.
Compiled into both DLLs; only the test build's client tool (client/hud_meter.cpp, weapon_meter) and the self-test call it.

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

// P15ae: the two-point measuring of weapon_meter. Fire places A, then B, then clears; the points are the aim points of the clicks.
float Distance( const V3 &a, const V3 &b );
V3 Midpoint( const V3 &a, const V3 &b );
struct MeterPoints { int count = 0; V3 a{}, b{}; };
enum class MeterClick { PlacedA, PlacedB, Cleared, Ignored };
// 0 + hit -> PlacedA; 1 + hit -> PlacedB; 2 (hit or not) -> Cleared; 0 / 1 and a miss -> Ignored (unchanged)
MeterClick OnClick( MeterPoints &p, bool hit, const V3 &aim );
const char *MeterClickName( MeterClick c );		// "A", "B", "clear", "ignored"
struct MeterReadout
{
	enum class Pair { StartToAim, AToAim, AToB };
	Pair pair;
	bool hit;
	float units;
};
// which pair the readout measures: 2 dots -> A to B (always a hit); 1 dot -> A to the live aim point (hit = liveHit); 0 -> the start (barrel / hand) to the aim point
MeterReadout ReadoutFor( const MeterPoints &p, bool liveHit, const V3 &liveAim, const V3 &start );
// where the text goes (human, 2026-12-06): with no dot or dot A only it is under the crosshair; once B is placed the readout under the crosshair is hidden and the
// A-B length is a label on the line itself; the third click (clear) brings the readout back
bool ReadoutUnderCrosshair( const MeterPoints &p );	// count < 2
bool LabelOnSegment( const MeterPoints &p );		// count >= 2
// the label's place on the A-B segment: n samples from A to B (t = i / ( n - 1 )), ok[i] = on screen and in front of the camera, ( sx[i], sy[i] ) its pixel position.
// Returns the sample nearest the middle whose label box ( labelW x labelH, centred on the point ) lies inside the screen ( 2 px margin ), -1 = none
int PickLabelSample( const bool *ok, const float *sx, const float *sy, int n, int labelW, int labelH, int screenW, int screenH );
}
