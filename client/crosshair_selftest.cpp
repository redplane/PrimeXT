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
