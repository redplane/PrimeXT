/*
crosshair_math.h - Tactical Force P10b: pure helpers of the dynamic crosshair (no engine calls, no weapon ids)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_accuracy.h"
#include "weapon_predicting_context.h"

namespace crosshair_math
{

constexpr float kBaseGap = 4.0f;	// [CSC] cs16-client default minGap, in 480-line units
constexpr float kMaxGap = 15.0f;	// [CSC] ammo.cpp:1283 MAX_XHAIR_GAP, the largest gap CS shows (480-line units; the CS path scales by height / 480)
constexpr float kMinRadius = 5.0f;	// circle minimum radius, 480-line units (11.25 px at 1080p): clearly outside the dot, well under kMaxGap
constexpr int kAlphaLevels = 12;	// pre-baked alpha textures between kDipFloor x alpha and alpha (the CS fire dip picks one)
constexpr float kDipFloor = 0.6f;

enum class Visibility { Hidden, Dynamic, StockZoom };

struct Settings
{
	int style;		// 0 lines, 1 lines + dot, 2 circle + dot
	float size;		// 480-line units
	float thickness;	// 480-line units
	float gap;		// 480-line units, added to the base gap
	float dot;		// 480-line units
	int r, g, b;
	float alpha;		// 0..255
	bool outline;
	bool dynamic;
};

// everything ComputeVisibility needs, already reduced to booleans
struct VisState
{
	bool crosshairCvar;	// engine cvar `crosshair`
	bool hudDraw;		// `hud_draw`
	bool dead;
	bool intermission;
	bool observing;
	bool hudHidden;		// HIDEHUD_WEAPONS or HIDEHUD_ALL
	bool hasWeapon;
	bool zoomed;
	bool hasZoomSprite;
	bool hipHidden;		// P11o: the weapon shows no dynamic crosshair while not zoomed (CS 1.6 snipers); trailing, false in older initialisers
	bool scopeActive;	// P11o: the scope overlay is shown: the stock and the dynamic crosshair are never drawn (the scope has its own sniper crosshair)
};

// shot detection state, one per HUD element
struct ShotTracker
{
	bool init;
	int weaponId;
	bool predicted;
	float age;
	int shots;
	unsigned counter;
	double sampleTime;
};

float MovementFactor( const tf_accuracy::Movement &m );	// air 2, duck-still 0.5, else lerp( 1, 1.5, SpeedBlend )
float TargetGap( float spreadPx480, const tf_accuracy::Movement &m, float userGap, bool dynamic );	// 480-line units
float DecayExcess( float excess, float dt );	// CS decay curve, frame-rate independent, never below 0
float LineLength( float shownGap, float restGap, float size );	// [size, 3 * size]
float SpreadToPixels( float spread, float fovYDeg, int screenH );
float MinRadiusPx( float dotPx, float thicknessPx, float scale );	// circle floor: kMinRadius * scale, never inside dot + ring + 2 px
int AlphaLevelIndex( float alphaCur, float baseAlpha );	// 0 .. kAlphaLevels - 1: which baked texture is closest to alphaCur
int AlphaLevelByte( int level, float baseAlpha );	// alpha byte baked into texture `level` (level kAlphaLevels - 1 = baseAlpha)
float FovYFallback( float fovXDeg );	// 4:3 rule, degrees
int ClampStyle( float v );	// 0..2, anything else (or NaN) -> 0
bool ParseColor( const char *s, int &r, int &g, int &b );	// false -> caller uses the default
float ClampSetting( float v, float lo, float hi, float fallback );	// non-finite -> fallback
Settings Sanitize( float style, float size, float thickness, float gap, const char *color, float alpha, float outline, float dot, float dynamic );
Visibility ComputeVisibility( const VisState &s );
bool DetectShot( ShotTracker &t, const LocalAccuracySample &s );

}
