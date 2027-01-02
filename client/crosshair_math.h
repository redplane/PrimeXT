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
constexpr float kMaxGap = 15.0f;	// [CSC] ammo.cpp:1283 MAX_XHAIR_GAP, the largest gap CS shows (480-line units; the CS path scales by height / 480); P15dg.2: the floor of a Range model's max gap
constexpr float kSpreadMaxGap = 40.0f;	// P15dg.2: the largest gap of the Spread model. The one-percentage spreads are much wider than the CS ones (an M4A1 at 85 % is 0.0375, 12 units at 1200p): with the CS cap of 15 every rifle would sit on the cap and show nothing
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

float TargetGap( float spreadPx480, float userGap, bool dynamic );	// 480-line units; P15dg.2: the movement penalty is in the spread, so there is no movement factor any more
float DecayExcess( float excess, float dt );	// CS decay curve, frame-rate independent, never below 0
float LineLength( float shownGap, float restGap, float size );	// [size, 3 * size]
float SpreadToPixels( float spread, float fovYDeg, int screenH );
float MinRadiusPx( float dotPx, float thicknessPx, float scale );	// circle floor: kMinRadius * scale, never inside dot + ring + 2 px
constexpr float kDefaultSize = 5.0f;	// P15bg.1: tf_crosshair_size default (480-line units), the Medium size of the Customize screen
float CircleSizeFactor( float size );	// P15bg.1: the circle floor scales with the size setting: size / kDefaultSize (1 at the default), clamped 0.2 .. 8
int AlphaLevelIndex( float alphaCur, float baseAlpha );	// 0 .. kAlphaLevels - 1: which baked texture is closest to alphaCur
int AlphaLevelByte( int level, float baseAlpha );	// alpha byte baked into texture `level` (level kAlphaLevels - 1 = baseAlpha)
float FovYFallback( float fovXDeg );	// 4:3 rule, degrees
int ClampStyle( float v );	// 0..2, anything else (or NaN) -> 0
bool ParseColor( const char *s, int &r, int &g, int &b );	// false -> caller uses the default
float ClampSetting( float v, float lo, float hi, float fallback );	// non-finite -> fallback
Settings Sanitize( float style, float size, float thickness, float gap, const char *color, float alpha, float outline, float dot, float dynamic );
Visibility ComputeVisibility( const VisState &s );

// P12l: one frame of the dynamic crosshair as pure data. Everything that decides what is drawn (gap, radius, alpha, outline) is
// computed here from sanitised inputs, so a shot can never produce a NaN / inf / off-screen / transparent crosshair.
constexpr float kFireHold = 0.15f;	// seconds after a shot in which the outline is forced (keeps it readable on the muzzle-flash frame)
constexpr float kMaxSpreadPx = 4000.0f;	// input sanity bound; the drawn gap and radius are capped far lower (kMaxGap)
constexpr float kRangeGapLimit = 60.0f;	// P12n: hard ceiling of CrosshairParams::maxGap (480-line units); 60 + 3 x 40 + 20 < 240 keeps FrameIsValid
struct FrameState { float shownGap; float shownRadius; float alphaCur; float fireHold; };	// persists between frames (zero it on VidInit)
struct FrameIn
{
	Settings st;
	bool hasAccuracy;		// the weapon has an accuracy row (circle follows the spread); else the line gap
	float spreadPx, restPx;		// pixels: the next shot's spread and the best standing one (the reference)
	float aimPx = 0.0f;		// P15dg.2: a Range-model weapon (shotgun): the spread of the aim error, added to the range gap (pixels)
	tf_accuracy::Movement movement;
	bool shot;			// a shot was detected this frame
	float dt;			// seconds
	float scale;			// screen height / 480
	tf_accuracy::CrosshairParams gapModel = {};	// P12n: trailing, default Spread (P10b)
};
struct FrameOut
{
	int gapPx, len, thicknessPx;	// line style (pixels)
	float radius;			// circle style (pixels)
	float alpha;			// absolute 0..255
	int alphaLevel;
	bool outline;
	bool valid;			// computed (FrameIsValid checks the values)
};
float FiniteOr( float v, float fallback );
tf_accuracy::CrosshairParams SanitizeGapModel( const tf_accuracy::CrosshairParams &g );	// P12n: invalid -> Spread; maxGap in [kMaxGap, kRangeGapLimit]
void RangeGaps( const tf_accuracy::CrosshairParams &g, float coneRatio, float userGap, float &rest, float &fired );	// 480-line units
void StepFrame( FrameState &fs, const FrameIn &in, FrameOut &out );
bool FrameIsValid( const FrameOut &o, int screenW, int screenH );
bool DetectShot( ShotTracker &t, const LocalAccuracySample &s );

}
