/*
crosshair_selftest.cpp - tf_crosshair_selftest and tf_test_profile console commands (Tactical Force P10b)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case
and a summary line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "crosshair_math.h"
#include "weapons/tf_accuracy.h"
#include "weapons/colt_python.h"
#include "weapons/hk_usp.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

using namespace crosshair_math;

static int g_passed, g_failed;

static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static bool Near( float a, float b, float eps = 0.0001f ) { return fabsf( a - b ) <= eps; }

static const tf_accuracy::Movement STILL = { true, false, 0.0f };
static const tf_accuracy::Movement DUCK = { true, true, 0.0f };
static const tf_accuracy::Movement RUN = { true, false, 300.0f };
static const tf_accuracy::Movement AIR = { false, false, 0.0f };

static void TestMovementFactor( void )
{
	tf_accuracy::Movement airDuck = { false, true, 400.0f }, duckMove = { true, true, 125.5f }, half = { true, false, 125.5f };
	tf_accuracy::Movement fast = { true, false, 400.0f };
	Check( Near( MovementFactor( AIR ), 2.0f ) && Near( MovementFactor( airDuck ), 2.0f ), "MovementFactor airborne x2 (any duck/speed)" );
	Check( Near( MovementFactor( DUCK ), 0.5f ), "MovementFactor ducking still x0.5" );
	Check( Near( MovementFactor( duckMove ), 1.0f + 0.5f * tf_accuracy::SpeedBlend( 125.5f )), "MovementFactor ducking and moving blends from 1" );
	Check( Near( MovementFactor( STILL ), 1.0f ), "MovementFactor still = 1" );
	Check( Near( MovementFactor( half ), 1.25f, 0.001f ), "MovementFactor speed 125.5 = 1.25" );
	Check( Near( MovementFactor( fast ), 1.5f ), "MovementFactor speed 400 = 1.5" );
}

static void TestTargetGap( void )
{
	Check( Near( TargetGap( 0.0f, STILL, 0.0f, true ), 4.0f ), "TargetGap spread 0 still = base gap" );
	Check( Near( TargetGap( 7.0f, STILL, 0.0f, true ), 11.0f ), "TargetGap adds the spread term" );
	Check( Near( TargetGap( 0.0f, STILL, 3.0f, true ), 7.0f ) && Near( TargetGap( 0.0f, STILL, -2.0f, true ), 2.0f ), "TargetGap adds the user gap (negative allowed)" );
	Check( Near( TargetGap( 0.0f, AIR, 0.0f, true ), 8.0f ) && Near( TargetGap( 0.0f, AIR, 0.0f, false ), 4.0f ), "TargetGap dynamic off ignores movement" );
	Check( Near( TargetGap( 500.0f, STILL, 0.0f, true ), 15.0f ) && Near( TargetGap( 500.0f, AIR, 0.0f, true ), 15.0f ), "TargetGap capped at the CS maximum 15" );
	Check( Near( TargetGap( 500.0f, STILL, 3.0f, true ), 18.0f ) && Near( TargetGap( 500.0f, STILL, -2.0f, true ), 13.0f ), "TargetGap user gap is added after the cap (CS order)" );
}

static void TestDecay( void )
{
	float x = 30.0f;
	Check( Near( DecayExcess( x, 0.01f ), x - ( 0.013f * x + 0.1f ), 0.00001f ), "DecayExcess 100 fps step equals the CS step" );
	const float dts[4] = { 1.0f / 30, 1.0f / 60, 1.0f / 144, 1.0f / 1000 };
	float res[4];
	for( int i = 0; i < 4; i++ )
	{
		int n = (int)( 1.0f / dts[i] + 0.5f );
		float e = 30.0f;
		for( int k = 0; k < n; k++ ) e = DecayExcess( e, 1.0f / n );
		res[i] = e;
	}
	bool same = true;
	for( int i = 1; i < 4; i++ ) if( fabsf( res[i] - res[0] ) > 0.0001f ) same = false;
	Check( same, "DecayExcess 1 s at 30/60/144/1000 fps steps agree (1e-4)" );
	Check( DecayExcess( 0.05f, 1.0f ) >= 0.0f && DecayExcess( 0.0f, 0.5f ) == 0.0f && DecayExcess( -3.0f, 0.5f ) == 0.0f, "DecayExcess never below 0" );
}

static void TestLineLength( void )
{
	Check( Near( LineLength( 4.0f, 4.0f, 5.0f ), 5.0f ), "LineLength at rest = size" );
	Check( Near( LineLength( 14.0f, 4.0f, 5.0f ), 10.0f ), "LineLength grows by half the excess" );
	Check( Near( LineLength( 400.0f, 4.0f, 5.0f ), 15.0f ), "LineLength capped at 3 x size" );
	Check( Near( LineLength( 1.0f, 4.0f, 5.0f ), 5.0f ), "LineLength never below size" );
}

static void TestMath( void )
{
	Check( Near( MinRadiusPx( 4.5f, 2.25f, 2.25f ), 11.25f ), "MinRadiusPx default at 1080p = 11.25 px" );
	Check( Near( MinRadiusPx( 4.5f, 2.25f, 1.5f ), 7.5f ), "MinRadiusPx scales with height (720p = 7.5 px)" );
	Check( Near( MinRadiusPx( 18.0f, 22.5f, 2.25f ), 33.5f ) && MinRadiusPx( 18.0f, 22.5f, 2.25f ) > 11.25f, "MinRadiusPx never inside a big dot and ring" );
	Check( Near( SpreadToPixels( 0.0f, 73.74f, 1080 ), 0.0f ), "SpreadToPixels spread 0 -> 0" );
	Check( Near( SpreadToPixels( 0.75f, 73.74f, 1080 ), 540.0f, 0.5f ), "SpreadToPixels 0.75 at fovY 73.74, H 1080 -> 540" );
	Check( Near( SpreadToPixels( 0.1f, 73.74f, 2160 ), 2.0f * SpreadToPixels( 0.1f, 73.74f, 1080 ), 0.01f ), "SpreadToPixels doubling H doubles px" );
	const float t = tanf( 73.74f * 0.5f * 3.14159265f / 180.0f ) * 0.5f;
	const float fovHalf = 2.0f * atanf( t ) * 180.0f / 3.14159265f;
	Check( Near( SpreadToPixels( 0.1f, fovHalf, 1080 ), 2.0f * SpreadToPixels( 0.1f, 73.74f, 1080 ), 0.05f ), "SpreadToPixels halving tan(fovY/2) doubles px (zoom)" );
	Check( Near( FovYFallback( 90.0f ), 73.74f, 0.01f ) && Near( FovYFallback( 40.0f ), 30.54f, 0.01f ), "FovYFallback 90 -> 73.74, 40 -> 30.54 (the design text said 30.51, an arithmetic slip)" );
	const float nanv = nanf( "" );
	Check( ClampStyle( -1 ) == 0 && ClampStyle( 0 ) == 0 && ClampStyle( 1 ) == 1 && ClampStyle( 2 ) == 2 && ClampStyle( 3 ) == 0
		&& ClampStyle( 7 ) == 0 && ClampStyle( 2.6f ) == 2 && ClampStyle( nanv ) == 0, "ClampStyle -1,0,1,2,3,7,2.6,NaN" );
	int r, g, b;
	Check( ParseColor( "50 250 50", r, g, b ) && r == 50 && g == 250 && b == 50, "ParseColor ok" );
	Check( ParseColor( "300 -5 10", r, g, b ) && r == 255 && g == 0 && b == 10, "ParseColor clamps 300 -5 10" );
	Check( !ParseColor( "red", r, g, b ) && !ParseColor( "", r, g, b ) && !ParseColor( "1 2", r, g, b ) && !ParseColor( NULL, r, g, b ) && !ParseColor( "1 2 3 4", r, g, b ), "ParseColor bad strings -> false" );
	const float inf = INFINITY;
	Check( Near( ClampSetting( -1.0f, 0.0f, 10.0f, 5.0f ), 0.0f ) && Near( ClampSetting( 4.0f, 0.0f, 10.0f, 5.0f ), 4.0f ) && Near( ClampSetting( 40.0f, 0.0f, 10.0f, 5.0f ), 10.0f )
		&& Near( ClampSetting( nanv, 0.0f, 10.0f, 5.0f ), 5.0f ) && Near( ClampSetting( inf, 0.0f, 10.0f, 5.0f ), 5.0f ) && Near( ClampSetting( -inf, 0.0f, 10.0f, 5.0f ), 5.0f ), "ClampSetting below, inside, above, NaN, +-inf" );
}

static void TestAlphaBake( void )
{
	Check( AlphaLevelByte( kAlphaLevels - 1, 130.0f ) == 130, "AlphaLevelByte top level = the alpha setting" );
	Check( AlphaLevelByte( 0, 130.0f ) == 78, "AlphaLevelByte bottom level = 0.6 x alpha (78 at 130)" );
	bool mono = true;
	for( int i = 1; i < kAlphaLevels; i++ )
		if( AlphaLevelByte( i, 130.0f ) < AlphaLevelByte( i - 1, 130.0f )) mono = false;
	Check( mono, "AlphaLevelByte is monotone" );
	Check( AlphaLevelByte( -3, 130.0f ) == 78 && AlphaLevelByte( 99, 130.0f ) == 130, "AlphaLevelByte clamps the level" );
	Check( AlphaLevelByte( kAlphaLevels - 1, 255.0f ) == 255 && AlphaLevelByte( 0, 25.0f ) == 15, "AlphaLevelByte at the cvar limits 255 and 25" );
	Check( AlphaLevelIndex( 130.0f, 130.0f ) == kAlphaLevels - 1 && AlphaLevelIndex( 78.0f, 130.0f ) == 0, "AlphaLevelIndex full alpha and the dip floor" );
	Check( AlphaLevelIndex( 104.0f, 130.0f ) > 0 && AlphaLevelIndex( 104.0f, 130.0f ) < kAlphaLevels - 1, "AlphaLevelIndex mid dip is a middle level" );
	Check( AlphaLevelIndex( 10.0f, 130.0f ) == 0 && AlphaLevelIndex( 500.0f, 130.0f ) == kAlphaLevels - 1, "AlphaLevelIndex clamps" );
	bool roundTrip = true;
	for( int i = 0; i < kAlphaLevels; i++ )
		if( AlphaLevelIndex( (float)AlphaLevelByte( i, 130.0f ), 130.0f ) != i ) roundTrip = false;
	Check( roundTrip, "AlphaLevelIndex picks the level whose byte was given" );
	Check( AlphaLevelIndex( nanf( "" ), 130.0f ) == kAlphaLevels - 1 && AlphaLevelIndex( 50.0f, 0.0f ) == kAlphaLevels - 1, "AlphaLevelIndex NaN and zero base are safe" );
}

static void TestSanitize( void )
{
	Settings d = Sanitize( 0, 5, 1, 0, "50 250 50", 200, 0, 2, 1 );
	Check( d.style == 0 && d.r == 50 && d.g == 250 && d.b == 50 && Near( d.alpha, 200.0f ) && !d.outline && d.dynamic, "Sanitize defaults" );
	Settings b = Sanitize( 7, -3, 0, 99, "zzz", 0, 5, 0, 0 );
	Check( b.style == 0 && b.size >= 1.0f && b.thickness >= 0.5f && b.gap <= 20.0f && b.alpha >= 25.0f && b.dot >= 0.5f && b.r == 50 && b.g == 250 && b.b == 50 && b.outline && !b.dynamic,
		"Sanitize bad values (style 7, size -3, thickness 0, gap 99, alpha 0, dot 0, bad colour)" );
	Settings h = Sanitize( 1, 1000, 1000, -100, "1 2 3", 999, 0, 99, 1 );
	Check( Near( h.size, 40.0f ) && Near( h.thickness, 10.0f ) && Near( h.gap, -4.0f ) && Near( h.alpha, 255.0f ) && Near( h.dot, 8.0f ) && h.style == 1, "Sanitize upper clamps" );
	const float nanv = nanf( "" );
	Settings n = Sanitize( nanv, nanv, nanv, nanv, NULL, nanv, nanv, nanv, nanv );
	Check( n.style == 0 && Near( n.size, 5.0f ) && Near( n.alpha, 130.0f ) && n.dynamic && !n.outline, "Sanitize NaN falls back to the defaults" );
}

static void TestVisibility( void )
{
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( ComputeVisibility( ok ) == Visibility::Dynamic, "Visibility normal -> Dynamic" );
	VisState s;
	s = ok; s.crosshairCvar = false; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility crosshair 0 -> Hidden" );
	s = ok; s.hudDraw = false; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility hud_draw 0 -> Hidden" );
	s = ok; s.dead = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility dead -> Hidden" );
	s = ok; s.intermission = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility intermission -> Hidden" );
	s = ok; s.observing = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility observing -> Hidden" );
	s = ok; s.hudHidden = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility HIDEHUD -> Hidden" );
	s = ok; s.hasWeapon = false; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility no weapon -> Hidden" );
	s = ok; s.zoomed = true; s.hasZoomSprite = true; Check( ComputeVisibility( s ) == Visibility::StockZoom, "Visibility zoomed with sprite -> StockZoom" );
	s = ok; s.zoomed = true; s.hasZoomSprite = false; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility zoomed without sprite -> Hidden" );
	s = ok; s.zoomed = true; s.hasZoomSprite = true; s.dead = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility zoomed and dead -> Hidden" );
	// P11o: a sniper weapon shows no dynamic crosshair while not zoomed
	s = ok; s.hipHidden = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility hipHidden and not zoomed -> Hidden" );
	s = ok; s.hipHidden = true; s.zoomed = true; s.hasZoomSprite = false; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility hipHidden and zoomed without a zoom sprite -> Hidden" );
	s = ok; s.hipHidden = false; Check( ComputeVisibility( s ) == Visibility::Dynamic, "Visibility hipHidden false -> Dynamic as before" );
	// P11o (human 2026-11-29): while the scope is shown no stock or dynamic crosshair is drawn, whatever else is set
	s = ok; s.scopeActive = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility scopeActive -> Hidden" );
	s = ok; s.scopeActive = true; s.zoomed = true; s.hasZoomSprite = true; Check( ComputeVisibility( s ) == Visibility::Hidden, "Visibility scopeActive and a zoom sprite -> Hidden (never the stock crosshair)" );
	s = ok; s.scopeActive = false; Check( ComputeVisibility( s ) == Visibility::Dynamic, "Visibility scopeActive false -> Dynamic as before" );
}

static LocalAccuracySample Sample( int weapon, bool predicted, unsigned counter, int shots, double t, float lastSpread )
{
	LocalAccuracySample s;
	memset( &s, 0, sizeof( s ));
	s.valid = true;
	s.weaponId = weapon;
	s.predicted = predicted;
	s.shotCounter = counter;
	s.state.shots = shots;
	s.sampleTime = t;
	s.lastShotSpread = lastSpread;
	s.movement = STILL;
	return s;
}

static void TestDetectShot( void )
{
	ShotTracker t = {};
	Check( !DetectShot( t, Sample( 2, true, 5, 0, 1.0, 0.0f )), "DetectShot first sample -> none" );
	Check( !DetectShot( t, Sample( 2, true, 5, 0, 1.05, 0.0f )), "DetectShot unchanged shot counter, time passing -> none" );
	Check( !DetectShot( t, Sample( 2, true, 5, 0, 1.1, 0.0f )), "DetectShot same age -> none" );
	Check( DetectShot( t, Sample( 2, true, 6, 0, 1.2, 0.0f )), "DetectShot shot counter increased -> shot (works for Fixed profiles)" );
	Check( !DetectShot( t, Sample( 4, true, 0, 0, 1.3, 0.0f )), "DetectShot weapon changed -> none" );
	ShotTracker m = {};
	DetectShot( m, Sample( 4, false, 0, 0, 1.0, 0.0f ));
	Check( DetectShot( m, Sample( 4, false, 0, 3, 2.0, 0.02f )), "DetectShot message with lastShotSpread > 0 -> shot" );
	Check( DetectShot( m, Sample( 4, false, 0, 4, 3.0, 0.0f )), "DetectShot message with shots increased and spread 0 (MP5 first shot) -> shot" );
	Check( !DetectShot( m, Sample( 4, false, 0, 0, 4.0, 0.0f )), "DetectShot reset message (0, 0) -> none" );
	Check( !DetectShot( m, Sample( 4, false, 0, 0, 4.0, 0.02f )), "DetectShot same message again -> none" );
	LocalAccuracySample bad = Sample( 4, true, 0, 0, 5.0, 0.0f );
	bad.valid = false;
	Check( !DetectShot( m, bad ) && m.init, "DetectShot invalid sample keeps the baseline" );
	Check( !DetectShot( m, Sample( 4, true, 0, 0, 6.0, 0.0f )), "DetectShot first predicted sample after the message path -> none" );
	ShotTracker k = {};
	DetectShot( k, Sample( 2, true, 3, 0, 1.0, 0.0f ));
	LocalAccuracySample stale = Sample( 2, true, 3, 0, 2.0, 0.0f );
	stale.valid = false;
	DetectShot( k, stale );
	Check( DetectShot( k, Sample( 2, true, 4, 0, 3.0, 0.0f )), "DetectShot first shot after a stale gap -> shot" );
}

// criterion 21: a profile that is not in the registry goes through the same pure functions, no weapon id needed
static void TestFutureWeapon( void )
{
	static const tf_accuracy::Profile m1911 = {
		tf_accuracy::ProfileKind::Pistol,
		{ 1.3f, 0.225f, 0.08f, 0.1f }, { 1.3f, 0.225f, 0.08f, 0.1f },
		0.55f, 0.92f, 0.3f, 0.3f,
		0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, "M1911" };
	tf_accuracy::State st;
	tf_accuracy::ResetState( m1911, st );
	const float spread = tf_accuracy::NextSpread( m1911, tf_accuracy::FireMode::Primary, st, STILL );
	Check( Near( spread, 0.1f * ( 1.0f - 0.92f ), 0.0002f ), "future weapon: resting spread from its profile alone" );
	const float px = SpreadToPixels( spread, 73.74f, 1080 );
	const float gap = TargetGap( px / 2.25f, STILL, 0.0f, true );
	Check( Near( px, spread * 720.0f, 0.5f ) && Near( gap, 4.0f + px / 2.25f, 0.001f ), "future weapon: lines and circle pixels follow the profile" );
	tf_accuracy::Movement run = RUN;
	Check( TargetGap( SpreadToPixels( tf_accuracy::NextSpread( m1911, tf_accuracy::FireMode::Primary, st, run ), 73.74f, 1080 ) / 2.25f, run, 0.0f, true ) > gap, "future weapon: running widens the gap" );
}

// P11m: the Colt's gaps at rest, 2x and 3x come from its profile (the same NextSpread as the bullet), strictly increase and never clip
static void TestColtPythonGap( void )
{
	const tf_accuracy::Profile *p = tf_accuracy::GetProfile( WEAPON_COLTPYTHON );
	Check( p != NULL, "Colt gap: the Colt has an accuracy profile" );
	if( !p )
		return;
	float gap[3];
	for( int i = 0; i < 3; i++ )
	{
		tf_accuracy::State st;
		tf_accuracy::ResetState( *p, st );
		if( i > 0 )
			tf_accuracy::ConsumeShot( *p, tf_accuracy::FireMode::Primary, st, STILL );	// one shot
		if( i == 1 )
			tf_accuracy::AdvanceAge( st, 0.75f );	// 0.75 s later: 2x. Right after the shot (i == 2): the 3x cap
		const float spread = tf_accuracy::NextSpread( *p, tf_accuracy::FireMode::Primary, st, STILL );
		gap[i] = TargetGap( SpreadToPixels( spread, 73.74f, 1080 ) / 2.25f, STILL, 0.0f, true );
	}
	Check( Near( gap[0], 6.79f, 0.02f ) && Near( gap[1], 9.59f, 0.02f ) && Near( gap[2], 12.38f, 0.02f ), "Colt gap at 1080p: rest 6.79, 2x 9.59, 3x 12.38" );
	Check( gap[0] < gap[1] && gap[1] < gap[2] && gap[2] < 15.0f, "Colt gaps strictly increase and stay below the maximum gap 15" );
}

// P12l regression: the crosshair stays drawn, finite, on screen and opaque while firing, also while running (Semi clicks and a held
// button), for every weapon profile, every style and several resolutions. The simulation is the real accuracy model + StepFrame.
struct FireSim
{
	const tf_accuracy::Profile *p;
	tf_accuracy::State st;
	FrameState fs;
	Settings set;
	int W, H;
	float fov;
	int badFrames, frames, shotFrames, shotFramesWithoutOutline;
	float maxGapPx, minAlpha;
};

static void SimInit( FireSim &s, int weaponId, int style, int W, int H, float alpha, float userGap )
{
	memset( &s, 0, sizeof( s ));
	s.p = tf_accuracy::GetProfile( weaponId );
	if( s.p ) tf_accuracy::ResetState( *s.p, s.st );
	s.set = Sanitize( (float)style, 5.0f, 1.0f, userGap, "50 250 50", alpha, 0.0f, 2.0f, 1.0f );
	s.W = W; s.H = H; s.fov = 73.74f; s.minAlpha = 1000.0f;
}

// one frame: `fire` = a shot this frame; a negative or NaN spreadOverride replaces the model spread (hostile inputs)
static FrameOut SimFrame( FireSim &s, const tf_accuracy::Movement &mv, bool fire, float dt, bool useOverride = false, float spreadOverride = 0.0f )
{
	float spread = 0.0f, rest = 0.0f;
	if( s.p )
	{
		tf_accuracy::State r; tf_accuracy::ResetState( *s.p, r );
		rest = tf_accuracy::NextSpread( *s.p, tf_accuracy::FireMode::Primary, r, STILL );
		tf_accuracy::AdvanceAge( s.st, dt );
		if( fire ) tf_accuracy::ConsumeShot( *s.p, tf_accuracy::FireMode::Primary, s.st, mv );
		spread = tf_accuracy::NextSpread( *s.p, tf_accuracy::FireMode::Primary, s.st, mv );
	}
	if( useOverride ) spread = spreadOverride;
	FrameIn fi;
	fi.st = s.set; fi.hasProfile = s.p != NULL; fi.spreadPx = SpreadToPixels( spread, s.fov, s.H ); fi.restPx = SpreadToPixels( rest, s.fov, s.H );
	fi.movement = mv; fi.shot = fire; fi.dt = dt; fi.scale = (float)s.H / 480.0f;
	FrameOut o;
	StepFrame( s.fs, fi, o );
	s.frames++;
	if( !FrameIsValid( o, s.W, s.H )) s.badFrames++;
	if( fire ) { s.shotFrames++; if( !o.outline ) s.shotFramesWithoutOutline++; }
	if( o.gapPx > s.maxGapPx ) s.maxGapPx = (float)o.gapPx;
	if( o.alpha < s.minAlpha ) s.minAlpha = o.alpha;
	return o;
}

static void TestFiringKeepsCrosshair( void )
{
	const int ids[4] = { WEAPON_HKUSP, WEAPON_COLTPYTHON, WEAPON_AWP, WEAPON_M3 };
	const char *names[4] = { "hkusp", "coltpython", "awp", "m3" };
	const int res[3][2] = { { 1280, 720 }, { 1920, 1200 }, { 3440, 1440 } };
	const float dt = 0.01f;
	for( int w = 0; w < 4; w++ )
	{
		int bad = 0, noOutline = 0, shots = 0, frames = 0, dimmed = 0;
		for( int style = 0; style < 3; style++ )
		for( int r = 0; r < 3; r++ )
		for( int mode = 0; mode < 6; mode++ )	// 0 standing clicks, 1 standing held, 2 running clicks, 3 running held, 4 airborne held, 5 ducking clicks
		{
			FireSim s;
			SimInit( s, ids[w], style, res[r][0], res[r][1], 130.0f, 0.0f );
			const tf_accuracy::Movement mv = ( mode == 2 || mode == 3 ) ? RUN : ( mode == 4 ? AIR : ( mode == 5 ? DUCK : STILL ));
			const bool held = mode == 1 || mode == 3 || mode == 4;
			for( int f = 0; f < 400; f++ )
			{
				const bool fire = held ? ( f % 30 == 0 ) : ( f % 80 == 0 );	// 3.3 shots/s held (a full-auto weapon), 1.25/s clicks
				SimFrame( s, mv, fire, dt );
			}
			bad += s.badFrames; noOutline += s.shotFramesWithoutOutline; shots += s.shotFrames; frames += s.frames;
			if( s.minAlpha < 129.5f ) dimmed++;
		}
		char name[128];
		snprintf( name, sizeof( name ), "firing %s: %d frames, every frame valid (finite, on screen, alpha > 0)", names[w], frames );
		Check( bad == 0 && frames == 3 * 3 * 6 * 400, name );
		snprintf( name, sizeof( name ), "firing %s: no alpha dip (always the full alpha) and the outline on all %d shot frames", names[w], shots );
		Check( dimmed == 0 && noOutline == 0 && shots > 0, name );
	}
}

static void TestMovingAndFiring( void )
{
	// running widens the crosshair, firing widens it more, and it recovers after the player stops (USP: pistol archetype)
	FireSim s;
	SimInit( s, WEAPON_HKUSP, 0, 1920, 1200, 130.0f, 0.0f );
	FrameOut o = SimFrame( s, STILL, false, 0.01f );
	for( int f = 0; f < 50; f++ ) o = SimFrame( s, STILL, false, 0.01f );
	const int stillGap = o.gapPx;
	for( int f = 0; f < 50; f++ ) o = SimFrame( s, RUN, false, 0.01f );
	const int runGap = o.gapPx;
	Check( runGap > stillGap, "moving+firing: running widens the lines (gap)" );
	int peak = 0; bool outlineOnShot = false;
	for( int f = 0; f < 100; f++ )
	{
		const bool fire = f % 30 == 0;
		o = SimFrame( s, RUN, fire, 0.01f );
		if( fire && o.outline ) outlineOnShot = true;
		if( o.gapPx > peak ) peak = o.gapPx;
	}
	Check( peak >= runGap, "moving+firing: running and firing never narrows below running alone" );
	Check( outlineOnShot && s.badFrames == 0, "moving+firing: valid frames, outline on the shot frame" );
	for( int f = 0; f < 400; f++ ) o = SimFrame( s, STILL, false, 0.01f );
	Check( o.gapPx == stillGap && s.badFrames == 0, "moving+firing: the crosshair recovers to its rest size after the player stops" );
	// the circle follows the same rule
	FireSim c;
	SimInit( c, WEAPON_COLTPYTHON, 2, 1920, 1200, 130.0f, 0.0f );
	float rStill = 0.0f, rShot = 0.0f;
	for( int f = 0; f < 50; f++ ) rStill = SimFrame( c, STILL, false, 0.01f ).radius;
	rShot = SimFrame( c, STILL, true, 0.01f ).radius;
	Check( rShot > rStill, "Colt circle: expands on the shot" );
	for( int f = 0; f < 300; f++ ) rStill = SimFrame( c, STILL, false, 0.01f ).radius;
	Check( rStill < rShot && c.badFrames == 0, "Colt circle: recovers after the shot" );
}

static void TestHostileValues( void )
{
	const float nanv = nanf( "" ), infv = HUGE_VALF;
	const float bad[6] = { nanv, infv, -infv, -5.0f, 1.0e30f, 0.0f };
	for( int i = 0; i < 6; i++ )
	{
		FireSim s;
		SimInit( s, WEAPON_M3, i % 3, 1920, 1200, 130.0f, 0.0f );
		for( int f = 0; f < 20; f++ )
			SimFrame( s, RUN, f % 5 == 0, 0.01f, true, bad[i] );
		char name[128];
		snprintf( name, sizeof( name ), "hostile spread %d (NaN / inf / -inf / negative / huge / 0): every frame valid", i );
		Check( s.badFrames == 0, name );
	}
	// hostile dt
	FireSim s;
	SimInit( s, WEAPON_HKUSP, 1, 1920, 1200, 130.0f, 0.0f );
	FrameIn fi; memset( &fi, 0, sizeof( fi ));
	fi.st = s.set; fi.scale = 2.5f; fi.movement = STILL; fi.hasProfile = true; fi.shot = true;
	const float dts[5] = { nanv, infv, -1.0f, 1000.0f, 0.0f };
	bool ok = true;
	for( int i = 0; i < 5; i++ )
	{
		fi.dt = dts[i]; fi.spreadPx = 10.0f;
		FrameOut o; StepFrame( s.fs, fi, o );
		ok = ok && FrameIsValid( o, 1920, 1200 );
	}
	Check( ok, "hostile dt (NaN / inf / negative / huge / 0): every frame valid" );
	// a state damaged by NaN recovers
	s.fs.shownGap = nanv; s.fs.shownRadius = infv; s.fs.fireHold = nanv;
	FrameOut o; fi.dt = 0.01f; StepFrame( s.fs, fi, o );
	Check( FrameIsValid( o, 1920, 1200 ), "a NaN / inf frame state is repaired" );
	// an invalid frame is detected
	FrameOut badO = o; badO.alpha = 0.0f;
	Check( !FrameIsValid( badO, 1920, 1200 ), "FrameIsValid rejects alpha 0" );
	badO = o; badO.gapPx = 5000;
	Check( !FrameIsValid( badO, 1920, 1200 ), "FrameIsValid rejects an off-screen gap" );
	badO = o; badO.radius = nanv;
	Check( !FrameIsValid( badO, 1920, 1200 ), "FrameIsValid rejects a NaN radius" );
	badO = o; badO.alphaLevel = kAlphaLevels;
	Check( !FrameIsValid( badO, 1920, 1200 ), "FrameIsValid rejects an alpha level out of range" );
	badO = o; badO.valid = false;
	Check( !FrameIsValid( badO, 1920, 1200 ), "FrameIsValid rejects an unset frame" );
	// the outline: off at rest (setting off), on for kFireHold after a shot, off again after
	FireSim h;
	SimInit( h, WEAPON_HKUSP, 0, 1920, 1200, 130.0f, 0.0f );
	Check( !SimFrame( h, STILL, false, 0.01f ).outline, "outline off at rest (setting off)" );
	Check( SimFrame( h, STILL, true, 0.01f ).outline && SimFrame( h, STILL, false, 0.01f ).outline, "outline on at the shot and just after" );
	FrameOut late = o;
	for( int f = 0; f < 20; f++ ) late = SimFrame( h, STILL, false, 0.01f );
	Check( !late.outline, "outline off again after the fire hold" );
	// dynamic off: no outline flash
	FireSim d;
	SimInit( d, WEAPON_HKUSP, 0, 1920, 1200, 130.0f, 0.0f );
	d.set.dynamic = false;
	Check( !SimFrame( d, STILL, true, 0.01f ).outline, "dynamic off: a shot does not force the outline" );
}


static void Crosshair_SelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestMovementFactor();
	TestTargetGap();
	TestDecay();
	TestLineLength();
	TestMath();
	TestAlphaBake();
	TestSanitize();
	TestVisibility();
	TestDetectShot();
	TestFutureWeapon();
	TestColtPythonGap();
	TestFiringKeepsCrosshair();
	TestMovingAndFiring();
	TestHostileValues();
	gEngfuncs.Con_Printf( "tf_crosshair_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

// tf_test_profile <targetWeaponId> <sourceWeaponId | clear>: give a weapon id the profile of another one (E14, client only)
static void TestProfile_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 3 )
	{
		gEngfuncs.Con_Printf( "usage: tf_test_profile <targetWeaponId> <sourceWeaponId|clear>\n" );
		return;
	}
	const int target = atoi( gEngfuncs.Cmd_Argv( 1 ));
	const char *src = gEngfuncs.Cmd_Argv( 2 );
	if( !strcmp( src, "clear" ))
	{
		tf_accuracy::DevSetProfileOverride( target, NULL );
		gEngfuncs.Con_Printf( "tf_test_profile: cleared weapon %d\n", target );
		return;
	}
	const tf_accuracy::Profile *p = tf_accuracy::GetProfile( atoi( src ));
	if( !p )
	{
		gEngfuncs.Con_Printf( "tf_test_profile: weapon %s has no profile\n", src );
		return;
	}
	tf_accuracy::DevSetProfileOverride( target, p );
	gEngfuncs.Con_Printf( "tf_test_profile: weapon %d now uses the %s profile\n", target, p->csName );
}

void TF_Crosshair_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_crosshair_selftest", Crosshair_SelfTest_f );
	gEngfuncs.pfnAddCommand( "tf_test_profile", TestProfile_f );
}

#endif // TF_DEV_TESTS
