/*
tf_accuracy_selftest.cpp - tf_accuracy_selftest console command (Tactical Force P10a)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case
and a summary line. Exercises the pure model in game_shared/weapons/tf_accuracy.cpp.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "weapons/tf_accuracy.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/deagle.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/galil.h"
#include "weapons/ump45.h"
#include "weapons/ak47.h"
#include "weapons/m4a1.h"
#include "weapons/mac10.h"
#include "weapons/tf_occlusion.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "weapons/c4.h"
#include "weapons/tf_recoil.h"
#include "weapons/tf_pellets.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/knife.h"
#include "weapons/ballistic_shield.h"
#include "weapons/mp5.h"
#include "weapons/sg552.h"
#include "weapons/tmp.h"
#include "weapons/ump45.h"
#include "crosshair_math.h"
#include "seeded_random_generator.h"
#include <math.h>
#include <string.h>

using namespace tf_accuracy;

static int g_passed, g_failed;

static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static bool Near( float a, float b, float eps = 0.0001f ) { return fabsf( a - b ) <= eps; }

static const Movement STILL = { true, false, 0.0f };
static const Movement DUCK = { true, true, 0.0f };
static const Movement RUN = { true, false, 300.0f };
static const Movement AIR = { false, false, 0.0f };

// P12g criteria 7 and 8: the kick curve (pure)
static void TestAWPKick( void )
{
	const tf_recoil::KickDef &k = awp::kKick;
	Check( tf_recoil::Shape( k, -0.1f ) == 0.0f && tf_recoil::Shape( k, 0.0f ) == 0.0f, "Kick shape: 0 before and at the shot" );
	Check( Near( tf_recoil::Shape( k, 0.03f ), 1.0f, 1e-4f ) && tf_recoil::Shape( k, 0.05f ) > 0.95f, "Kick shape: peak 1 at 0.03 s, above 0.95 at 0.05 s" );
	Check( tf_recoil::Shape( k, 1.40f ) == 0.0f && tf_recoil::Shape( k, 1.45f ) == 0.0f && tf_recoil::Shape( k, 5.0f ) == 0.0f, "Kick shape: exactly 0 from 1.40 s" );
	float peak = 0.0f, peakT = 0.0f;
	for( int i = 0; i <= 1450; i++ )
	{
		const float v = tf_recoil::Shape( k, i * 0.001f );
		if( v > peak ) { peak = v; peakT = i * 0.001f; }
	}
	Check( Near( peak, 1.0f, 1e-3f ) && peakT <= 0.05f, "Kick shape: the peak of a 1 ms sweep is 1, reached by 0.05 s" );
	bool mono = true;
	float prev = tf_recoil::Shape( k, 0.03f );
	for( int i = 31; i <= 1450; i++ )
	{
		const float v = tf_recoil::Shape( k, i * 0.001f );
		if( v > prev + 1e-6f || prev - v > 0.002f )
			mono = false;
		prev = v;
	}
	Check( mono, "Kick shape: after the peak it never rises and no 1 ms step exceeds 0.002 (smooth return)" );
	Check( fabsf( 8.0f * tf_recoil::Shape( k, 1.35f )) < 0.1f, "Kick: within 0.1 degree of zero at 1.35 s" );
	bool ok = true, whole = true;
	const float rs[] = { -1.0f, -0.3f, 0.0f, 0.42f, 1.0f, 2.0f };
	for( float r : rs )
	{
		const tf_recoil::Kick kk = tf_recoil::Start( k, r );
		if( kk.pitch != -8.0f || fabsf( kk.yaw ) > 1.5f )
			ok = false;
		if( kk.yaw * 128.0f != floorf( kk.yaw * 128.0f ))
			whole = false;
	}
	Check( ok, "Kick start: pitch -8, |yaw| <= 1.5 for random -1..2 (clamped)" );
	Check( whole && tf_recoil::Start( k, 2.0f ).yaw == 1.5f && tf_recoil::Start( k, -2.0f ).yaw == -1.5f, "Kick start: yaw is a whole number of 1/128 degrees, clamped to 1.5" );
	const tf_recoil::Kick k1 = tf_recoil::Start( k, 0.42f ), k2 = tf_recoil::Start( k, 0.42f );
	Check( k1.pitch == k2.pitch && k1.yaw == k2.yaw, "Kick start: the same random gives the same kick" );
	Check( !tf_recoil::Active( tf_recoil::Kick{ 0.0f, 0.0f } ) && tf_recoil::Active( k1 ), "Kick: Active( { 0, 0 } ) false, Active( started ) true" );
	// the seeded generator, both sides use it: same seed -> same yaw, differs between shots
	CSeededRandomGenerator gen;
	bool seedOk = true;
	float distinct[32];
	int nd = 0;
	for( uint32_t seed = 0; seed < 256; seed++ )
	{
		const float r1 = gen.GetFloat( tf_recoil::KickSeed( seed ), -1.0f, 1.0f ), r2 = gen.GetFloat( tf_recoil::KickSeed( seed ), -1.0f, 1.0f );
		const tf_recoil::Kick sk = tf_recoil::Start( k, r1 );
		if( r1 != r2 || fabsf( sk.yaw ) > 1.5f )
			seedOk = false;
		if( seed < 32 )
		{
			bool seen = false;
			for( int i = 0; i < nd; i++ )
				if( distinct[i] == sk.yaw )
					seen = true;
			if( !seen )
				distinct[nd++] = sk.yaw;
		}
	}
	Check( seedOk, "Kick yaw: the same seed gives the same yaw; seeds 0 to 255 stay within 1.5 degrees" );
	Check( nd >= 8, "Kick yaw: at least 8 distinct yaws among seeds 0 to 31 (differs between shots)" );
	// frame rate: the curve depends on time only
	bool fps = true, zeros = true;
	const float steps[] = { 1.0f / 30.0f, 1.0f / 300.0f };
	for( float dt : steps )
	{
		float t = 0.0f;
		for( int i = 0; i < 400; i++, t += dt )
		{
			if( t >= 1.40f && ( tf_recoil::Shape( k, t ) != 0.0f ))
				zeros = false;
			if( fabsf( t - 0.5f ) < dt * 0.5f || fabsf( t - 1.0f ) < dt * 0.5f )
			{
				float p, y;
				tf_recoil::Offset( k, tf_recoil::Kick{ -8.0f, 0.0f }, t, p, y );
				if( !Near( p, -8.0f * tf_recoil::Shape( k, t ), 1e-4f ))
					fps = false;
			}
		}
	}
	Check( fps && zeros, "Kick: the same curve value at any frame time step (30 and 300 fps), exactly 0 from 1.40 s" );
	float p1, y1, p2, y2;
	tf_recoil::Offset( k, tf_recoil::Kick{ -8.0f, 1.5f }, 1.449f, p1, y1 );
	tf_recoil::Offset( k, tf_recoil::Kick{ -8.0f, 1.5f }, 1.45f, p2, y2 );
	Check( p1 == 0.0f && y1 == 0.0f && p2 == 0.0f && y2 == 0.0f && AWP_KICK_TIME < AWP_CYCLE_TIME, "Kick: no offset at 1.449 s and 1.45 s (the follow-up shot is not moved), and the kick ends before the bolt" );
}

// P13d: the CS G3SG1 kick range through CsSniperPunch (up 0.75..1.75, side +-0.75): deterministic and bounded
static void TestDragunovPunch( void )
{
	float x = 0.0f, y = 0.0f;
	tf_recoil::CsSniperPunch( DRAGUNOV_KICK_UP_MAX, DRAGUNOV_KICK_SIDE, x, y );
	Check( Near( x, -1.75f ) && Near( y, 0.75f ), "P13d CsSniperPunch with the Dragunov maximum: ( 0, 0 ) -> ( -1.75, 0.75 )" );
	x = 0.0f; y = 0.0f;
	tf_recoil::CsSniperPunch( DRAGUNOV_KICK_UP_MIN, -DRAGUNOV_KICK_SIDE, x, y );
	Check( Near( x, -0.75f ) && Near( y, -0.75f ), "P13d CsSniperPunch with the Dragunov minimum: ( 0, 0 ) -> ( -0.75, -0.75 )" );
	x = -1.0f; y = 0.0f;
	tf_recoil::CsSniperPunch( 1.25f, 0.0f, x, y );
	Check( Near( x, -1.0f - ( 1.25f - 0.25f ) ), "P13d CsSniperPunch: a second shot adds up + punch.x * 0.25 ( -1 - ( 1.25 - 0.25 ) = -2 )" );
}

// P12s: the CS SG550 kick ([RGD] wpn_sg550.cpp:196-199, retail branch)
static void TestCsSniperPunch( void )
{
	float x = 0.0f, y = 0.0f;
	tf_recoil::CsSniperPunch( 1.0f, 0.5f, x, y );
	Check( Near( x, -1.0f ) && Near( y, 0.5f ), "P12s CsSniperPunch: punch ( 0, 0 ), up 1, side 0.5 -> ( -1, 0.5 )" );
	x = -4.0f; y = 1.0f;
	tf_recoil::CsSniperPunch( 1.0f, -0.5f, x, y );
	Check( Near( x, -4.0f ) && Near( y, 0.5f ), "P12s CsSniperPunch: punch ( -4, 1 ), up 1, side -0.5 -> ( -4 - ( 1 + -1 ), 0.5 )" );
	x = -2.0f; y = 0.0f;
	tf_recoil::CsSniperPunch( 0.75f, 0.0f, x, y );
	Check( Near( x, -2.0f - ( 0.75f - 0.5f ) ) && Near( y, 0.0f ), "P12s CsSniperPunch: punch ( -2, 0 ), up 0.75 -> -2.25" );
	float x1 = 0.3f, y1 = -0.2f, x2 = 0.3f, y2 = -0.2f;
	tf_recoil::CsSniperPunch( 1.1f, 0.4f, x1, y1 );
	tf_recoil::CsSniperPunch( 1.1f, 0.4f, x2, y2 );
	Check( x1 == x2 && y1 == y2, "P12s CsSniperPunch: identical inputs give identical outputs (pure)" );
}

// P12o-B: CS KickBack ([RGD] weapons.cpp KickBack, wpn_famas.cpp:192-207)
static void TestCsKickBack( void )
{
	using namespace tf_recoil;
	const CsKickParams stand = { 0.625f, 0.375f, 0.25f, 0.0125f, 3.5f, 2.25f, 8 };
	float px = 0.0f, py = 0.0f;
	int dir = 1;
	CsKickBack( stand, 1, 0.9f, px, py, dir );
	Check( Near( px, -0.625f, 1e-6f ) && Near( py, 0.375f, 1e-6f ) && dir == 1, "CsKickBack shots 1: up = upBase 0.625, side = latBase 0.375 (direction 1 = +yaw), no flip at 0.9" );
	px = py = 0.0f; dir = 1;
	CsKickBack( stand, 4, 0.9f, px, py, dir );
	Check( Near( px, -( 4.0f * 0.25f + 0.625f ), 1e-6f ) && Near( py, 4.0f * 0.0125f + 0.375f, 1e-6f ), "CsKickBack shots 4 standing: up 4 x 0.25 + 0.625, side 4 x 0.0125 + 0.375" );
	px = -3.4f; py = 2.2f; dir = 1;
	CsKickBack( stand, 10, 0.9f, px, py, dir );
	Check( Near( px, -3.5f, 1e-6f ) && Near( py, 2.25f, 1e-6f ), "CsKickBack clamps at -upMax and +latMax" );
	px = 0.0f; py = -2.2f; dir = 0;
	CsKickBack( stand, 10, 0.9f, px, py, dir );
	Check( Near( py, -2.25f, 1e-6f ) && dir == 0, "CsKickBack direction 0 goes to -yaw and clamps at -latMax" );
	px = py = 0.0f; dir = 1;
	CsKickBack( stand, 1, 1.0f / 9.0f - 0.001f, px, py, dir );
	Check( dir == 0, "CsKickBack flips the direction when unitRandom x ( dirChange + 1 ) < 1 (dirChange 8: below 1/9)" );
	px = py = 0.0f; dir = 1;
	CsKickBack( stand, 1, 1.0f / 9.0f + 0.001f, px, py, dir );
	Check( dir == 1, "CsKickBack keeps the direction at and above 1/9" );
	px = py = 0.0f; dir = 0;
	CsKickBack( stand, 1, 0.0f, px, py, dir );
	Check( dir == 1, "CsKickBack flips 0 -> 1 as well" );
	float ax = 0.5f, ay = 0.25f, bx = 0.5f, by = 0.25f;
	int da = 1, db = 1;
	CsKickBack( stand, 3, 0.5f, ax, ay, da );
	CsKickBack( stand, 3, 0.5f, bx, by, db );
	Check( ax == bx && ay == by && da == db, "CsKickBack: the same inputs give the same outputs (prediction)" );
	// the tier tables
	// compared by value (a constexpr table has internal linkage, so its address differs between translation units)
	Check( famasg2::KickFor( true, false, 100.0f ).upBase == 1.0f && famasg2::KickFor( false, false, 0.0f ).upBase == 1.25f
		&& famasg2::KickFor( false, true, 50.0f ).upBase == 1.0f && famasg2::KickFor( true, true, 0.0f ).upBase == 0.575f
		&& famasg2::KickFor( true, false, 0.0f ).upBase == 0.625f, "famasg2::KickFor: moving, then air, then ducking, else standing (CS order)" );
}

// P15dg.3: the C4 has no accuracy row (it fires no shot: no spread, no crosshair model)
static void TestC4Accuracy( void )
{
	Check( AccuracyFor( WEAPON_C4 ) == NULL, "P15d AccuracyFor( C4 ) == nullptr (the C4 fires no shot, exempt by construction)" );
	Check( AccuracyFor( WEAPON_AK47 ) != NULL && Near( AccuracyFor( WEAPON_AK47 )->drop, 4.0f ) && Near( AccuracyFor( WEAPON_AR10 )->drop, 5.0f ), "P15d the AK-47 and AR-10 rows are untouched (drops 4 and 5)" );
}

// P12n, P15dg.3: the crosshair gap model of the shotgun patterns (PatternFor)
static void TestCrosshairParams( void )
{
	const ShotgunPattern *m3 = PatternFor( WEAPON_M3 );
	if( !m3 )
	{
		Check( false, "CrosshairParams: the M3 pattern exists" );
		return;
	}
	const CrosshairParams &c = m3->crosshair;
	Check( c.gap == CrosshairGap::Range && Near( c.restRange, 393.7f, 1e-3f ) && Near( c.shotRange, 2362.2f, 1e-3f )
		&& Near( c.anchorGap, 4.0f, 1e-3f ) && Near( c.maxGap, 48.0f, 1e-3f ), "M3 crosshair = { Range, 393.7, 2362.2, 4, 48 } (10 m, 60 m)" );
	Check( Near( c.shotRange / c.restRange, 6.0f, 1e-4f ), "M3 crosshair: the shot range is 6 x the rest range (60 m / 10 m)" );
	Check( Near( m3->cone, 0.0675f, 1e-6f ), "the M3 pellet cone is the fixed 0.0675 (P10a OQ-A4: the cone never changes)" );
	int patterns = 0;
	bool rangeOnly = true;
	for( int id = 0; id < 64; id++ )
	{
		const ShotgunPattern *p = PatternFor( id );
		if( p )
		{
			patterns++;
			rangeOnly = rangeOnly && p->crosshair.gap == CrosshairGap::Range;
		}
	}
	Check( patterns == 3 && rangeOnly, "P15dg.3: only the M3, the XM1014 and the Serbu have a pellet pattern (ids 0..63), each with the Range crosshair" );
	const int others[3] = { WEAPON_HKUSP, WEAPON_COLTPYTHON, WEAPON_AWP };
	bool none = true;
	for( int i = 0; i < 3; i++ )
		none = none && PatternFor( others[i] ) == NULL;
	Check( none, "USP, Colt Python and AWP have no pellet pattern: they keep the Spread crosshair model" );
}

// P15dg.3: Part A is gone: AccuracyFor is the only accuracy accessor (this file names no GetProfile / Sustained / ConsumeShot); the dev override reaches it
static void TestNoPartA( void )
{
	const WeaponAccuracy fake = MakeWeaponAccuracy( 77.0f, 50.0f, 7.0f, 0.2f );
	DevSetAccuracyOverride( WEAPON_C4, &fake );
	const WeaponAccuracy *row = AccuracyFor( WEAPON_C4 );
	Check( row && Near( row->maxAccuracy, 77.0f ) && Near( row->drop, 7.0f ) && Near( row->restoreTime, 0.2f ), "P15dg.3 DevSetAccuracyOverride gives a weapon id a row at run time" );
	DevSetAccuracyOverride( WEAPON_C4, NULL );
	Check( AccuracyFor( WEAPON_C4 ) == NULL, "P15dg.3 DevSetAccuracyOverride( id, nullptr ) clears it" );
	Check( Near( QuantizeSeconds( 0.12345f ), 0.123f, 1e-5f ) && Near( QuantizeSeconds( 0.12355f ), 0.124f, 1e-5f ), "P15dg.3 QuantizeSeconds rounds to 0.001 (the network scale of the crouch-idle time)" );
	AccuracyState st;
	Check( Near( st.age, kAgeCap ) && st.shots == 0 && Near( st.deficit, 0.0f ), "P15dg.3 a default AccuracyState is rested" );
	Check( Near( AccuracyFromSpread( SpreadForAccuracy( 0.6f )), 0.6f, 1e-5f ) && IsStill( STILL ) && !IsStill( RUN ) && !IsStill( AIR ), "P15dg.3 the kept helpers: AccuracyFromSpread, SpreadForAccuracy, IsStill" );
}

// ---- P15dg.1: the one-percentage accuracy model and the human's weapon table (nothing in the game uses it yet) ----
namespace {
struct TableRow { int id; float mx, mn, dr, rt; };
constexpr TableRow kHumanTable[] = {	// requirement item 8, final (human 2027-01-03)
	{ WEAPON_HKUSP, 99, 85, 1, 0.10f }, { WEAPON_GLOCK18, 99, 85, 1, 0.10f }, { WEAPON_BERETTAM9, 99, 85, 1, 0.10f }, { WEAPON_FIVESEVEN, 99, 86, 1, 0.10f },
	{ WEAPON_P228, 99, 84, 1.5f, 0.10f }, { WEAPON_DEAGLE, 99, 80, 1.5f, 0.12f }, { WEAPON_COLTPYTHON, 100, 80, 1.5f, 0.12f },
	{ WEAPON_MP5NAVY, 93, 76, 3, 0.15f }, { WEAPON_MP7, 93, 76, 3, 0.15f }, { WEAPON_UMP45, 92, 72, 3, 0.15f }, { WEAPON_TMP, 92, 71, 3, 0.15f },
	{ WEAPON_P90, 91, 70, 2, 0.15f }, { WEAPON_MAC10, 90, 68, 4, 0.15f },
	{ WEAPON_AUGA3, 90, 80, 2, 0.15f }, { WEAPON_M4A1, 90, 80, 2, 0.15f }, { WEAPON_AK47, 88, 74, 4, 0.15f }, { WEAPON_GALIL, 87, 70, 3, 0.15f },
	{ WEAPON_SG552, 85, 80, 2, 0.15f }, { WEAPON_FAMASG2, 85, 76, 2, 0.15f },
	{ WEAPON_AWP, 98, 55, 10, 0.15f }, { WEAPON_SCOUT, 98, 55, 8, 0.15f }, { WEAPON_AR10, 88, 65, 5, 0.15f }, { WEAPON_DRAGUNOV, 88, 65, 5, 0.15f },
	{ WEAPON_M3, 95, 85, 3, 0.15f }, { WEAPON_XM1014, 95, 85, 3, 0.15f }, { WEAPON_SERBU, 95, 85, 3, 0.15f },
};
const Optic kAcog = { 10.0f, 0.20f }, k8x = { 15.0f, 0.30f }, k16x = { 20.0f, 0.40f };
const Movement kWalk10 = { true, false, 10.0f };

// `seconds` in steps of `dt`, the gun ready the whole time
void Rest( const WeaponAccuracy &w, const Optic &o, bool zoomed, AccuracyState &s, float seconds, const Movement &mv, float dt = 0.01f )
{
	for( int i = 0; i < (int)floorf( seconds / dt + 0.5f ); i++ )
		AdvanceAccuracy( w, o, zoomed, s, dt, mv, dt );
}
}

static void TestWeaponAccuracyTable( void )
{
	bool all = true, burst = true, valid = true;
	for( const TableRow &r : kHumanTable )
	{
		const WeaponAccuracy *w = AccuracyFor( r.id );
		if( !w ) { all = false; continue; }
		all = all && Near( w->maxAccuracy, r.mx ) && Near( w->minAccuracy, r.mn ) && Near( w->drop, r.dr ) && Near( w->restoreTime, r.rt );
		burst = burst && Near( w->burstDrop, r.id == WEAPON_FAMASG2 ? 4.0f : r.dr );
		valid = valid && w->drop > 0.0f && w->minAccuracy < w->maxAccuracy;
	}
	Check( sizeof( kHumanTable ) / sizeof( kHumanTable[0] ) == 26 && all, "P15dg.1: every row of the human's table (26 guns: max, min, drop, own restore time)" );
	Check( burst, "P15dg.1: the FAMAS Burst round drops 4, every other row's burst drop is its drop" );
	Check( valid, "P15dg.1: every row has drop > 0 and min < max (no gun keeps its accuracy)" );
	Check( Near( AccuracyFor( WEAPON_P228 )->drop, 1.5f, 0.0f ) && Near( AccuracyFor( WEAPON_COLTPYTHON )->drop, 1.5f, 0.0f ), "P15dg.1: the fractional drops are exact (1.5)" );
	Check( AccuracyFor( WEAPON_C4 ) == nullptr && AccuracyFor( WEAPON_KNIFE ) == nullptr && AccuracyFor( WEAPON_BALLISTICSHIELD ) == nullptr && AccuracyFor( 0 ) == nullptr
		&& AccuracyFor( 63 ) == nullptr, "P15dg.1: no row for the C4, the knife, the ballistic shield and the dev weapons" );
	bool noGrenade = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( e.weaponClass == tf_weapon_registry::WeaponClass::Grenade || e.weaponClass == tf_weapon_registry::WeaponClass::Melee || e.weaponClass == tf_weapon_registry::WeaponClass::Shield
			|| e.weaponClass == tf_weapon_registry::WeaponClass::Equipment || e.weaponClass == tf_weapon_registry::WeaponClass::Tool )
			noGrenade = noGrenade && AccuracyFor( e.weaponId ) == nullptr;
	}
	Check( noGrenade, "P15dg.1: no row for any grenade, melee, shield, equipment or tool weapon" );
}

static void TestWeaponAccuracyCoversGuns( void )
{
	using tf_weapon_registry::WeaponClass;
	bool covered = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const WeaponClass c = e.weaponClass;
		if( c == WeaponClass::Pistol || c == WeaponClass::Shotgun || c == WeaponClass::Rifle || c == WeaponClass::MarksmanRifle || c == WeaponClass::SniperRifle || c == WeaponClass::SubmachineGun )
		{
			if( !AccuracyFor( e.weaponId ))
			{
				covered = false;
				gEngfuncs.Con_Printf( "P15dg.1: gun %s has no accuracy row\n", e.code );
			}
		}
	}
	Check( covered, "P15dg.1: every registered gun has a tf_accuracy weapon row (a new gun must add its row)" );
}

static void TestMakeWeaponAccuracy( void )
{
	WeaponAccuracy a = MakeWeaponAccuracy( 150.0f, 200.0f, 500.0f, 0.0f, 300.0f );
	Check( Near( a.maxAccuracy, 100.0f ) && Near( a.minAccuracy, 100.0f ) && Near( a.drop, 100.0f ) && Near( a.burstDrop, 100.0f ) && Near( a.restoreTime, 0.01f ), "P15dg.1 MakeWeaponAccuracy: max to 100, min to max, drops to 100, restoreTime to 0.01" );
	WeaponAccuracy b = MakeWeaponAccuracy( -5.0f, -1.0f, -2.0f );
	Check( Near( b.maxAccuracy, 0.0f ) && Near( b.minAccuracy, 0.0f ) && Near( b.drop, 0.0f ) && Near( b.burstDrop, 0.0f ) && Near( b.restoreTime, kDefaultRestoreTime ), "P15dg.1 MakeWeaponAccuracy: negatives clamp to 0, the default restore time is 0.15" );
	WeaponAccuracy c = MakeWeaponAccuracy( 75.0f, 55.0f, 10.0f, 0.2f, -1.0f ), d = MakeWeaponAccuracy( 75.0f, 55.0f, 10.0f, 0.2f, 4.0f );
	Check( Near( c.burstDrop, 10.0f ) && Near( d.burstDrop, 4.0f ) && Near( c.restoreTime, 0.2f ), "P15dg.1 MakeWeaponAccuracy: burstDrop < 0 = drop, else its own value" );
}

static void TestAccuracyCap( void )
{
	const WeaponAccuracy *awp = AccuracyFor( WEAPON_AWP ), *m4 = AccuracyFor( WEAPON_M4A1 ), *sg = AccuracyFor( WEAPON_SG552 ), *ar = AccuracyFor( WEAPON_AR10 );
	Check( Near( Cap( *awp, kNoOptic, false ), 98.0f ) && Near( Cap( *awp, kAcog, false ), 98.0f ) && Near( Cap( *m4, k8x, false ), 90.0f ), "P15dg.1 Cap: no optic or unzoomed = max (an optic unzoomed adds nothing)" );
	Check( Near( Cap( *awp, kAcog, true ), 100.0f ) && Near( Cap( *m4, kAcog, true ), 100.0f ) && Near( Cap( *m4, k8x, true ), 100.0f ), "P15dg.1 Cap: AWP + ACOG, M4A1 + ACOG and M4A1 + 8x zoomed are capped at 100" );
	Check( Near( Cap( *sg, kAcog, true ), 95.0f ) && Near( Cap( *ar, k16x, true ), 100.0f ) && Near( Cap( *ar, kAcog, true ), 98.0f ), "P15dg.1 Cap: SG 552 + ACOG 95, AR-10 + 16x 100, AR-10 + ACOG 98" );
}

static void TestAccuracyShotSequence( void )
{
	const WeaponAccuracy *awp = AccuracyFor( WEAPON_AWP );
	AccuracyState s; MarkRested( s );
	const float bare[] = { 98, 88, 78, 68, 58, 55, 55 };
	bool ok = true;
	for( float e : bare )
		ok = ok && Near( ShotAccuracy( *awp, kNoOptic, false, s, DUCK ), e, 0.01f ) && ( ConsumeAccuracyShot( *awp, kNoOptic, false, false, s, DUCK ), true );
	Check( ok, "P15dg.1 sequence: AWP bare crouched 98, 88, 78, 68, 58, 55, 55" );
	MarkRested( s );
	const float standing[] = { 93, 83, 73, 63, 55 };
	ok = true;
	for( float e : standing )
		ok = ok && Near( ShotAccuracy( *awp, kNoOptic, false, s, STILL ), e, 0.01f ) && ( ConsumeAccuracyShot( *awp, kNoOptic, false, false, s, STILL ), true );
	Check( ok, "P15dg.1 sequence: AWP bare standing 93, 83, 73, 63, 55" );
	MarkRested( s );
	const float acog[] = { 100, 92, 84, 76, 68, 60, 55 };
	ok = true;
	for( float e : acog )
		ok = ok && Near( ShotAccuracy( *awp, kAcog, true, s, DUCK ), e, 0.01f ) && ( ConsumeAccuracyShot( *awp, kAcog, true, false, s, DUCK ), true );
	Check( ok, "P15dg.1 sequence: AWP + ACOG zoomed 100, 92, 84, 76, 68, 60, 55 (drop 8)" );
	MarkRested( s );
	const float x8[] = { 100, 93, 86 };
	ok = true;
	for( float e : x8 )
		ok = ok && Near( ShotAccuracy( *awp, k8x, true, s, DUCK ), e, 0.01f ) && ( ConsumeAccuracyShot( *awp, k8x, true, false, s, DUCK ), true );
	MarkRested( s );
	ConsumeAccuracyShot( *awp, k16x, true, false, s, DUCK );
	Check( ok && Near( s.deficit, 6.0f, 0.001f ), "P15dg.1 sequence: AWP + 8x zoomed drop 7 (100, 93, 86), + 16x drop 6" );
	const WeaponAccuracy fix = MakeWeaponAccuracy( 75.0f, 55.0f, 10.0f );
	MarkRested( s );
	const float human[] = { 85, 77, 69, 61, 55 };
	ok = true;
	for( float e : human )
		ok = ok && Near( ShotAccuracy( fix, kAcog, true, s, DUCK ), e, 0.01f ) && ( ConsumeAccuracyShot( fix, kAcog, true, false, s, DUCK ), true );
	MarkRested( s );
	ConsumeAccuracyShot( fix, kAcog, false, false, s, DUCK );
	Check( ok && Near( s.deficit, 10.0f, 0.001f ), "P15dg.1 sequence: the human's fixture (75 / 55 / 10, ACOG zoomed) 85, 77, 69, 61, 55; unzoomed the drop is not cut" );
}

static void TestAccuracyMovementPenalty( void )
{
	const Movement m0 = { true, false, 0.0f }, m99 = { true, false, 9.9f }, m10 = { true, false, 10.0f }, m75 = { true, false, 75.0f }, m751 = { true, false, 75.1f }, m250 = { true, false, 250.0f };
	const Movement air = { false, false, 0.0f }, air300 = { false, false, 300.0f };
	Check( Near( MovementPenalty( m0 ), 0.0f ) && Near( MovementPenalty( m99 ), 0.0f ) && Near( MovementPenalty( m10 ), 5.0f ) && Near( MovementPenalty( m75 ), 5.0f )
		&& Near( MovementPenalty( m751 ), 20.0f ) && Near( MovementPenalty( m250 ), 20.0f ) && Near( MovementPenalty( air ), 40.0f ) && Near( MovementPenalty( air300 ), 40.0f ), "P15dg.1 penalty: 0 below 10, 5 to 75, 20 above, 40 in the air" );
	Check( ClassOf( m99 ) == MoveClass::Still && ClassOf( m10 ) == MoveClass::Walk && ClassOf( m751 ) == MoveClass::Run && ClassOf( air ) == MoveClass::Air
		&& !strcmp( MoveClassName( MoveClass::Still ), "still" ) && !strcmp( MoveClassName( MoveClass::Walk ), "walk" ) && !strcmp( MoveClassName( MoveClass::Run ), "run" ) && !strcmp( MoveClassName( MoveClass::Air ), "air" ), "P15dg.1 penalty: the move classes and their names" );
	const WeaponAccuracy w = MakeWeaponAccuracy( 40.0f, 30.0f, 5.0f );
	AccuracyState s; MarkRested( s );
	Check( Near( ShotAccuracy( w, kNoOptic, false, s, air ), 0.0f ) && Near( NextShotSpread( w, kNoOptic, false, s, air ), 0.25f ), "P15dg.1 penalty: a shot's accuracy is never below 0 (35 in the air -> 0 %, spread 0.25)" );
	const WeaponAccuracy *awp = AccuracyFor( WEAPON_AWP );
	MarkRested( s );
	ConsumeAccuracyShot( *awp, kNoOptic, false, false, s, RUN );	// fired running: deficit 5 (standing floor) + 10
	Check( Near( s.deficit, 15.0f, 0.001f ), "P15dg.1 penalty: the penalty leaves the stored value as it was before the drop" );
}

static void TestAccuracyRestore( void )
{
	const WeaponAccuracy *awp = AccuracyFor( WEAPON_AWP );
	AccuracyState s; MarkRested( s );
	ConsumeAccuracyShot( *awp, kNoOptic, false, false, s, STILL );
	bool paused = Near( s.deficit, 15.0f, 0.001f );
	for( int i = 0; i < 145; i++ )
		AdvanceAccuracy( *awp, kNoOptic, false, s, 0.01f, STILL, 0.0f );	// the bolt: 1.45 s, not ready
	Check( paused && Near( s.deficit, 15.0f, 0.001f ), "P15dg.1 restore: nothing restores while the next shot is not ready (1.45 s)" );
	Rest( *awp, kNoOptic, false, s, 1.5f, STILL );
	Check( Near( s.deficit, 5.0f, 0.02f ) && Near( Current( *awp, kNoOptic, false, s, STILL ), 93.0f, 0.02f ), "P15dg.1 restore: standing, 1.5 s ready -> deficit 5 (93 %)" );
	Rest( *awp, kNoOptic, false, s, 5.0f, STILL );
	Check( Near( s.deficit, 5.0f, 0.001f ), "P15dg.1 restore: standing never goes below max - 5" );
	s.deficit = 15.0f; s.crouchIdle = 0.0f;
	Rest( *awp, kNoOptic, false, s, 1.0f, DUCK );
	const bool a = Near( s.deficit, 8.333f, 0.03f ) && Near( Current( *awp, kNoOptic, false, s, DUCK ), 89.667f, 0.03f );
	Rest( *awp, kNoOptic, false, s, 1.0f, DUCK );
	Check( a && Near( s.deficit, 0.0f, 0.03f ) && Near( Current( *awp, kNoOptic, false, s, DUCK ), 98.0f, 0.03f ), "P15dg.1 restore: crouched from 15: 1 s -> 8.33 (89.67 %), 2 s -> 0 (98 %)" );
	s.deficit = 5.0f; s.crouchIdle = 0.0f;
	Rest( *awp, kNoOptic, false, s, 1.0f, DUCK );
	const bool b = Near( Current( *awp, kNoOptic, false, s, DUCK ), 93.0f, 0.02f );
	Rest( *awp, kNoOptic, false, s, 0.6f, DUCK );
	Check( b && Near( Current( *awp, kNoOptic, false, s, DUCK ), 98.0f, 0.03f ), "P15dg.1 restore: a rested standing gun crouched: 93 for 1 s, 98 at 1.6 s" );
	s.deficit = 15.0f; s.crouchIdle = 3.0f;
	Rest( *awp, kNoOptic, false, s, 5.0f, kWalk10 );
	const bool m = Near( s.deficit, 15.0f, 0.001f ) && Near( s.crouchIdle, 0.0f );
	s.crouchIdle = 3.0f;
	Rest( *awp, kNoOptic, false, s, 5.0f, AIR );
	Check( m && Near( s.deficit, 15.0f, 0.001f ) && Near( s.crouchIdle, 0.0f ), "P15dg.1 restore: moving (10 u/s) or in the air: no restore, the crouch clock is 0" );
	s.crouchIdle = 2.0f;
	ConsumeAccuracyShot( *awp, kNoOptic, false, false, s, DUCK );
	Check( Near( s.crouchIdle, 0.0f ), "P15dg.1 restore: a shot sets crouchIdle to 0" );
	const WeaponAccuracy *usp = AccuracyFor( WEAPON_HKUSP ), *deagle = AccuracyFor( WEAPON_DEAGLE );
	AccuracyState u; u.deficit = 10.0f;
	Rest( *usp, kNoOptic, false, u, 0.5f, STILL );
	const bool uStand = Near( u.deficit, 5.0f, 0.02f );
	u.deficit = 5.0f; u.crouchIdle = 0.0f;
	Rest( *usp, kNoOptic, false, u, 1.0f, DUCK );
	Rest( *usp, kNoOptic, false, u, 0.4f, DUCK );
	AccuracyState d; d.deficit = 10.0f;
	Rest( *deagle, kNoOptic, false, d, 0.6f, STILL );
	const bool dStand = Near( d.deficit, 5.0f, 0.02f );
	d.deficit = 5.0f; d.crouchIdle = 0.0f;
	Rest( *deagle, kNoOptic, false, d, 1.0f, DUCK );
	Rest( *deagle, kNoOptic, false, d, 0.48f, DUCK );
	Check( uStand && Near( u.deficit, 0.0f, 0.03f ) && dStand && Near( d.deficit, 0.0f, 0.03f ), "P15dg.1 restore: the rate follows the row (USP 0.10 / crouched 0.08, Desert Eagle 0.12 / 0.096)" );
	AccuracyState whole, parts, wholeEdge, partsEdge;
	whole.deficit = parts.deficit = wholeEdge.deficit = partsEdge.deficit = 20.0f;
	AdvanceAccuracy( *awp, kNoOptic, false, whole, 2.0f, DUCK, 2.0f );
	for( int i = 0; i < 200; i++ )
		AdvanceAccuracy( *awp, kNoOptic, false, parts, 0.01f, DUCK, 0.01f );
	AdvanceAccuracy( *awp, kNoOptic, false, wholeEdge, 2.0f, DUCK, 1.0f );
	for( int i = 0; i < 200; i++ )
		AdvanceAccuracy( *awp, kNoOptic, false, partsEdge, 0.01f, DUCK, i >= 100 ? 0.01f : 0.0f );
	Check( Near( whole.deficit, parts.deficit, 0.02f ) && Near( whole.deficit, 5.0f, 0.02f ) && Near( wholeEdge.deficit, partsEdge.deficit, 0.02f ) && Near( wholeEdge.deficit, 11.667f, 0.03f ),
		"P15dg.1 restore: one step of 2 s equals 200 steps of 0.01 s within 0.02 points, the ready edge inside the step too" );
}

static void TestAccuracyStanceAndZoomClamp( void )
{
	const WeaponAccuracy *awp = AccuracyFor( WEAPON_AWP );
	AccuracyState s; MarkRested( s );
	const bool crouched = Near( Current( *awp, kNoOptic, false, s, DUCK ), 98.0f );
	const bool standAtOnce = Near( Current( *awp, kNoOptic, false, s, STILL ), 93.0f );
	AdvanceAccuracy( *awp, kNoOptic, false, s, 0.001f, STILL, 0.0f );
	Check( crouched && standAtOnce && Near( s.deficit, 5.0f ), "P15dg.1 stance: a crouched rested gun standing up shows max - 5 at once (deficit 5)" );
	MarkRested( s );
	Check( Near( Current( *awp, kAcog, false, s, DUCK ), 98.0f ) && Near( Current( *awp, kAcog, true, s, DUCK ), 100.0f ), "P15dg.1 zoom: zooming in raises the value by the bonus at once (capped at 100)" );
	const WeaponAccuracy *m4 = AccuracyFor( WEAPON_M4A1 );
	MarkRested( s );
	for( int i = 0; i < 20; i++ )
		ConsumeAccuracyShot( *m4, k16x, true, false, s, DUCK );
	const bool zoomedMin = Near( Current( *m4, k16x, true, s, DUCK ), 80.0f );
	Check( zoomedMin && Near( Current( *m4, k16x, false, s, DUCK ), 80.0f ) && Near( s.deficit, 20.0f, 0.01f ), "P15dg.1 zoom: unzooming after zoomed shots leaves the value at min (the deficit is clamped to cap - min)" );
	AdvanceAccuracy( *m4, k16x, false, s, 0.01f, DUCK, 0.0f );
	Check( Near( s.deficit, 10.0f, 0.01f ), "P15dg.1 zoom: the next advance clamps the stored deficit to the unzoomed cap - min" );
}

static void TestAccuracyBurst( void )
{
	const WeaponAccuracy *f = AccuracyFor( WEAPON_FAMASG2 );
	AccuracyState s; MarkRested( s );
	float v[3];
	for( int i = 0; i < 3; i++ ) { v[i] = ShotAccuracy( *f, kNoOptic, false, s, STILL ); ConsumeAccuracyShot( *f, kNoOptic, false, true, s, STILL ); }
	Check( Near( v[0], 80.0f ) && Near( v[1], 76.0f ) && Near( v[2], 76.0f ), "P15dg.1 burst: FAMAS Burst from standing rested 80, 76, 76 (4 per round, floor 76)" );
	MarkRested( s );
	for( int i = 0; i < 3; i++ ) { v[i] = ShotAccuracy( *f, kNoOptic, false, s, DUCK ); ConsumeAccuracyShot( *f, kNoOptic, false, true, s, DUCK ); }
	Check( Near( v[0], 85.0f ) && Near( v[1], 81.0f ) && Near( v[2], 77.0f ), "P15dg.1 burst: FAMAS Burst crouched rested 85, 81, 77" );
	MarkRested( s );
	for( int i = 0; i < 3; i++ ) { v[i] = ShotAccuracy( *f, kNoOptic, false, s, DUCK ); ConsumeAccuracyShot( *f, kNoOptic, false, false, s, DUCK ); }
	Check( Near( v[0], 85.0f ) && Near( v[1], 83.0f ) && Near( v[2], 81.0f ), "P15dg.1 burst: Semi and Full-Auto drop 2" );
	const WeaponAccuracy *p228 = AccuracyFor( WEAPON_P228 );
	MarkRested( s );
	for( int i = 0; i < 4; i++ )
		ConsumeAccuracyShot( *p228, kNoOptic, false, false, s, DUCK );
	Check( Near( s.deficit, 6.0f, 0.0001f ), "P15dg.1 burst: a 1.5-point drop (P228) accumulates exactly" );
}

static void TestRecoveredPercent( void )
{
	const WeaponAccuracy *awp = AccuracyFor( WEAPON_AWP ), *sg = AccuracyFor( WEAPON_SG552 );
	AccuracyState s;
	s.deficit = 5.0f;
	const bool best = Near( RecoveredPercent( *awp, kNoOptic, false, s, STILL ), 100.0f );
	s.deficit = 43.0f;
	const bool worst = Near( RecoveredPercent( *awp, kNoOptic, false, s, STILL ), 0.0f );
	s.deficit = 24.0f;
	const bool mid = Near( RecoveredPercent( *awp, kNoOptic, false, s, STILL ), 50.0f, 0.01f );
	s.deficit = 0.0f;
	Check( best && worst && mid && Near( RecoveredPercent( *awp, kNoOptic, false, s, DUCK ), 100.0f ), "P15dg.1 RecoveredPercent: 100 at the stance's best, 0 at min, linear between" );
	s.deficit = 5.0f;
	Check( Near( RecoveredPercent( *sg, kNoOptic, false, s, STILL ), 100.0f ), "P15dg.1 RecoveredPercent: 100 when the stance's best is at or below min (SG 552 standing)" );
}

static void TestReadySeconds( void )
{
	Check( Near( ReadySeconds( 0.5f, 0.05f, false ), 0.0f ) && Near( ReadySeconds( -0.02f, 0.05f, false ), 0.02f ) && Near( ReadySeconds( -1.0f, 0.05f, false ), 0.05f ) && Near( ReadySeconds( -1.0f, 0.05f, true ), 0.0f ),
		"P15dg.1 ReadySeconds: not ready 0, the part after the timer ran out, a long-ready step gives dt, a running burst 0" );
}

static void TestSpreadForPercent( void )
{
	Check( Near( SpreadForPercent( 100.0f ), 0.0f ) && Near( SpreadForPercent( 0.0f ), 0.25f ) && Near( SpreadForPercent( 85.0f ), 0.0375f ) && Near( SpreadForPercent( 93.0f ), 0.0175f )
		&& Near( SpreadForPercent( -20.0f ), 0.25f ) && Near( SpreadForPercent( 140.0f ), 0.0f ), "P15dg.1 SpreadForPercent: 100 -> 0, 0 -> 0.25, 85 -> 0.0375, 93 -> 0.0175, clamped" );
	AccuracyState s;
	Check( s.shots == 0 && Near( s.age, kAgeCap ) && RecoilShots( s ) == 0, "P15dg.1 state: a fresh instance is rested with no recoil shots" );
	const WeaponAccuracy *m4 = AccuracyFor( WEAPON_M4A1 );
	for( int i = 0; i < 20; i++ )
		ConsumeAccuracyShot( *m4, kNoOptic, false, false, s, STILL );
	const int full = RecoilShots( s );
	s.age = 0.4f + 0.0225f * 3.5f;
	Check( full == kRecoilShotsCap && RecoilShots( s ) == kRecoilShotsCap - 3, "P15dg.1 recoil: the shots-fired counter caps at 15 and decays 1 per 0.0225 s after 0.4 s" );
}

static void TestShotgunPatterns( void )
{
	const ShotgunPattern *m3 = PatternFor( WEAPON_M3 ), *xm = PatternFor( WEAPON_XM1014 ), *sb = PatternFor( WEAPON_SERBU );
	Check( m3 && xm && sb && Near( m3->cone, 0.0675f ) && Near( xm->cone, 0.0725f ) && Near( sb->cone, m3->cone ), "P15dg.1 shotgun patterns: M3 0.0675, XM1014 0.0725, Serbu = M3" );
	bool valid = true;
	for( const ShotgunPattern *p : { m3, xm, sb } )
	{
		const CrosshairParams o = crosshair_math::SanitizeGapModel( p->crosshair );
		valid = valid && o.gap == CrosshairGap::Range && Near( o.restRange, p->crosshair.restRange, 1e-3f ) && Near( o.shotRange, p->crosshair.shotRange, 1e-3f ) && Near( o.anchorGap, p->crosshair.anchorGap ) && Near( o.maxGap, p->crosshair.maxGap );
	}
	Check( valid && !PatternFor( WEAPON_M4A1 ) && !PatternFor( WEAPON_AWP ), "P15dg.1 shotgun patterns: every crosshair row is a valid Range row; a rifle has no pattern" );
	bool distinct = true;
	for( int pellet = 1; pellet <= 12; pellet++ )
		for( int part = 1; part <= 4; part++ )
			for( int a = 1; a <= 4; a++ )
				distinct = distinct && tf_pellets::AimSeed( 7u, a ) != tf_pellets::Seed( 7u, pellet, part );
	for( int a = 1; a <= 4; a++ )
		distinct = distinct && tf_pellets::AimSeed( 7u, a ) != tf_recoil::KickSeed( 7u );
	Check( distinct && tf_pellets::AimSeed( 7u, 1 ) == 1008u, "P15dg.1 shotgun patterns: AimSeed is clear of every pellet seed of 12 pellets and of KickSeed" );
}


static void AccuracySelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestAWPKick();
	TestCrosshairParams();
	TestCsKickBack();
	TestC4Accuracy();
	TestNoPartA();
	TestDragunovPunch();
	TestCsSniperPunch();
	TestWeaponAccuracyTable();	// P15dg.1
	TestWeaponAccuracyCoversGuns();
	TestMakeWeaponAccuracy();
	TestAccuracyCap();
	TestAccuracyShotSequence();
	TestAccuracyMovementPenalty();
	TestAccuracyRestore();
	TestAccuracyStanceAndZoomClamp();
	TestAccuracyBurst();
	TestRecoveredPercent();
	TestReadySeconds();
	TestSpreadForPercent();
	TestShotgunPatterns();
	gEngfuncs.Con_Printf( "tf_accuracy_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_Accuracy_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_accuracy_selftest", AccuracySelfTest_f );
}

#endif // TF_DEV_TESTS
