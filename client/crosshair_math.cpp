/*
crosshair_math.cpp - Tactical Force P10b: pure helpers of the dynamic crosshair

Sources: [CSC] = Velaron/cs16-client commit 4120cba6ca205bed0e0b5e02a9ed51e08d73b080 cl_dll/ammo.cpp (movement
factors air x2, run x1.5, duck x0.5, default minGap 4, the gap decay `gap -= 0.013 * gap + 0.1` per 100 fps frame).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "crosshair_math.h"
#include <math.h>
#include <stdio.h>

namespace crosshair_math
{

static const float kDefaultColor[3] = { 50.0f, 250.0f, 50.0f };

static bool Finite( float v ) { return v == v && v - v == 0.0f; }

float MovementFactor( const tf_accuracy::Movement &m )
{
	if( !m.onGround )
		return 2.0f;
	const float k = tf_accuracy::SpeedBlend( m.speed2D );
	if( m.ducking && k <= 0.0f )
		return 0.5f;
	return 1.0f + 0.5f * k;
}

float TargetGap( float spreadPx480, const tf_accuracy::Movement &m, float userGap, bool dynamic )
{
	const float factor = dynamic ? MovementFactor( m ) : 1.0f;
	// [CSC] ammo.cpp GetCrosshairGap: the gap is capped, the user gap is added after the cap
	float gap = kBaseGap * factor + spreadPx480;
	if( gap > kMaxGap ) gap = kMaxGap;
	return gap + userGap;
}

float DecayExcess( float excess, float dt )
{
	if( excess <= 0.0f || dt <= 0.0f )
		return excess > 0.0f ? excess : 0.0f;
	const float c = 0.1f / 0.013f;
	float r = ( excess + c ) * powf( 0.987f, 100.0f * dt ) - c;
	return r > 0.0f ? r : 0.0f;
}

float LineLength( float shownGap, float restGap, float size )
{
	float len = size + 0.5f * ( shownGap - restGap );
	if( len < size ) len = size;
	if( len > 3.0f * size ) len = 3.0f * size;
	return len;
}

float SpreadToPixels( float spread, float fovYDeg, int screenH )
{
	const float t = tanf( fovYDeg * 0.5f * 3.14159265f / 180.0f );
	if( t <= 0.0f )
		return 0.0f;
	return spread * ( (float)screenH * 0.5f ) / t;
}

float FovYFallback( float fovXDeg )
{
	const float t = tanf( fovXDeg * 0.5f * 3.14159265f / 180.0f ) * 0.75f;
	return 2.0f * atanf( t ) * 180.0f / 3.14159265f;
}

int ClampStyle( float v )
{
	if( !Finite( v ))
		return 0;
	int i = (int)v;
	return ( i >= 0 && i <= 2 ) ? i : 0;
}

bool ParseColor( const char *s, int &r, int &g, int &b )
{
	if( !s )
		return false;
	int a = 0, c = 0, d = 0;
	char extra = 0;
	// exactly three integers
	if( sscanf( s, "%d %d %d %c", &a, &c, &d, &extra ) != 3 )
		return false;
	r = a < 0 ? 0 : ( a > 255 ? 255 : a );
	g = c < 0 ? 0 : ( c > 255 ? 255 : c );
	b = d < 0 ? 0 : ( d > 255 ? 255 : d );
	return true;
}

float ClampSetting( float v, float lo, float hi, float fallback )
{
	if( !Finite( v ))
		return fallback;
	return v < lo ? lo : ( v > hi ? hi : v );
}

Settings Sanitize( float style, float size, float thickness, float gap, const char *color, float alpha, float outline, float dot, float dynamic )
{
	Settings st;
	st.style = ClampStyle( style );
	st.size = ClampSetting( size, 1.0f, 40.0f, 5.0f );
	st.thickness = ClampSetting( thickness, 0.5f, 10.0f, 1.0f );
	st.gap = ClampSetting( gap, -4.0f, 20.0f, 0.0f );
	st.dot = ClampSetting( dot, 0.5f, 8.0f, 2.0f );
	st.alpha = ClampSetting( alpha, 25.0f, 255.0f, 130.0f );
	st.outline = Finite( outline ) && outline != 0.0f;
	st.dynamic = !Finite( dynamic ) || dynamic != 0.0f;
	if( !ParseColor( color, st.r, st.g, st.b ))
	{
		st.r = (int)kDefaultColor[0];
		st.g = (int)kDefaultColor[1];
		st.b = (int)kDefaultColor[2];
	}
	return st;
}

Visibility ComputeVisibility( const VisState &s )
{
	if( s.scopeActive )
		return Visibility::Hidden;
	if( !s.crosshairCvar || !s.hudDraw || s.dead || s.intermission || s.observing || s.hudHidden || !s.hasWeapon )
		return Visibility::Hidden;
	if( s.zoomed )
		return s.hasZoomSprite ? Visibility::StockZoom : Visibility::Hidden;
	if( s.hipHidden )
		return Visibility::Hidden;
	return Visibility::Dynamic;
}

bool DetectShot( ShotTracker &t, const LocalAccuracySample &s )
{
	// an invalid or stale sample (idle for a while) keeps the baseline, so the first shot after a pause is still seen
	if( !s.valid )
	{
		return false;
	}

	bool shot = false;
	const bool sameSource = t.init && t.weaponId == s.weaponId && t.predicted == s.predicted;
	if( sameSource )
	{
		if( s.predicted )
		{
			// every counted local shot increments the weapon shot counter (also for Fixed profiles, whose state never changes)
			shot = s.shotCounter != t.counter;
		}
		else if( s.sampleTime != t.sampleTime )
		{
			// a new TFAccuracy message: shots carry lastShotSpread > 0, or (MP5 first shot, spread 0) a higher shot count
			shot = s.lastShotSpread > 0.0f || s.state.shots > t.shots;
		}
	}

	t.init = true;
	t.weaponId = s.weaponId;
	t.predicted = s.predicted;
	t.age = s.state.age;
	t.shots = s.state.shots;
	t.counter = s.shotCounter;
	t.sampleTime = s.sampleTime;
	return shot;
}

}

namespace crosshair_math
{

float CircleSizeFactor( float size )
{
	const float f = ClampSetting( size, 1.0f, 40.0f, kDefaultSize ) / kDefaultSize;
	return f < 0.2f ? 0.2f : ( f > 8.0f ? 8.0f : f );
}

float MinRadiusPx( float dotPx, float thicknessPx, float scale )
{
	const float fixedMin = kMinRadius * scale;
	const float clearOfDot = dotPx * 0.5f + thicknessPx + 2.0f;
	return fixedMin > clearOfDot ? fixedMin : clearOfDot;
}

}

namespace crosshair_math
{

int AlphaLevelIndex( float alphaCur, float baseAlpha )
{
	const float lo = baseAlpha * kDipFloor;
	if( baseAlpha <= lo || !Finite( alphaCur ))
		return kAlphaLevels - 1;
	float f = ( alphaCur - lo ) / ( baseAlpha - lo ) * (float)( kAlphaLevels - 1 );
	int i = (int)( f + 0.5f );
	return i < 0 ? 0 : ( i > kAlphaLevels - 1 ? kAlphaLevels - 1 : i );
}

int AlphaLevelByte( int level, float baseAlpha )
{
	if( level < 0 ) level = 0;
	if( level > kAlphaLevels - 1 ) level = kAlphaLevels - 1;
	const float lo = baseAlpha * kDipFloor;
	float a = lo + ( baseAlpha - lo ) * (float)level / (float)( kAlphaLevels - 1 );
	int b = (int)( a + 0.5f );
	return b < 0 ? 0 : ( b > 255 ? 255 : b );
}

}

namespace crosshair_math
{

float FiniteOr( float v, float fallback ) { return Finite( v ) ? v : fallback; }

tf_accuracy::CrosshairParams SanitizeGapModel( const tf_accuracy::CrosshairParams &g )
{
	const tf_accuracy::CrosshairParams spread = {};
	if( g.gap != tf_accuracy::CrosshairGap::Range )
		return spread;	// Spread, or an unknown enum value
	if( !Finite( g.restRange ) || !Finite( g.shotRange ) || !Finite( g.anchorGap ) || !Finite( g.maxGap ))
		return spread;
	if( g.restRange <= 0.0f || g.shotRange < g.restRange || g.anchorGap <= 0.0f )
		return spread;
	tf_accuracy::CrosshairParams r = g;
	r.maxGap = ClampSetting( g.maxGap, kMaxGap, kRangeGapLimit, kMaxGap );
	if( r.anchorGap > r.maxGap ) r.anchorGap = r.maxGap;
	return r;
}

void RangeGaps( const tf_accuracy::CrosshairParams &g, float coneRatio, float userGap, float &rest, float &fired )
{
	if( !Finite( coneRatio ) || coneRatio < 0.0f || coneRatio > 4.0f )
		coneRatio = 1.0f;
	const float ug = Finite( userGap ) && userGap > 0.0f ? userGap : 0.0f;
	float r = g.anchorGap * coneRatio;
	float f = g.anchorGap * coneRatio * g.shotRange / g.restRange;
	if( r > g.maxGap ) r = g.maxGap;
	if( f > g.maxGap ) f = g.maxGap;
	rest = r + ug;
	fired = f + ug;
}

void StepFrame( FrameState &fs, const FrameIn &in, FrameOut &out )
{
	const Settings &st = in.st;
	float dt = FiniteOr( in.dt, 0.0f );
	dt = dt < 0.0f ? 0.0f : ( dt > 0.25f ? 0.25f : dt );
	float s = FiniteOr( in.scale, 1.0f );
	if( s < 0.1f ) s = 0.1f;
	const float spreadPx = ClampSetting( in.spreadPx, 0.0f, kMaxSpreadPx, 0.0f );
	const float restPx = ClampSetting( in.restPx, 0.0f, kMaxSpreadPx, 0.0f );
	const tf_accuracy::Movement still = { true, false, 0.0f };

	// a state damaged by an earlier bad value never survives
	if( !Finite( fs.shownGap ) || fs.shownGap < 0.0f ) fs.shownGap = 0.0f;
	if( !Finite( fs.shownRadius ) || fs.shownRadius < 0.0f ) fs.shownRadius = 0.0f;
	if( !Finite( fs.fireHold ) || fs.fireHold < 0.0f ) fs.fireHold = 0.0f;

	// line gap (480-line units)
	const float userGap = st.gap > 0.0f ? st.gap : 0.0f;
	const tf_accuracy::CrosshairParams gm = SanitizeGapModel( in.gapModel );
	const bool range = gm.gap == tf_accuracy::CrosshairGap::Range;
	const float gapMax = ( range ? gm.maxGap : kMaxGap ) + userGap;
	float target, restGap, firedGap = 0.0f;
	if( range )
	{
		// P12n: the gap is proportional to cone x distance. For a Fixed profile spreadPx / restPx is exactly TierBase( mv ) / TierBase( stand )
		const float coneRatio = st.dynamic && restPx > 0.0f ? spreadPx / restPx : 1.0f;
		RangeGaps( gm, coneRatio, st.gap, target, firedGap );
		restGap = gm.anchorGap + userGap;
	}
	else
	{
		target = TargetGap( spreadPx / s, in.movement, st.gap, st.dynamic );
		restGap = TargetGap( restPx / s, still, st.gap, false );
	}
	if( target > gapMax ) target = gapMax;
	if( target < 0.0f ) target = 0.0f;
	if( !st.dynamic || target >= fs.shownGap )
		fs.shownGap = target;
	else
		fs.shownGap = target + DecayExcess( fs.shownGap - target, dt );
	if( range && st.dynamic && in.shot && firedGap > fs.shownGap )
		fs.shownGap = firedGap;	// a shot sets the 60 m size; shots never stack
	if( fs.shownGap > gapMax ) fs.shownGap = gapMax;

	// shots: P12l the alpha dip is gone (it faded the crosshair to 60 % exactly while the muzzle flash lit the scene); a shot now
	// holds the outline for kFireHold seconds instead, so the crosshair stays readable on the flash frame
	if( !st.dynamic ) fs.fireHold = 0.0f;
	else if( in.shot ) fs.fireHold = kFireHold;
	out.outline = st.outline || fs.fireHold > 0.0f;
	fs.fireHold -= dt;
	if( fs.fireHold < 0.0f ) fs.fireHold = 0.0f;
	fs.alphaCur = st.alpha;
	out.alpha = fs.alphaCur;
	out.alphaLevel = AlphaLevelIndex( fs.alphaCur, st.alpha );

	// circle radius (pixels)
	const float dotPx = st.dot * s;
	const float thPx = st.thickness * s > 1.0f ? st.thickness * s : 1.0f;
	const float rMin = MinRadiusPx( dotPx, thPx, s * CircleSizeFactor( st.size ));	// P15bg.1: a bigger size shows a bigger circle at rest
	float r = in.hasProfile && !range ? spreadPx + userGap * s : fs.shownGap * s;
	if( r < rMin ) r = rMin;
	const float rMax = gapMax * s;
	if( r > rMax ) r = rMax;
	if( r >= fs.shownRadius || !st.dynamic )
		fs.shownRadius = r;
	else
		fs.shownRadius = r + ( fs.shownRadius - r ) * expf( -dt / 0.04f );
	if( fs.shownRadius > rMax ) fs.shownRadius = rMax;
	out.radius = fs.shownRadius;

	// lines
	out.thicknessPx = (int)( st.thickness * s + 0.5f );
	if( out.thicknessPx < 1 ) out.thicknessPx = 1;
	out.gapPx = (int)( fs.shownGap * s + 0.5f );
	out.len = (int)( LineLength( fs.shownGap, restGap, st.size ) * s + 0.5f );
	if( out.len < 1 ) out.len = 1;
	out.valid = true;
}

bool FrameIsValid( const FrameOut &o, int screenW, int screenH )
{
	if( !o.valid || !Finite( o.radius ) || !Finite( o.alpha ) || o.alpha < 1.0f || o.alpha > 255.0f )
		return false;
	if( o.alphaLevel < 0 || o.alphaLevel >= kAlphaLevels || o.thicknessPx < 1 || o.len < 1 || o.gapPx < 0 || o.radius < 0.0f )
		return false;
	const int halfExtent = o.gapPx + o.len;	// the centred crosshair stays on screen
	return halfExtent < screenW / 2 && halfExtent < screenH / 2 && o.radius < (float)( screenH / 2 );
}

}
