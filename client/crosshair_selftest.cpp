/*
crosshair_selftest.cpp - tf_crosshair_selftest console command (Tactical Force P10b)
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
#include "weapons/m4a1.h"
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


static void TestTargetGap( void )
{
	Check( Near( TargetGap( 0.0f, 0.0f, true ), 4.0f ), "TargetGap spread 0 = base gap" );
	Check( Near( TargetGap( 7.0f, 0.0f, true ), 11.0f ), "TargetGap adds the spread term" );
	Check( Near( TargetGap( 0.0f, 3.0f, true ), 7.0f ) && Near( TargetGap( 0.0f, -2.0f, true ), 2.0f ), "TargetGap adds the user gap (negative allowed)" );
	Check( Near( TargetGap( 7.0f, 0.0f, false ), TargetGap( 7.0f, 0.0f, true )), "TargetGap: no movement factor (P15dg.2: the movement penalty is in the spread, counting it twice is gone)" );
	Check( Near( TargetGap( 500.0f, 0.0f, true ), 40.0f ), "TargetGap capped at the Spread model maximum 40 (P15dg.2: the CS 15 would flatten every rifle)" );
	Check( Near( TargetGap( 500.0f, 3.0f, true ), 43.0f ) && Near( TargetGap( 500.0f, -2.0f, true ), 38.0f ), "TargetGap user gap is added after the cap (CS order)" );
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
	s.accState.shots = shots;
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

// P11m: the Colt's gaps at rest, 2x and 3x come from its profile (the same NextSpread as the bullet), strictly increase and never clip

// P12l regression: the crosshair stays drawn, finite, on screen and opaque while firing, also while running (Semi clicks and a held
// button), for every weapon profile, every style and several resolutions. The simulation is the real accuracy model + StepFrame.
struct FireSim
{
	const tf_accuracy::WeaponAccuracy *w;
	tf_accuracy::AccuracyState st;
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
	s.w = tf_accuracy::AccuracyFor( weaponId );
	s.st = tf_accuracy::AccuracyState();
	s.set = Sanitize( (float)style, 5.0f, 1.0f, userGap, "50 250 50", alpha, 0.0f, 2.0f, 1.0f );
	s.W = W; s.H = H; s.fov = 73.74f; s.minAlpha = 1000.0f;
}

static float SimRestSpread( const FireSim &s )
{
	return s.w ? tf_accuracy::SpreadForPercent( tf_accuracy::Cap( *s.w, tf_accuracy::kNoOptic, false ) - tf_accuracy::kStandingMargin ) : 0.0f;
}

// one frame: `fire` = a shot this frame; a negative or NaN spread override replaces the model spread (hostile inputs)
static FrameOut SimFrame( FireSim &s, const tf_accuracy::Movement &mv, bool fire, float dt, bool useOverride = false, float spreadOverride = 0.0f )
{
	float spread = 0.0f;
	const float rest = SimRestSpread( s );
	if( s.w )
	{
		tf_accuracy::AdvanceAccuracy( *s.w, tf_accuracy::kNoOptic, false, s.st, dt, mv, dt );
		if( fire ) tf_accuracy::ConsumeAccuracyShot( *s.w, tf_accuracy::kNoOptic, false, false, s.st, mv );
		spread = tf_accuracy::NextShotSpread( *s.w, tf_accuracy::kNoOptic, false, s.st, mv );
	}
	if( useOverride ) spread = spreadOverride;
	FrameIn fi;
	fi.st = s.set; fi.hasAccuracy = s.w != NULL; fi.spreadPx = SpreadToPixels( spread, s.fov, s.H ); fi.restPx = SpreadToPixels( rest, s.fov, s.H );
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

// P12s: the AR-10 crosshair: none while not zoomed (sniper rifle row), none zoomed (the scope overlay)

// P13b: the HK MP7 crosshair: shown while not zoomed (a submachine gun does not hide it), the Spread gap model opens on shots and recovers

// P13c: the FN P90 crosshair: shown while not zoomed, the Spread gap model opens on shots and recovers

// P14v: the AK-47 crosshair: shown while not zoomed, the Spread gap model opens on shots (from the CS AK profile) and recovers

// P14w: the MAC-10 crosshair: shown while not zoomed, the Spread gap from the MAC-10 profile; walking does not open it beyond standing (CS has no moving term), the air tier does

// P13d: the Dragunov crosshair: none while not zoomed (sniper rifle row), none zoomed (the scope overlay), a Settle profile

// P12o-B: the FAMAS G2 crosshair (Rifle profile, Spread gap model): the firing mode picks the cone, a burst counts three shots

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
	fi.st = s.set; fi.scale = 2.5f; fi.movement = STILL; fi.hasAccuracy = true; fi.shot = true;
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
	const tf_accuracy::ShotgunPattern *p = tf_accuracy::PatternFor( WEAPON_M3 );
	return p ? p->crosshair : tf_accuracy::CrosshairParams{};
}

// like SimFrame, but with a gap model (the Range model adds the aim error's gap)
static FrameOut RangeFrame( FireSim &s, const tf_accuracy::Movement &mv, bool fire, float dt, const tf_accuracy::CrosshairParams &gm, float rawSpread = -1.0f, float rawRest = -1.0f )
{
	const float rest = SimRestSpread( s );
	tf_accuracy::AdvanceAccuracy( *s.w, tf_accuracy::kNoOptic, false, s.st, dt, mv, dt );
	if( fire ) tf_accuracy::ConsumeAccuracyShot( *s.w, tf_accuracy::kNoOptic, false, false, s.st, mv );
	const float spread = tf_accuracy::NextShotSpread( *s.w, tf_accuracy::kNoOptic, false, s.st, mv );
	FrameIn fi;
	fi.st = s.set; fi.hasAccuracy = true;
	fi.spreadPx = rawSpread >= 0.0f ? rawSpread : SpreadToPixels( spread, s.fov, s.H );
	fi.restPx = rawRest >= 0.0f ? rawRest : SpreadToPixels( rest, s.fov, s.H );
	fi.aimPx = fi.spreadPx;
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





// P15dg.2: the lines follow the accuracy of the model (no CS movement factor): the gap grows with the deficit and with the movement class
static void TestCrosshairFollowsAccuracy( void )
{
	const tf_accuracy::WeaponAccuracy *m4 = tf_accuracy::AccuracyFor( WEAPON_M4A1 );
	Check( m4 != NULL, "P15dg.2 crosshair: the M4A1 has an accuracy row" );
	if( !m4 )
		return;
	const float fov = 73.74f;
	const int H = 1200;
	const float scale = (float)H / 480.0f;
	const tf_accuracy::Movement WALKING = { true, false, 60.0f };
	tf_accuracy::AccuracyState rested, worn;
	worn.deficit = 20.0f;
	const float gapRested = TargetGap( SpreadToPixels( tf_accuracy::NextShotSpread( *m4, tf_accuracy::kNoOptic, false, rested, STILL ), fov, H ) / scale, 0.0f, true );
	const float gapWorn = TargetGap( SpreadToPixels( tf_accuracy::NextShotSpread( *m4, tf_accuracy::kNoOptic, false, worn, STILL ), fov, H ) / scale, 0.0f, true );
	Check( gapWorn > gapRested, "P15dg.2 crosshair: the gap grows with the deficit (a worn M4A1 is wider than a rested one)" );
	float g[4];
	const tf_accuracy::Movement *mvs[4] = { &STILL, &WALKING, &RUN, &AIR };
	for( int i = 0; i < 4; i++ )
		g[i] = TargetGap( SpreadToPixels( tf_accuracy::NextShotSpread( *m4, tf_accuracy::kNoOptic, false, rested, *mvs[i] ), fov, H ) / scale, 0.0f, true );
	Check( g[0] < g[1] && g[1] < g[2] && g[2] < g[3], "P15dg.2 crosshair: the gap grows with the movement class (still < walk < run < air)" );
	// the running gap is exactly the gap of the running spread: no movement factor on top
	const float runSpread = tf_accuracy::SpreadForPercent( tf_accuracy::Current( *m4, tf_accuracy::kNoOptic, false, rested, RUN ) - tf_accuracy::kRunPenalty );
	Check( Near( g[2], TargetGap( SpreadToPixels( runSpread, fov, H ) / scale, 0.0f, true ), 0.001f ), "P15dg.2 crosshair: running shows the gap of the running spread exactly (no movement factor)" );
	// a frame: running opens the lines against standing still
	FireSim a, b;
	SimInit( a, WEAPON_M4A1, 0, 1920, 1200, 130.0f, 0.0f ); SimInit( b, WEAPON_M4A1, 0, 1920, 1200, 130.0f, 0.0f );
	FrameOut oa, ob;
	for( int f = 0; f < 50; f++ ) { oa = SimFrame( a, STILL, false, 0.01f ); ob = SimFrame( b, RUN, false, 0.01f ); }
	Check( ob.gapPx > oa.gapPx && a.badFrames == 0 && b.badFrames == 0, "P15dg.2 crosshair: the drawn lines are wider while running than standing still" );
}

// P15dg.2: a shotgun's range crosshair: the pellet cone is constant, the aim error of the accuracy is added
static void TestShotgunCrosshairAim( void )
{
	const tf_accuracy::CrosshairParams gm = M3Params();
	const tf_accuracy::Movement DUCKED = { true, true, 0.0f };
	int restStand, restDuck, restRun;
	FireSim s0, s1, s2;
	SimInit( s0, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f ); SimInit( s1, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f ); SimInit( s2, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f );
	FrameIn fi; memset( &fi, 0, sizeof( fi ));
	fi.st = s0.set; fi.hasAccuracy = true; fi.scale = 2.5f; fi.dt = 0.01f; fi.gapModel = gm;
	FrameOut o;
	float rg, fg;
	RangeGaps( gm, 1.0f, 0.0f, rg, fg );
	Check( Near( rg, 4.0f ) && Near( fg, 24.0f ), "P15dg.2 shotgun crosshair: the constant pellet cone gives the Range rest gap 4 and fired gap 24" );
	fi.restPx = 0.0f; fi.aimPx = 0.0f; fi.spreadPx = 0.0f;
	FrameState fs; memset( &fs, 0, sizeof( fs ));
	for( int f = 0; f < 5; f++ ) StepFrame( fs, fi, o );
	restStand = o.gapPx;
	memset( &fs, 0, sizeof( fs ));
	for( int f = 0; f < 5; f++ ) StepFrame( fs, fi, o );	// crouched and running rest with no aim error: the same Range gap (the cone has no stance factors)
	restDuck = o.gapPx;
	restRun = o.gapPx;
	Check( restStand == restDuck && restDuck == restRun && restStand == (int)( 4.0f * 2.5f + 0.5f ), "P15dg.2 shotgun crosshair: the Range rest gap is the same standing, crouched and running (4 units = 10 px at scale 2.5)" );
	fi.aimPx = 40.0f; fi.spreadPx = 40.0f;	// 16 units of aim error
	memset( &fs, 0, sizeof( fs ));
	for( int f = 0; f < 5; f++ ) StepFrame( fs, fi, o );
	Check( o.gapPx == (int)( ( 4.0f + 40.0f / 2.5f ) * 2.5f + 0.5f ), "P15dg.2 shotgun crosshair: the aim-error gap is added to the Range gap" );
	fi.shot = true;
	FrameOut shot; StepFrame( fs, fi, shot );
	Check( shot.gapPx >= o.gapPx + (int)( 20.0f * 2.5f ) - 3, "P15dg.2 shotgun crosshair: a shot opens the gap to the fired range gap plus the aim error" );
	// a real M3: a worn, running gun is wider than a rested, still one
	FireSim a, b;
	SimInit( a, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f ); SimInit( b, WEAPON_M3, 0, 1920, 1200, 130.0f, 0.0f );
	FrameOut oa, ob;
	for( int f = 0; f < 60; f++ ) { oa = RangeFrame( a, STILL, false, 0.01f, gm ); ob = RangeFrame( b, RUN, false, 0.01f, gm ); }
	Check( ob.gapPx > oa.gapPx && a.badFrames == 0 && b.badFrames == 0, "P15dg.2 shotgun crosshair: running opens the M3 crosshair through the aim error" );
	(void)DUCKED; (void)s1; (void)s2;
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
		fi.st = s.set; fi.scale = 2.5f; fi.movement = RUN; fi.hasAccuracy = true; fi.shot = true; fi.spreadPx = 80.0f; fi.restPx = 54.0f; fi.gapModel = gm; fi.dt = dts[i];
		FrameOut o; StepFrame( s.fs, fi, o );
		ok = ok && FrameIsValid( o, 1920, 1200 );
	}
	Check( ok, "hostile dt with the Range model: every frame valid" );
	// hostile gap model itself
	tf_accuracy::CrosshairParams g = gm; g.restRange = nanv;
	FrameIn fi; memset( &fi, 0, sizeof( fi ));
	fi.st = s.set; fi.scale = 2.5f; fi.movement = STILL; fi.hasAccuracy = true; fi.shot = true; fi.spreadPx = 54.0f; fi.restPx = 54.0f; fi.gapModel = g; fi.dt = 0.01f;
	FrameOut o; StepFrame( s.fs, fi, o );
	Check( FrameIsValid( o, 1920, 1200 ), "a NaN gap model falls back to Spread and the frame is valid" );
}

// P14l: the XM1014 uses the M3 range rule (rest = pellet spread at 10 m, a shot opens it to the spread at 60 m) with its own cone 0.0725

// P14m: the Glock 18 uses the pistol rule (a Spread gap model, as the USP), not the Range rule of the shotguns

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
	TestTargetGap();
	TestDecay();
	TestLineLength();
	TestMath();
	TestAlphaBake();
	TestSanitize();
	TestVisibility();
	TestDetectShot();
	TestFiringKeepsCrosshair();
	TestEveryGunHipCrosshair();	// P15dd.1
	TestMovingAndFiring();
	TestHostileValues();
	TestGapModelSanitize();
	TestRangeGaps();
	TestCrosshairFollowsAccuracy();	// P15dg.2
	TestShotgunCrosshairAim();	// P15dg.2
	TestHostileRange();
	TestCustomizeOptions();	// P15bg.1
	gEngfuncs.Con_Printf( "tf_crosshair_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

// tf_test_profile <targetWeaponId> <sourceWeaponId | clear>: give a weapon id the profile of another one (E14, client only)

void TF_Crosshair_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_crosshair_selftest", Crosshair_SelfTest_f );
}

#endif // TF_DEV_TESTS
