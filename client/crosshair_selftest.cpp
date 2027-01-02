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
#include "weapons/xm1014.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/tf_occlusion.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "weapons/tf_scope.h"
#include "weapons/scout.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_crosshair_options.h"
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
	tf_accuracy::Movement airDuck = { false, true, 400.0f }, duckMove = { true, true, 74.25f }, half = { true, false, 74.25f };	// half of kRunRef 147.5: ( 74.25 - 1 ) / ( 147.5 - 1 ) = 0.5
	tf_accuracy::Movement fast = { true, false, 400.0f };
	Check( Near( MovementFactor( AIR ), 2.0f ) && Near( MovementFactor( airDuck ), 2.0f ), "MovementFactor airborne x2 (any duck/speed)" );
	Check( Near( MovementFactor( DUCK ), 0.5f ), "MovementFactor ducking still x0.5" );
	Check( Near( MovementFactor( duckMove ), 1.0f + 0.5f * tf_accuracy::SpeedBlend( 74.25f )), "MovementFactor ducking and moving blends from 1" );
	Check( Near( MovementFactor( STILL ), 1.0f ), "MovementFactor still = 1" );
	Check( Near( MovementFactor( half ), 1.25f, 0.001f ), "MovementFactor speed 74.25 = 1.25" );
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
	s.state.sustained = 100.0f;	// P12u: the memset left 0; a fresh weapon is at full sustained accuracy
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

// P12r: the AUG A3 crosshair: shown while not zoomed (marksman rifle row), hidden by the scope overlay, the cone never follows the zoom
static void TestAugCrosshair( void )
{
	const tf_scope::ScopeDef *row = tf_scope::ItemScope( tf_weapon_attach::ItemId::Acog );	// P15de.1: the AUG A3 zooms through its optic
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( row && ComputeVisibility( ok ) == Visibility::Dynamic, "P12r AUG crosshair: not zoomed, overlay off -> the dynamic crosshair" );
	VisState on = ok;
	on.zoomed = true;
	on.scopeActive = true;
	Check( ComputeVisibility( on ) == Visibility::Hidden, "P12r AUG crosshair: scope overlay on -> Hidden (no stock and no dynamic crosshair)" );

	const tf_accuracy::Profile *a = tf_accuracy::GetProfile( WEAPON_AUGA3 );
	Check( a && a->kind == tf_accuracy::ProfileKind::Rifle && a->crosshair.gap == tf_accuracy::CrosshairGap::Spread, "P12r AUG crosshair: a Rifle profile with the Spread gap model" );
	if( !a )
		return;
	LocalAccuracySample s = Sample( WEAPON_AUGA3, true, 0, 0, 1.0, 0.0f );
	s.profile = a;
	tf_accuracy::ResetState( *a, s.state );
	s.movement = STILL;
	s.triggerMode = 2;
	s.zoomed = false;
	const float unzoomed = LocalNextSpread( s, 1.0 );
	s.zoomed = true;
	const float zoomed = LocalNextSpread( s, 1.0 );
	s.triggerMode = 1;
	const float semi = LocalNextSpread( s, 1.0 );
	Check( Near( unzoomed, 0.004f, 1e-5f ) && unzoomed == zoomed && unzoomed == semi, "P12r AUG crosshair: the rest spread is 0.004 zoomed or not, in Full-Auto and in Semi" );
	s.zoomed = false;
	s.movement.onGround = true; s.movement.ducking = false; s.movement.speed2D = 250.0f;
	const float run = LocalNextSpread( s, 1.0 );
	s.zoomed = true;
	Check( run > unzoomed && LocalNextSpread( s, 1.0 ) == run, "P12r AUG crosshair: running widens it, and the zoom still changes nothing" );
}

// P12s: the AR-10 crosshair: none while not zoomed (sniper rifle row), none zoomed (the scope overlay)
static void TestAR10Crosshair( void )
{
	const tf_scope::ScopeDef *row = tf_scope::ScopeFor( WEAPON_AR10, tf_weapon_attach::ItemId::Scope16x );	// P15df.2: the AR-10 has no scope row of its own; with the 16x it shows the same reticle
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( row && ComputeVisibility( ok ) == Visibility::Dynamic, "P12s AR-10 crosshair: not zoomed -> the dynamic crosshair (P15dd.1)" );
	VisState on = ok;
	on.zoomed = true;
	on.scopeActive = true;
	Check( ComputeVisibility( on ) == Visibility::Hidden, "P12s AR-10 crosshair: zoomed with the scope overlay on -> Hidden" );
	const tf_accuracy::Profile *a = tf_accuracy::GetProfile( WEAPON_AR10 );
	Check( a && a->kind == tf_accuracy::ProfileKind::Settle, "P12s AR-10 crosshair: a Settle profile (the AWP kind)" );
}

// P13b: the HK MP7 crosshair: shown while not zoomed (a submachine gun does not hide it), the Spread gap model opens on shots and recovers
static void TestMP7Crosshair( void )
{
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( !tf_scope::GetScope( WEAPON_MP7 ) && ComputeVisibility( ok ) == Visibility::Dynamic, "P13b MP7 crosshair: no scope row, not hidden -> the dynamic crosshair" );
	const tf_accuracy::Profile *a = tf_accuracy::GetProfile( WEAPON_MP7 );
	Check( a && a->kind == tf_accuracy::ProfileKind::Shots && a->crosshair.gap == tf_accuracy::CrosshairGap::Spread, "P13b MP7 crosshair: a Shots profile with the Spread gap model" );
	if( !a )
		return;
	LocalAccuracySample s = Sample( WEAPON_MP7, true, 0, 0, 1.0, 0.0f );
	s.profile = a;
	tf_accuracy::ResetState( *a, s.state );
	s.movement = STILL;
	const float rest = LocalNextSpread( s, 1.0 );
	s.state.shots = 10;
	s.state.age = 0.0f;
	const float firing = LocalNextSpread( s, 1.0 );
	const float recovered = LocalNextSpread( s, 1.0 + 0.4 + 0.0225 * 10.0 + 0.01 );
	Check( Near( rest, 0.0f, 1e-6f ) && Near( firing, 0.0300f, 1e-5f ) && firing > rest, "P13b MP7 crosshair: rest 0, ten shots open it to 0.0300" );
	Check( Near( recovered, 0.0f, 1e-6f ), "P13b MP7 crosshair: after 0.4 s + ten steps with no shot it closes again" );
	s.movement.onGround = true; s.movement.ducking = false; s.movement.speed2D = 250.0f;
	s.state.shots = 10;
	Check( LocalNextSpread( s, 1.0 ) > firing, "P13b MP7 crosshair: running widens it" );
}

// P13c: the FN P90 crosshair: shown while not zoomed, the Spread gap model opens on shots and recovers
static void TestP90Crosshair( void )
{
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( !tf_scope::GetScope( WEAPON_P90 ) && ComputeVisibility( ok ) == Visibility::Dynamic, "P13c P90 crosshair: no scope row, not hidden -> the dynamic crosshair" );
	const tf_accuracy::Profile *a = tf_accuracy::GetProfile( WEAPON_P90 );
	Check( a && a->kind == tf_accuracy::ProfileKind::Rifle && a->crosshair.gap == tf_accuracy::CrosshairGap::Spread, "P13c P90 crosshair: a Rifle profile with the Spread gap model" );
	if( !a )
		return;
	LocalAccuracySample s = Sample( WEAPON_P90, true, 0, 0, 1.0, 0.0f );
	s.profile = a;
	tf_accuracy::ResetState( *a, s.state );
	s.movement = STILL;
	s.triggerMode = 2;
	const float rest = LocalNextSpread( s, 1.0 );
	s.state.shots = 10;
	s.state.age = 0.0f;
	const float firing = LocalNextSpread( s, 1.0 );
	const float recovered = LocalNextSpread( s, 1.0 + 0.4 + 0.0225 * 10.0 + 0.01 );
	Check( Near( rest, 0.009f, 1e-5f ) && Near( firing, 0.045f, 1e-5f ) && firing > rest, "P13c P90 crosshair: rest 0.009, ten shots open it to 0.045" );
	Check( Near( recovered, 0.009f, 1e-5f ), "P13c P90 crosshair: after 0.4 s + ten steps with no shot it closes to the rest value again" );
	s.movement.onGround = true; s.movement.ducking = false; s.movement.speed2D = 250.0f;
	s.state.shots = 10;
	Check( LocalNextSpread( s, 1.0 ) > firing, "P13c P90 crosshair: running widens it" );
}

// P14v: the AK-47 crosshair: shown while not zoomed, the Spread gap model opens on shots (from the CS AK profile) and recovers
static void TestAK47Crosshair( void )
{
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( !tf_scope::GetScope( WEAPON_AK47 ) && ComputeVisibility( ok ) == Visibility::Dynamic, "P14v AK-47 crosshair: no scope row, not hidden -> the dynamic crosshair" );
	const tf_accuracy::Profile *a = tf_accuracy::GetProfile( WEAPON_AK47 );
	Check( a && a->kind == tf_accuracy::ProfileKind::Rifle && a->crosshair.gap == tf_accuracy::CrosshairGap::Spread, "P14v AK-47 crosshair: a Rifle profile with the Spread gap model" );
	if( !a )
		return;
	LocalAccuracySample s = Sample( WEAPON_AK47, true, 0, 0, 1.0, 0.0f );
	s.profile = a;
	tf_accuracy::ResetState( *a, s.state );
	s.movement = STILL;
	s.triggerMode = 2;
	const float rest = LocalNextSpread( s, 1.0 );
	s.state.shots = 3;
	s.state.age = 0.0f;
	const float three = LocalNextSpread( s, 1.0 );
	s.state.shots = 10;
	s.state.age = 0.0f;
	const float firing = LocalNextSpread( s, 1.0 );
	const float recovered = LocalNextSpread( s, 1.0 + 0.4 + 0.0225 * 10.0 + 0.01 );
	Check( Near( rest, 0.0055f, 1e-5f ) && Near( firing, 0.034375f, 1e-5f ) && three > rest && firing > three, "P14v AK-47 crosshair: rest 0.0055 < three shots 0.0133 < ten shots 0.0344 (the gap grows with the counted shots)" );
	Check( Near( recovered, 0.0055f, 1e-5f ), "P14v AK-47 crosshair: after 0.4 s + ten steps with no shot it closes to the rest value again" );
}

// P14w: the MAC-10 crosshair: shown while not zoomed, the Spread gap from the MAC-10 profile; walking does not open it beyond standing (CS has no moving term), the air tier does
static void TestMac10Crosshair( void )
{
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( !tf_scope::GetScope( WEAPON_MAC10 ) && ComputeVisibility( ok ) == Visibility::Dynamic, "P14w MAC-10 crosshair: no scope row, not hidden -> the dynamic crosshair" );
	const tf_accuracy::Profile *a = tf_accuracy::GetProfile( WEAPON_MAC10 );
	Check( a && a->kind == tf_accuracy::ProfileKind::Rifle && a->crosshair.gap == tf_accuracy::CrosshairGap::Spread, "P14w MAC-10 crosshair: a Rifle profile with the Spread gap model" );
	if( !a )
		return;
	LocalAccuracySample s = Sample( WEAPON_MAC10, true, 0, 0, 1.0, 0.0f );
	s.profile = a;
	tf_accuracy::ResetState( *a, s.state );
	s.movement = STILL;
	s.triggerMode = 2;
	const float rest = LocalNextSpread( s, 1.0 );
	s.state.shots = 3;
	s.state.age = 0.0f;
	const float three = LocalNextSpread( s, 1.0 );
	s.state.shots = 10;
	s.state.age = 0.0f;
	const float firing = LocalNextSpread( s, 1.0 );
	s.movement = RUN;
	const float running = LocalNextSpread( s, 1.0 );
	s.movement = AIR;
	const float air = LocalNextSpread( s, 1.0 );
	s.movement = STILL;
	const float recovered = LocalNextSpread( s, 1.0 + 0.4 + 0.0225 * 10.0 + 0.01 );
	Check( Near( rest, 0.0045f, 1e-5f ) && Near( three, 0.02205f, 1e-5f ) && Near( firing, 0.04950f, 1e-5f ) && three > rest && firing > three, "P14w MAC-10 crosshair: rest 0.0045 < three shots 0.0221 < ten shots 0.0495 (the gap grows with the counted shots)" );
	Check( Near( running, firing, 1e-6f ) && air > running, "P14w MAC-10 crosshair: running does not open it beyond standing (CS has no moving term), the air tier does" );
	Check( Near( recovered, 0.0045f, 1e-5f ), "P14w MAC-10 crosshair: after 0.4 s + ten steps with no shot it closes to the rest value again" );
}

// P13d: the Dragunov crosshair: none while not zoomed (sniper rifle row), none zoomed (the scope overlay), a Settle profile
static void TestDragunovCrosshair( void )
{
	const tf_scope::ScopeDef *row = tf_scope::ScopeFor( WEAPON_DRAGUNOV, tf_weapon_attach::ItemId::Scope16x );	// P15df.3: the Dragunov has no scope row of its own
	VisState ok = { true, true, false, false, false, false, true, false, false };
	Check( row && ComputeVisibility( ok ) == Visibility::Dynamic, "P13d Dragunov crosshair: not zoomed -> the dynamic crosshair (P15dd.1)" );
	VisState on = ok;
	on.zoomed = true;
	on.scopeActive = true;
	Check( ComputeVisibility( on ) == Visibility::Hidden, "P13d Dragunov crosshair: zoomed with the scope overlay on -> Hidden" );
	const tf_accuracy::Profile *a = tf_accuracy::GetProfile( WEAPON_DRAGUNOV );
	Check( a && a->kind == tf_accuracy::ProfileKind::Settle, "P13d Dragunov crosshair: a Settle profile (the AWP and AR-10 kind)" );
}

// P12o-B: the FAMAS G2 crosshair (Rifle profile, Spread gap model): the firing mode picks the cone, a burst counts three shots
static void TestFamasCrosshair( void )
{
	const tf_accuracy::Profile *f = tf_accuracy::GetProfile( WEAPON_FAMASG2 );
	Check( f && f->kind == tf_accuracy::ProfileKind::Rifle && f->crosshair.gap == tf_accuracy::CrosshairGap::Spread, "FAMAS crosshair: a Rifle profile with the Spread gap model" );
	if( !f )
		return;
	// the size at rest per mode (LocalNextSpread is what the HUD calls): Full-Auto 0.014, Semi and Burst 0.004
	LocalAccuracySample s = Sample( WEAPON_FAMASG2, true, 0, 0, 1.0, 0.0f );
	s.profile = f;
	tf_accuracy::ResetState( *f, s.state );
	s.movement = STILL;
	s.triggerMode = 2;
	const float fa = LocalNextSpread( s, 1.0 );
	s.triggerMode = 1;
	const float semi = LocalNextSpread( s, 1.0 );
	s.triggerMode = 4;
	const float burst = LocalNextSpread( s, 1.0 );
	Check( Near( fa, 0.014f, 1e-5f ) && Near( semi, 0.004f, 1e-5f ) && Near( burst, 0.004f, 1e-5f ), "FAMAS crosshair: rest spread Full-Auto 0.014, Semi 0.004, Burst 0.004" );
	const float faPx = SpreadToPixels( fa, 73.74f, 1200 ), semiPx = SpreadToPixels( semi, 73.74f, 1200 );
	Check( faPx > semiPx, "FAMAS crosshair: the Full-Auto rest size is larger than the Semi rest size (pixels)" );
	s.triggerMode = 2;
	const float before = LocalNextSpread( s, 1.0 );
	s.triggerMode = 4;
	const float after = LocalNextSpread( s, 1.0 );
	Check( after < before, "FAMAS crosshair: switching Full-Auto -> Burst shrinks the size at once (the next sample)" );
	// the other weapons keep the scope/secondary rule (a non-Rifle profile ignores triggerMode)
	LocalAccuracySample u = Sample( WEAPON_HKUSP, true, 0, 0, 1.0, 0.0f );
	u.profile = tf_accuracy::GetProfile( WEAPON_HKUSP );
	tf_accuracy::ResetState( *u.profile, u.state );
	u.triggerMode = 2;
	const float a = LocalNextSpread( u, 1.0 );
	u.triggerMode = 4;
	Check( Near( a, LocalNextSpread( u, 1.0 ), 1e-7f ), "USP crosshair: the trigger mode does not change a non-Rifle profile" );

	// a burst: round 1 consumes the accuracy, rounds 2 and 3 only count shots; each counted shot is a DetectShot hit
	ShotTracker t = {};
	unsigned counter = 0;
	DetectShot( t, Sample( WEAPON_FAMASG2, true, counter, 1, 1.00, 0.0f ));
	int hits = 0;
	const double times[3] = { 1.05, 1.10, 1.15 };	// within 0.15 s, the same shots count (accuracy unchanged)
	for( int i = 0; i < 3; i++ )
	{
		counter++;
		hits += DetectShot( t, Sample( WEAPON_FAMASG2, true, counter, 1, times[i], 0.004f )) ? 1 : 0;
	}
	Check( hits == 3, "FAMAS burst: three shot-counter increments within 0.15 s with unchanged accuracy -> three DetectShot hits" );

	// a firing sim: Semi and Full-Auto frames stay valid
	for( int mode = 0; mode < 2; mode++ )
	{
		FireSim fs;
		SimInit( fs, WEAPON_FAMASG2, 0, 1920, 1200, 130.0f, 0.0f );
		const tf_accuracy::FireMode fm = mode ? tf_accuracy::FireMode::Secondary : tf_accuracy::FireMode::Primary;
		for( int fr = 0; fr < 400; fr++ )
		{
			const bool fire = fr % 8 == 0;
			tf_accuracy::AdvanceAge( fs.st, 0.01f );
			float spread = fire ? tf_accuracy::ConsumeShot( *fs.p, fm, fs.st, STILL ) : tf_accuracy::NextSpread( *fs.p, fm, fs.st, STILL );
			FrameIn fi;
			fi.st = fs.set; fi.hasProfile = true; fi.spreadPx = SpreadToPixels( spread, fs.fov, fs.H ); fi.restPx = SpreadToPixels( 0.004f, fs.fov, fs.H );
			fi.movement = STILL; fi.shot = fire; fi.dt = 0.01f; fi.scale = (float)fs.H / 480.0f;
			FrameOut o;
			StepFrame( fs.fs, fi, o );
			if( !FrameIsValid( o, fs.W, fs.H )) fs.badFrames++;
		}
		Check( fs.badFrames == 0, mode ? "FAMAS firing (Full-Auto cone): 400 frames, every frame valid" : "FAMAS firing (Semi cone): 400 frames, every frame valid" );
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


// ---------------------------------------------------------------------------------------------------------------------
// P12n: the M3 range model. Rest = the pellet spread at 10 m, a shot opens it to the spread at 60 m (6 x), same movement tiers.

static tf_accuracy::CrosshairParams M3Params( void )
{
	const tf_accuracy::Profile *p = tf_accuracy::GetProfile( WEAPON_M3 );
	return p ? p->crosshair : tf_accuracy::CrosshairParams{};
}

// like SimFrame, but with a gap model
static FrameOut RangeFrame( FireSim &s, const tf_accuracy::Movement &mv, bool fire, float dt, const tf_accuracy::CrosshairParams &gm, float rawSpread = -1.0f, float rawRest = -1.0f )
{
	float spread = 0.0f, rest = 0.0f;
	tf_accuracy::State r; tf_accuracy::ResetState( *s.p, r );
	rest = tf_accuracy::NextSpread( *s.p, tf_accuracy::FireMode::Primary, r, STILL );
	tf_accuracy::AdvanceAge( s.st, dt );
	if( fire ) tf_accuracy::ConsumeShot( *s.p, tf_accuracy::FireMode::Primary, s.st, mv );
	spread = tf_accuracy::NextSpread( *s.p, tf_accuracy::FireMode::Primary, s.st, mv );
	FrameIn fi;
	fi.st = s.set; fi.hasProfile = true;
	fi.spreadPx = rawSpread >= 0.0f ? rawSpread : SpreadToPixels( spread, s.fov, s.H );
	fi.restPx = rawRest >= 0.0f ? rawRest : SpreadToPixels( rest, s.fov, s.H );
	fi.movement = mv; fi.shot = fire; fi.dt = dt; fi.scale = (float)s.H / 480.0f; fi.gapModel = gm;
	FrameOut o;
	StepFrame( s.fs, fi, o );
	s.frames++;
	if( !FrameIsValid( o, s.W, s.H )) s.badFrames++;
	if( fire ) { s.shotFrames++; if( !o.outline ) s.shotFramesWithoutOutline++; }
	if( o.gapPx > s.maxGapPx ) s.maxGapPx = (float)o.gapPx;
	if( o.alpha < s.minAlpha ) s.minAlpha = o.alpha;
	return o;
}

static int Px( float units, float scale ) { return (int)( units * scale + 0.5f ); }

static void TestGapModelSanitize( void )
{
	const tf_accuracy::CrosshairParams m3 = M3Params();
	const float nanv = nanf( "" ), infv = HUGE_VALF;
	tf_accuracy::CrosshairParams o = SanitizeGapModel( m3 );
	Check( o.gap == tf_accuracy::CrosshairGap::Range && Near( o.restRange, m3.restRange, 1e-3f ) && Near( o.shotRange, m3.shotRange, 1e-3f )
		&& Near( o.anchorGap, 4.0f ) && Near( o.maxGap, 48.0f ), "SanitizeGapModel: the M3 parameters pass unchanged" );
	bool allSpread = true;
	for( int f = 0; f < 4; f++ )
	{
		const float bads[2] = { nanv, infv };
		for( int b = 0; b < 2; b++ )
		{
			tf_accuracy::CrosshairParams g = m3;
			( f == 0 ? g.restRange : f == 1 ? g.shotRange : f == 2 ? g.anchorGap : g.maxGap ) = bads[b];
			allSpread = allSpread && SanitizeGapModel( g ).gap == tf_accuracy::CrosshairGap::Spread;
		}
	}
	Check( allSpread, "SanitizeGapModel: NaN or inf in any field falls back to Spread" );
	tf_accuracy::CrosshairParams g = m3;
	g.gap = (tf_accuracy::CrosshairGap)7;
	Check( SanitizeGapModel( g ).gap == tf_accuracy::CrosshairGap::Spread, "SanitizeGapModel: an unknown enum value falls back to Spread" );
	g = m3; g.restRange = 0.0f;
	bool a = SanitizeGapModel( g ).gap == tf_accuracy::CrosshairGap::Spread;
	g = m3; g.restRange = -5.0f;
	a = a && SanitizeGapModel( g ).gap == tf_accuracy::CrosshairGap::Spread;
	Check( a, "SanitizeGapModel: restRange 0 or negative falls back to Spread" );
	g = m3; g.shotRange = m3.restRange * 0.5f;
	Check( SanitizeGapModel( g ).gap == tf_accuracy::CrosshairGap::Spread, "SanitizeGapModel: shotRange < restRange falls back to Spread" );
	g = m3; g.anchorGap = 0.0f;
	Check( SanitizeGapModel( g ).gap == tf_accuracy::CrosshairGap::Spread, "SanitizeGapModel: anchorGap 0 falls back to Spread" );
	const tf_accuracy::CrosshairParams zero = {};
	Check( SanitizeGapModel( zero ).gap == tf_accuracy::CrosshairGap::Spread, "SanitizeGapModel: an all-zero value is Spread" );
	g = m3; g.maxGap = 5.0f;
	const tf_accuracy::CrosshairParams lo = SanitizeGapModel( g );
	g = m3; g.maxGap = 1.0e30f;
	const tf_accuracy::CrosshairParams hi = SanitizeGapModel( g );
	Check( Near( lo.maxGap, kMaxGap ) && Near( hi.maxGap, kRangeGapLimit ) && Near( lo.anchorGap, 4.0f ), "SanitizeGapModel: maxGap 5 -> 15 and 1e30 -> 60" );
	g = m3; g.maxGap = 15.0f; g.anchorGap = 30.0f;
	Check( Near( SanitizeGapModel( g ).anchorGap, 15.0f ), "SanitizeGapModel: anchorGap is clamped to maxGap" );
}

static void TestRangeGaps( void )
{
	const tf_accuracy::CrosshairParams m3 = M3Params();
	float r = 0.0f, f = 0.0f;
	const float ratios[4] = { 1.0f, 0.5f, 1.5f, 2.0f }, wantRest[4] = { 4.0f, 2.0f, 6.0f, 8.0f }, wantFired[4] = { 24.0f, 12.0f, 36.0f, 48.0f };
	bool ok = true, six = true;
	for( int i = 0; i < 4; i++ )
	{
		RangeGaps( m3, ratios[i], 0.0f, r, f );
		ok = ok && Near( r, wantRest[i], 1e-3f ) && Near( f, wantFired[i], 1e-3f );
		six = six && Near( f / r, 6.0f, 1e-4f );
	}
	Check( ok, "RangeGaps: ratios 1 / 0.5 / 1.5 / 2 -> rest 4 / 2 / 6 / 8, fired 24 / 12 / 36 / 48" );
	Check( six, "RangeGaps: fired / rest = 6 (60 m / 10 m) in every state below the cap" );
	RangeGaps( m3, 3.0f, 0.0f, r, f );
	Check( Near( r, 12.0f, 1e-3f ) && Near( f, 48.0f, 1e-3f ), "RangeGaps: a ratio of 3 caps the fired gap at 48 (rest 12)" );
	const float nanv = nanf( "" );
	bool bad = true;
	const float badRatios[4] = { nanv, -1.0f, 9.0f, HUGE_VALF };
	for( int i = 0; i < 4; i++ )
	{
		RangeGaps( m3, badRatios[i], 0.0f, r, f );
		bad = bad && Near( r, 4.0f, 1e-3f ) && Near( f, 24.0f, 1e-3f );
	}
	Check( bad, "RangeGaps: a NaN, negative, inf or > 4 ratio is treated as 1" );
	RangeGaps( m3, 1.0f, 3.0f, r, f );
	Check( Near( r, 7.0f, 1e-3f ) && Near( f, 27.0f, 1e-3f ), "RangeGaps: user gap 3 -> 7 / 27 (added after the cap)" );
	RangeGaps( m3, 2.0f, 3.0f, r, f );
	Check( Near( f, 51.0f, 1e-3f ), "RangeGaps: the user gap is added after the 48 cap" );
	RangeGaps( m3, 1.0f, nanv, r, f );
	Check( Near( r, 4.0f, 1e-3f ), "RangeGaps: a NaN user gap counts as 0" );
}

struct RangeCase { const char *name; const tf_accuracy::Movement *mv; float restU, firedU; };

static void TestStepFrameRange( void )
{
	const tf_accuracy::CrosshairParams gm = M3Params();
	const tf_accuracy::Movement WALK = { true, false, 125.0f };
	const float walkRatio = tf_accuracy::TierBase( *tf_accuracy::GetProfile( WEAPON_M3 ), tf_accuracy::FireMode::Primary, WALK )
		/ tf_accuracy::TierBase( *tf_accuracy::GetProfile( WEAPON_M3 ), tf_accuracy::FireMode::Primary, STILL );
	const RangeCase cases[5] = {
		{ "standing", &STILL, 4.0f, 24.0f }, { "ducking", &DUCK, 2.0f, 12.0f }, { "running", &RUN, 6.0f, 36.0f },
		{ "walking 125", &WALK, 4.0f * walkRatio, 24.0f * walkRatio }, { "airborne", &AIR, 8.0f, 48.0f } };
	const int res[2][2] = { { 1920, 1200 }, { 960, 540 } };
	for( int r = 0; r < 2; r++ )
	for( int c = 0; c < 5; c++ )
	{
		const float s = (float)res[r][1] / 480.0f;
		FireSim sim;
		SimInit( sim, WEAPON_M3, 0, res[r][0], res[r][1], 130.0f, 0.0f );
		FrameOut o;
		for( int f = 0; f < 60; f++ ) o = RangeFrame( sim, *cases[c].mv, false, 0.01f, gm );
		const int rest = o.gapPx;
		o = RangeFrame( sim, *cases[c].mv, true, 0.01f, gm );
		const int fired = o.gapPx;
		char name[160];
		snprintf( name, sizeof( name ), "range %s %dx%d: rest = 10 m size %d px, fired = 60 m size %d px", cases[c].name, res[r][0], res[r][1], Px( cases[c].restU, s ), Px( cases[c].firedU, s ) );
		Check( rest == Px( cases[c].restU, s ) && fired == Px( cases[c].firedU, s ) && sim.badFrames == 0, name );
		// the world-space ratio 60 m / 10 m = 6 (within pixel rounding)
		snprintf( name, sizeof( name ), "range %s %dx%d: fired gap / rest gap = 6 (+-1 px rounding)", cases[c].name, res[r][0], res[r][1] );
		Check( fabsf( (float)fired - 6.0f * (float)rest ) <= 3.0f + 0.5f * 6.0f && fired > 5 * rest - 4, name );
	}
	// default 1920x1200, standing: the published numbers
	{
		FireSim sim;
		SimInit( sim, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f );
		FrameOut o;
		for( int f = 0; f < 60; f++ ) o = RangeFrame( sim, STILL, false, 0.01f, gm );
		const int len0 = o.len;
		o = RangeFrame( sim, STILL, true, 0.01f, gm );
		Check( len0 == 13 && o.len == 38 && o.gapPx == 60, "range standing 1200p: gap 10 -> 60 px, lines 13 -> 38 px" );
		// strict shrink after the shot, 13 px at 0.875 s, rest by 1.0 s
		int prev = o.gapPx, up = 0, at875 = 0, atRest = -1;
		for( int f = 1; f <= 120; f++ )
		{
			o = RangeFrame( sim, STILL, false, 0.01f, gm );
			if( o.gapPx > prev ) up++;
			prev = o.gapPx;
			if( f == 87 ) at875 = o.gapPx;
			if( atRest < 0 && o.gapPx <= 10 ) atRest = f;
		}
		Check( up == 0 && o.gapPx == 10, "range standing: the gap only shrinks after the shot and ends at the 10 m size" );
		Check( at875 >= 12 && at875 <= 14, "range standing: about 13 px at 0.875 s (the next pump)" );
		Check( atRest > 0 && atRest <= 100, "range standing: back at the 10 m size by 1.0 s" );
	}
	// airborne recovery by 1.4 s
	{
		FireSim sim;
		SimInit( sim, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f );
		FrameOut o;
		for( int f = 0; f < 60; f++ ) o = RangeFrame( sim, AIR, false, 0.01f, gm );
		RangeFrame( sim, AIR, true, 0.01f, gm );
		for( int f = 0; f < 140; f++ ) o = RangeFrame( sim, AIR, false, 0.01f, gm );
		Check( o.gapPx == 20, "range airborne: back at the 20 px rest size by 1.4 s" );
	}
	// eight shots at the pump cycle: nothing stacks
	{
		FireSim sim;
		SimInit( sim, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f );
		FrameOut o;
		for( int f = 0; f < 60; f++ ) o = RangeFrame( sim, STILL, false, 0.01f, gm );
		bool same = true;
		for( int k = 0; k < 8; k++ )
		{
			o = RangeFrame( sim, STILL, true, 0.01f, gm );
			same = same && o.gapPx == 60;
			for( int f = 0; f < 87; f++ ) RangeFrame( sim, STILL, false, 0.01f, gm );
		}
		Check( same, "range: eight shots at the pump cycle all peak at 60 px (shots never stack)" );
		RangeFrame( sim, STILL, true, 0.01f, gm );
		o = RangeFrame( sim, STILL, true, 0.01f, gm );
		Check( o.gapPx == 60, "range: two shots one frame apart still give 60 px" );
	}
	// jump during recovery snaps up; landing decays
	{
		FireSim sim;
		SimInit( sim, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f );
		FrameOut o;
		for( int f = 0; f < 60; f++ ) o = RangeFrame( sim, STILL, false, 0.01f, gm );
		RangeFrame( sim, STILL, true, 0.01f, gm );
		for( int f = 0; f < 150; f++ ) o = RangeFrame( sim, STILL, false, 0.01f, gm );
		o = RangeFrame( sim, AIR, false, 0.01f, gm );
		const int up = o.gapPx;
		for( int f = 0; f < 200; f++ ) o = RangeFrame( sim, STILL, false, 0.01f, gm );
		Check( up == 20 && o.gapPx == 10, "range: a jump snaps the rest gap up to 20 px, landing decays it back to 10" );
	}
	// dynamic off: constant 10 px, no shot effect, no forced outline
	{
		FireSim sim;
		SimInit( sim, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f );
		sim.set.dynamic = false;
		FrameOut a = RangeFrame( sim, RUN, false, 0.01f, gm );
		FrameOut b = RangeFrame( sim, RUN, true, 0.01f, gm );
		Check( a.gapPx == 10 && b.gapPx == 10 && !b.outline, "range dynamic off: constant 10 px, no shot effect, no forced outline" );
	}
	// gap 3 standing: 7 -> 27 units = 18 -> 68 px
	{
		FireSim sim;
		SimInit( sim, WEAPON_M3, 0, 1920, 1200, 130.0f, 3.0f );
		FrameOut o;
		for( int f = 0; f < 60; f++ ) o = RangeFrame( sim, STILL, false, 0.01f, gm );
		const int rest = o.gapPx;
		o = RangeFrame( sim, STILL, true, 0.01f, gm );
		Check( rest == 18 && o.gapPx == 68, "range tf_crosshair_gap 3 standing: 18 -> 68 px" );
	}
	// circle: 12.5 -> 60 px and recovers, never below MinRadiusPx
	{
		FireSim sim;
		SimInit( sim, WEAPON_M3, 2, 1920, 1200, 130.0f, 0.0f );
		FrameOut o;
		for( int f = 0; f < 60; f++ ) o = RangeFrame( sim, STILL, false, 0.01f, gm );
		const float rRest = o.radius;
		o = RangeFrame( sim, STILL, true, 0.01f, gm );
		const float rFired = o.radius;
		float rMinSeen = rFired;
		for( int f = 0; f < 200; f++ ) { o = RangeFrame( sim, STILL, false, 0.01f, gm ); if( o.radius < rMinSeen ) rMinSeen = o.radius; }
		const float floorPx = MinRadiusPx( sim.set.dot * 2.5f, sim.set.thickness * 2.5f > 1.0f ? sim.set.thickness * 2.5f : 1.0f, 2.5f );
		Check( Near( rRest, floorPx, 0.01f ) && Near( rFired, 60.0f, 0.01f ) && rMinSeen >= floorPx - 0.001f && Near( o.radius, floorPx, 0.05f ),
			"range circle style: radius 12.5 -> 60 px on the shot, recovers, never below the floor" );
	}
	// worst case: user gap 20, size 40, airborne fired
	{
		bool valid = true;
		const int wr[2][2] = { { 640, 480 }, { 1280, 720 } };
		for( int i = 0; i < 2; i++ )
		for( int style = 0; style < 3; style++ )
		{
			FireSim sim;
			SimInit( sim, WEAPON_M3, style, wr[i][0], wr[i][1], 130.0f, 20.0f );
			sim.set.size = 40.0f;
			for( int f = 0; f < 30; f++ ) RangeFrame( sim, AIR, f == 10 || f == 11, 0.01f, gm );
			valid = valid && sim.badFrames == 0;
		}
		Check( valid, "range worst case (user gap 20, size 40, airborne, shot) is valid at 640x480 and 1280x720, all styles" );
	}
}

static bool SameOut( const FrameOut &a, const FrameOut &b )
{
	return a.gapPx == b.gapPx && a.len == b.len && a.thicknessPx == b.thicknessPx && a.radius == b.radius && a.alpha == b.alpha
		&& a.alphaLevel == b.alphaLevel && a.outline == b.outline && a.valid == b.valid;
}

static void TestSpreadModelUnchanged( void )
{
	const int ids[3] = { WEAPON_HKUSP, WEAPON_COLTPYTHON, WEAPON_AWP };
	const tf_accuracy::Movement *mvs[4] = { &STILL, &RUN, &AIR, &DUCK };
	const tf_accuracy::CrosshairParams none = {}, explicitSpread = { tf_accuracy::CrosshairGap::Spread, 0.0f, 0.0f, 0.0f, 0.0f };
	tf_accuracy::CrosshairParams withM3Values = M3Params();
	withM3Values.gap = tf_accuracy::CrosshairGap::Spread;
	int mismatches = 0, frames = 0;
	for( int w = 0; w < 3; w++ )
	for( int m = 0; m < 4; m++ )
	for( int shots = 0; shots < 2; shots++ )
	{
		FireSim a, b, c;
		SimInit( a, ids[w], 1, 1920, 1200, 130.0f, 0.0f ); SimInit( b, ids[w], 1, 1920, 1200, 130.0f, 0.0f ); SimInit( c, ids[w], 1, 1920, 1200, 130.0f, 0.0f );
		for( int f = 0; f < 200; f++ )
		{
			const bool fire = shots && f % 40 == 0;
			const FrameOut oa = RangeFrame( a, *mvs[m], fire, 0.01f, none ), ob = RangeFrame( b, *mvs[m], fire, 0.01f, explicitSpread ), oc = RangeFrame( c, *mvs[m], fire, 0.01f, withM3Values );
			frames++;
			if( !SameOut( oa, ob ) || !SameOut( oa, oc )) mismatches++;
		}
	}
	char name[128];
	snprintf( name, sizeof( name ), "Spread model: USP / Colt / AWP output identical with any gapModel parameters (%d frames)", frames );
	Check( mismatches == 0 && frames == 3 * 4 * 2 * 200, name );
	// and identical to the pre-P12n path (SimFrame never sets gapModel)
	FireSim p, q;
	SimInit( p, WEAPON_HKUSP, 1, 1920, 1200, 130.0f, 0.0f ); SimInit( q, WEAPON_HKUSP, 1, 1920, 1200, 130.0f, 0.0f );
	int diff = 0;
	for( int f = 0; f < 200; f++ )
		if( !SameOut( SimFrame( p, RUN, f % 40 == 0, 0.01f ), RangeFrame( q, RUN, f % 40 == 0, 0.01f, none ))) diff++;
	Check( diff == 0, "Spread model: the default FrameIn gives the same frames as before P12n" );
}

static void TestFiringM3Range( void )
{
	const tf_accuracy::CrosshairParams gm = M3Params();
	const int res[3][2] = { { 1280, 720 }, { 1920, 1200 }, { 3440, 1440 } };
	int bad = 0, noOutline = 0, shots = 0, frames = 0, dimmed = 0, notWider = 0;
	for( int style = 0; style < 3; style++ )
	for( int r = 0; r < 3; r++ )
	for( int mode = 0; mode < 6; mode++ )
	{
		FireSim s;
		SimInit( s, WEAPON_M3, style, res[r][0], res[r][1], 130.0f, 0.0f );
		const tf_accuracy::Movement mv = ( mode == 2 || mode == 3 ) ? RUN : ( mode == 4 ? AIR : ( mode == 5 ? DUCK : STILL ));
		const bool held = mode == 1 || mode == 3 || mode == 4;
		float rest = 0.0f;
		for( int f = 0; f < 60; f++ ) rest = (float)RangeFrame( s, mv, false, 0.01f, gm ).gapPx;
		s.maxGapPx = 0.0f;
		for( int f = 0; f < 400; f++ )
			RangeFrame( s, mv, held ? ( f % 30 == 0 ) : ( f % 80 == 0 ), 0.01f, gm );
		if( !( s.maxGapPx > rest )) notWider++;
		bad += s.badFrames; noOutline += s.shotFramesWithoutOutline; shots += s.shotFrames; frames += s.frames;
		if( s.minAlpha < 129.5f ) dimmed++;
	}
	Check( bad == 0 && frames == 3 * 3 * 6 * 460, "firing m3 (range model): every frame valid" );
	Check( dimmed == 0 && noOutline == 0 && shots > 0, "firing m3 (range model): no alpha dip and the outline on every shot frame" );
	Check( notWider == 0, "firing m3 (range model): in every mode the largest gap is greater than the rest gap" );
}

static void TestHostileRange( void )
{
	const tf_accuracy::CrosshairParams gm = M3Params();
	const float nanv = nanf( "" ), infv = HUGE_VALF;
	const float vals[6] = { nanv, infv, -infv, -5.0f, 1.0e30f, 0.0f };
	int bad = 0;
	for( int i = 0; i < 6; i++ )
	for( int j = 0; j < 6; j++ )
	{
		FireSim s;
		SimInit( s, WEAPON_M3, i % 3, 1920, 1200, 130.0f, 0.0f );
		for( int f = 0; f < 20; f++ )
			RangeFrame( s, RUN, f % 5 == 0, 0.01f, gm, vals[i], vals[j] );
		bad += s.badFrames;
	}
	Check( bad == 0, "hostile spread and rest spread (NaN / inf / negative / huge / 0) with the Range model: every frame valid" );
	// hostile dt
	FireSim s;
	SimInit( s, WEAPON_M3, 1, 1920, 1200, 130.0f, 0.0f );
	const float dts[5] = { nanv, infv, -1.0f, 1000.0f, 0.0f };
	bool ok = true;
	for( int i = 0; i < 5; i++ )
	{
		FrameIn fi; memset( &fi, 0, sizeof( fi ));
		fi.st = s.set; fi.scale = 2.5f; fi.movement = RUN; fi.hasProfile = true; fi.shot = true; fi.spreadPx = 80.0f; fi.restPx = 54.0f; fi.gapModel = gm; fi.dt = dts[i];
		FrameOut o; StepFrame( s.fs, fi, o );
		ok = ok && FrameIsValid( o, 1920, 1200 );
	}
	Check( ok, "hostile dt with the Range model: every frame valid" );
	// hostile gap model itself
	tf_accuracy::CrosshairParams g = gm; g.restRange = nanv;
	FrameIn fi; memset( &fi, 0, sizeof( fi ));
	fi.st = s.set; fi.scale = 2.5f; fi.movement = STILL; fi.hasProfile = true; fi.shot = true; fi.spreadPx = 54.0f; fi.restPx = 54.0f; fi.gapModel = g; fi.dt = 0.01f;
	FrameOut o; StepFrame( s.fs, fi, o );
	Check( FrameIsValid( o, 1920, 1200 ), "a NaN gap model falls back to Spread and the frame is valid" );
}

// P14l: the XM1014 uses the M3 range rule (rest = pellet spread at 10 m, a shot opens it to the spread at 60 m) with its own cone 0.0725
static void TestXM1014Crosshair( void )
{
	const tf_accuracy::Profile *p = tf_accuracy::GetProfile( WEAPON_XM1014 );
	const tf_accuracy::CrosshairParams g = p ? p->crosshair : tf_accuracy::CrosshairParams{};
	Check( p && g.gap == tf_accuracy::CrosshairGap::Range && Near( g.restRange, 10.0f * 39.37f, 1e-3f ) && Near( g.shotRange, 60.0f * 39.37f, 1e-3f )
		&& Near( g.anchorGap, 4.0f ) && Near( g.maxGap, 48.0f ), "XM1014 crosshair: the Range rule with rest 10 m, shot 60 m, anchor 4, max 48" );
	const tf_accuracy::CrosshairParams o = SanitizeGapModel( g );
	Check( o.gap == tf_accuracy::CrosshairGap::Range && Near( o.restRange, g.restRange, 1e-3f ) && Near( o.shotRange, g.shotRange, 1e-3f ), "SanitizeGapModel: the XM1014 parameters pass unchanged" );
	FireSim sim;
	SimInit( sim, WEAPON_XM1014, 0, 1920, 1200, 130.0f, 0.0f );
	Check( sim.p && sim.p == p && Near( tf_accuracy::TierBase( *p, tf_accuracy::FireMode::Primary, STILL ), 0.0725f, 1e-6f ), "XM1014 crosshair: the simulation uses the XM1014 profile, cone 0.0725 standing" );
}

// P14m: the Glock 18 uses the pistol rule (a Spread gap model, as the USP), not the Range rule of the shotguns
static void TestGlock18Crosshair( void )
{
	const tf_accuracy::Profile *p = tf_accuracy::GetProfile( WEAPON_GLOCK18 ), *u = tf_accuracy::GetProfile( WEAPON_HKUSP );
	Check( p && u && p->kind == tf_accuracy::ProfileKind::Pistol && p->crosshair.gap == u->crosshair.gap && p->crosshair.gap != tf_accuracy::CrosshairGap::Range, "Glock 18 crosshair: the pistol rule (the USP gap model, not Range)" );
	FireSim sim;
	SimInit( sim, WEAPON_GLOCK18, 0, 1920, 1200, 130.0f, 0.0f );
	Check( sim.p && sim.p == p && Near( tf_accuracy::TierBase( *p, tf_accuracy::FireMode::Primary, STILL ), 0.1f, 1e-6f ), "Glock 18 crosshair: the simulation uses the Glock profile, base 0.1 standing" );
}

// P15bg.1: the Customize screen's crosshair choices (game_shared/tf_crosshair_options) write only values the HUD keeps as they are, the defaults
// are the rows the menu shows first, the read-back finds every row and "Custom" for a hand-set value, and the size changes what is drawn
static void TestCustomizeOptions( void )
{
	namespace xo = tf_crosshair_options;
	bool typesOk = xo::TypeCount() == 3;
	for( int i = 0; i < xo::TypeCount(); i++ )
		typesOk = typesOk && ClampStyle( (float)xo::TypeAt( i ).style ) == xo::TypeAt( i ).style && xo::TypeIndexForStyle( (float)xo::TypeAt( i ).style ) == i;
	Check( typesOk && xo::TypeAt( 0 ).style == 0 && xo::TypeAt( 1 ).style == 1 && xo::TypeAt( 2 ).style == 2, "customize: types Cross 0, Cross with dot 1, Circle 2, read back" );
	Check( xo::TypeIndexForStyle( 5.0f ) == -1 && xo::TypeIndexForStyle( 0.5f ) == -1 && xo::TypeIndexForStyle( NAN ) == -1, "customize: a hand-set style reads back as Custom" );

	bool colorsOk = xo::ColorCount() >= 6;
	for( int i = 0; i < xo::ColorCount(); i++ )
	{
		char buf[32];
		int r = -1, g = -1, b = -1;
		colorsOk = colorsOk && xo::ColorString( i, buf, sizeof( buf )) && ParseColor( buf, r, g, b ) && r == xo::ColorAt( i ).r && g == xo::ColorAt( i ).g && b == xo::ColorAt( i ).b
			&& xo::ColorIndexFor( buf ) == i;
		for( int j = 0; j < i; j++ )
			colorsOk = colorsOk && strcmp( xo::ColorAt( j ).label, xo::ColorAt( i ).label ) != 0;
	}
	Check( colorsOk, "customize: every colour row parses as the HUD parses it and reads back" );
	char small[4];
	Check( xo::ColorIndexFor( "1 2 3" ) == -1 && xo::ColorIndexFor( "garbage" ) == -1 && xo::ColorIndexFor( NULL ) == -1 && !xo::ColorString( 0, small, sizeof( small )),
		"customize: a hand-set colour reads back as Custom; a short buffer is refused" );

	bool sizesOk = xo::SizeCount() >= 3;
	for( int i = 0; i < xo::SizeCount(); i++ )
	{
		const xo::SizeRow &z = xo::SizeAt( i );
		const Settings st = Sanitize( 0.0f, z.size, z.thickness, 0.0f, "50 250 50", 130.0f, 0.0f, z.dot, 1.0f );
		sizesOk = sizesOk && Near( st.size, z.size ) && Near( st.thickness, z.thickness ) && Near( st.dot, z.dot ) && xo::SizeIndexFor( z.size, z.thickness, z.dot ) == i;
		if( i > 0 )
			sizesOk = sizesOk && z.size > xo::SizeAt( i - 1 ).size && z.thickness >= xo::SizeAt( i - 1 ).thickness && z.dot > xo::SizeAt( i - 1 ).dot;
	}
	Check( sizesOk, "customize: every size row is kept by Sanitize, reads back, and grows from row to row" );
	Check( xo::SizeIndexFor( 5.0f, 1.0f, 2.5f ) == -1 && xo::SizeIndexFor( NAN, 1.0f, 2.0f ) == -1, "customize: a hand-set size reads back as Custom" );

	// the defaults: the rows the menu shows on a fresh install are the client cvar defaults (style 0, "50 250 50", size 5, thickness 1, dot 2)
	char def[32];
	xo::ColorString( xo::DefaultColor(), def, sizeof( def ));
	const xo::SizeRow &dz = xo::SizeAt( xo::DefaultSize());
	Check( xo::TypeAt( xo::DefaultType()).style == 0 && !strcmp( def, "50 250 50" ) && Near( dz.size, kDefaultSize ) && Near( dz.thickness, 1.0f ) && Near( dz.dot, 2.0f ),
		"customize: the default rows equal the client cvar defaults" );

	// the circle: the default size keeps the old floor; a bigger size shows a bigger circle at rest, a smaller one a smaller circle
	Check( Near( CircleSizeFactor( kDefaultSize ), 1.0f ) && Near( CircleSizeFactor( NAN ), 1.0f ) && Near( CircleSizeFactor( 40.0f ), 8.0f ) && Near( CircleSizeFactor( 1.0f ), 0.2f ),
		"customize: CircleSizeFactor 1 at the default, 0.2 .. 8" );
	float prevR = 0.0f, prevLen = 0.0f;
	bool grows = true, valid = true;
	const int res[2][2] = { { 640, 480 }, { 1600, 900 } };
	for( int i = 0; i < xo::SizeCount(); i++ )
	{
		const xo::SizeRow &z = xo::SizeAt( i );
		for( int t = 0; t < xo::TypeCount(); t++ )
		for( int r = 0; r < 2; r++ )
		{
			FireSim sim;
			SimInit( sim, r == 1 ? 0 : WEAPON_HKUSP, xo::TypeAt( t ).style, res[r][0], res[r][1], 130.0f, 0.0f );	// 1600x900: no profile, so the rest circle is the floor
			sim.set = Sanitize( (float)xo::TypeAt( t ).style, z.size, z.thickness, 0.0f, "50 250 50", 130.0f, 0.0f, z.dot, 1.0f );
			FrameOut o = {};
			for( int f = 0; f < 60; f++ ) o = SimFrame( sim, STILL, f == 20, 0.01f );
			valid = valid && sim.badFrames == 0;
			if( t == 2 && r == 1 )
			{
				for( int f = 0; f < 200; f++ ) o = SimFrame( sim, STILL, false, 0.01f );
				grows = grows && o.radius > prevR && ( i != xo::DefaultSize() || Near( o.radius, MinRadiusPx( 2.0f * 1.875f, 1.875f, 1.875f ), 0.05f ));
				prevR = o.radius;
			}
			if( t == 0 && r == 1 )
			{
				for( int f = 0; f < 200; f++ ) o = SimFrame( sim, STILL, false, 0.01f );
				grows = grows && (float)o.len > prevLen;
				prevLen = (float)o.len;
			}
		}
	}
	Check( grows, "customize: at rest the circle and the cross lines grow with every size row (Medium keeps the old circle floor)" );
	Check( valid, "customize: every type x size frame is valid at 640x480 and 1600x900, firing included" );
}

// P15dd.1: every gun shows the dynamic crosshair while not zoomed (snipers too); the reticle replaces it zoomed; the shield and the C4 show none
static void TestEveryGunHipCrosshair( void )
{
	namespace R = tf_weapon_registry;
	bool all = true, observing = true;
	for( int i = 0; i < R::Count(); i++ )
	{
		const R::WeaponEntry &e = R::At( i );
		VisState vs = { true, true, false, false, false, false, !R::HidesCrosshair( e.weaponClass ), false, false };	// as UpdateStock builds it
		const bool none = e.weaponClass == R::WeaponClass::Equipment || e.weaponClass == R::WeaponClass::Shield;
		all = all && ComputeVisibility( vs ) == ( none ? Visibility::Hidden : Visibility::Dynamic );
		vs.observing = true;
		observing = observing && ComputeVisibility( vs ) == Visibility::Hidden;
	}
	Check( all, "P15dd.1: every registry class shows the dynamic crosshair unzoomed except Equipment and Shield" );
	Check( observing, "P15dd.1: an observing player sees no crosshair for any weapon (the same rule for every gun)" );
	const int scoped[] = { WEAPON_AR10, WEAPON_DRAGUNOV, WEAPON_SCOUT, WEAPON_AUGA3 };
	bool scopes = true;
	for( int id : scoped )
	{
		VisState vs = { true, true, false, false, false, false, true, false, false };
		scopes = scopes && tf_scope::ScopeFor( id, tf_weapon_attach::ItemId::Scope8x ) && ComputeVisibility( vs ) == Visibility::Dynamic;	// P15de.1: the Scout and the AUG A3 with the 8x
		vs.zoomed = true; vs.scopeActive = true; vs.hasZoomSprite = true;
		scopes = scopes && ComputeVisibility( vs ) == Visibility::Hidden;	// overlay: the reticle only
		vs.scopeActive = false;
		scopes = scopes && ComputeVisibility( vs ) == Visibility::StockZoom;
	}
	Check( scopes, "P15dd.1: AR-10, Dragunov, Scout, AUG A3 (P15dd.3: the AWP has no row): unzoomed Dynamic, zoomed with overlay Hidden, zoomed with a stock sprite StockZoom" );
	// switching: zoomed sniper -> other gun -> sniper unzoomed; the function keeps no state
	VisState z = { true, true, false, false, false, false, true, true, true };
	z.scopeActive = true;
	VisState other = { true, true, false, false, false, false, true, false, false };
	VisState back = other;
	Check( ComputeVisibility( z ) == Visibility::Hidden && ComputeVisibility( other ) == Visibility::Dynamic && ComputeVisibility( back ) == Visibility::Dynamic,
		"P15dd.1: zoomed sniper -> other gun -> sniper unzoomed: Dynamic at both unzoomed steps, never stuck hidden" );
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
	TestFamasCrosshair();
	TestAugCrosshair();
	TestAR10Crosshair();
	TestMP7Crosshair();
	TestP90Crosshair();
	TestAK47Crosshair();	// P14v
	TestMac10Crosshair();	// P14w
	TestDragunovCrosshair();
	TestEveryGunHipCrosshair();	// P15dd.1
	TestMovingAndFiring();
	TestHostileValues();
	TestGapModelSanitize();
	TestRangeGaps();
	TestStepFrameRange();
	TestSpreadModelUnchanged();
	TestFiringM3Range();
	TestXM1014Crosshair();
	TestGlock18Crosshair();
	TestHostileRange();
	TestCustomizeOptions();	// P15bg.1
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
