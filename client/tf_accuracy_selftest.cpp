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

// P11a: TEST-ONLY fixtures. These were the Counter-Strike profiles of the removed Half-Life weapons
// (Glock-18, Desert Eagle, MP5 Navy, M3). They exercise every archetype; no weapon uses them in the game.
namespace {
// HL's shotgun double/single spread ratio, VECTOR_CONE_DM_DOUBLESHOTGUN / VECTOR_CONE_DM_SHOTGUN
// (0.17365 / 0.08716). Used for the secondary resting spread (criterion 9).
constexpr float kShotgunSecondaryRatio = 0.17365f / 0.08716f;
constexpr float kM3Cone = 0.0675f;	// [RGD] wpn_m3.cpp:3
// TF extension factors, [CSC] crosshair rules (OQ-A1)
constexpr float kExtMove = 1.5f;
constexpr float kExtDuck = 0.5f;
constexpr float kExtAir = 2.0f;

constexpr Tier ScaleTier( const Tier &t, float k ) { return Tier{ t.air * k, t.move * k, t.duck * k, t.stand * k }; }

// Glock-18: semi-auto -> primary, burst -> secondary. [RGD] wpn_glock18.cpp:120-151
constexpr Profile kFixtureGlock18 = {
	ProfileKind::Pistol,
	{ 1.0f, 0.165f, 0.075f, 0.1f },		// primary: air, moving, ducking, standing
	{ 1.2f, 0.3f * 1.5f, 0.095f, 0.3f },	// secondary. moving = standing x1.5 is a TF EXTENSION (CS burst moving is 0.185, tighter than standing 0.3,
									// which breaks "moving is wider than standing"); air 1.2, ducking 0.095 and standing 0.3 are [RGD]
	0.6f, 0.9f, 0.325f, 0.275f,		// accMin accMax window rate  [RGD] wpn_glock18.cpp:178-186
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Glock-18"
};

// Desert Eagle -> Python. [RGD] wpn_deagle.cpp:78-90, :113-121
constexpr Profile kFixtureDeagle = {
	ProfileKind::Pistol,
	{ 1.5f, 0.25f, 0.115f, 0.13f },
	{ 1.5f, 0.25f, 0.115f, 0.13f },
	0.55f, 0.9f, 0.4f, 0.35f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Desert Eagle"
};

// MP5 Navy -> MP5 bullets. [RGD] wpn_mp5navy.cpp:72 (air 0.2 * acc), :76 (ground 0.04 * acc).
// moving 0.04 * 1.5 and ducking 0.04 * 0.5 are TF extensions (OQ-A1).
constexpr Profile kFixtureMP5Navy = {
	ProfileKind::Shots,
	{ 0.2f, 0.04f * kExtMove, 0.04f * kExtDuck, 0.04f },
	{ 0.2f, 0.04f * kExtMove, 0.04f * kExtDuck, 0.04f },
	0.0f, 0.0f, 0.0f, 0.0f,
	220.1f, 0.45f, 0.75f, 0.4f, 0.0225f, 15,	// [RGD] weapons.h:600, wpn_mp5navy.cpp:88-91, weapons.cpp:1124-1154
	"MP5 Navy"
};

// M3 -> Shotgun. [RGD] wpn_m3.cpp:3 fixed cone 0.0675, no state term and no sustained term (OQ-A4);
// moving, ducking and air factors are TF extensions (OQ-A1); secondary = primary * HL double/single ratio.
constexpr Tier kShotgunPrimary = { kM3Cone * kExtAir, kM3Cone * kExtMove, kM3Cone * kExtDuck, kM3Cone };
constexpr Profile kFixtureM3 = {
	ProfileKind::Fixed,
	kShotgunPrimary,
	ScaleTier( kShotgunPrimary, kShotgunSecondaryRatio ),
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"M3"
};
}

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

// fires `count` shots `interval` seconds apart, advancing the age in `steps` equal parts; returns the last spread
static float FireBurst( const Profile &p, FireMode m, State &s, const Movement &mv, int count, float interval, int steps, float *out = NULL )
{
	float last = 0.0f;
	for( int i = 0; i < count; i++ )
	{
		for( int k = 0; k < steps; k++ )
			AdvanceAge( s, interval / steps );
		last = ConsumeShot( p, m, s, mv );
		if( out )
			out[i] = last;
	}
	return last;
}

// After P11c the registry holds one weapon: the HK USP (id 16). Every other id has no profile.
static void TestGetProfile( void )
{
	bool othersNull = true;
	for( int i = 0; i < 32; i++ )
		if( i != WEAPON_HKUSP && i != WEAPON_COLTPYTHON && i != WEAPON_AWP && i != WEAPON_M3 && i != WEAPON_FAMASG2 && i != WEAPON_AUGA3 && i != WEAPON_AR10 && i != WEAPON_MP7 && i != WEAPON_P90 && i != WEAPON_DRAGUNOV && i != WEAPON_XM1014 && i != WEAPON_GLOCK18 && i != WEAPON_AK47 && i != WEAPON_MAC10 && GetProfile( i ) != NULL )	/* P14w (approved, D 8.2 class): id 29 is the MAC-10 */	/* P14v (approved, D 8.2 class): id 28 is the AK-47 */	/* P13b / P13c / P13d: ids 22, 23 and 24 are the MP7, the P90 and the Dragunov (NOT in D 8.1, flagged in the PR) */
			othersNull = false;
	Check( othersNull, "GetProfile ids 0..31 -> nullptr except 16 (USP), 17 (FAMAS G2), 18 (AWP), 19 (AUG A3), 20 (AR-10), 21 (M3), 22 (MP7), 23 (P90), 24 (Dragunov), 28 (AK-47), 29 (MAC-10) and 26 (Colt Python)" );
	const Profile *usp = GetProfile( WEAPON_HKUSP );
	Check( usp && usp->kind == ProfileKind::Pistol && !strcmp( usp->csName, "USP" ), "GetProfile 16 -> the USP, Pistol archetype" );
	Check( GetProfile( -1 ) == NULL && GetProfile( MAX_WEAPONS ) == NULL, "GetProfile -1 and MAX_WEAPONS -> nullptr" );
	Check( kFixtureGlock18.kind == ProfileKind::Pistol && kFixtureDeagle.kind == ProfileKind::Pistol
		&& kFixtureMP5Navy.kind == ProfileKind::Shots && kFixtureM3.kind == ProfileKind::Fixed, "fixtures keep the Pistol, Shots and Fixed archetypes" );
	DevSetProfileOverride( 7, &kFixtureM3 );
	Check( GetProfile( 7 ) == &kFixtureM3, "GetProfile dev override returns the override" );
	DevSetProfileOverride( 7, NULL );
	Check( GetProfile( 7 ) == NULL, "GetProfile dev override cleared -> nullptr" );
}

static void TestTierBase( void )
{
	const Profile &g = kFixtureGlock18;
	Movement airDuckFast = { false, true, 400.0f };
	Check( Near( TierBase( g, FireMode::Primary, AIR ), 1.0f ), "TierBase air" );
	Check( Near( TierBase( g, FireMode::Primary, airDuckFast ), 1.0f ), "TierBase air ignores duck and speed" );
	Check( Near( TierBase( g, FireMode::Primary, STILL ), 0.1f ), "TierBase still standing" );
	Check( Near( TierBase( g, FireMode::Primary, DUCK ), 0.075f ), "TierBase still ducking" );
	Movement s1 = { true, false, 1.0f };
	Check( Near( TierBase( g, FireMode::Primary, s1 ), 0.1f ), "TierBase speed 1 (t = 0)" );
	Movement s05 = { true, false, 0.5f };
	Check( Near( TierBase( g, FireMode::Primary, s05 ), 0.1f ), "TierBase speed 0.5 (below dead zone)" );
	Movement half = { true, false, 74.25f };	// half of kRunRef 147.5: ( 74.25 - 1 ) / 146.5 = 0.5 (59.5 of 118 before the 25 % raise)
	Check( Near( TierBase( g, FireMode::Primary, half ), 0.1f + ( 0.165f - 0.1f ) * 0.5f ), "TierBase speed 74.25 (t = 0.5)" );
	Movement s250 = { true, false, 250.0f }, s400 = { true, false, 400.0f };
	Check( Near( TierBase( g, FireMode::Primary, s250 ), 0.165f ), "TierBase speed 250 (t = 1)" );
	Check( Near( TierBase( g, FireMode::Primary, s400 ), 0.165f ), "TierBase speed 400 (clamped)" );
	Movement duckRun = { true, true, 300.0f }, duckHalf = { true, true, 74.25f };
	Check( Near( TierBase( g, FireMode::Primary, duckRun ), 0.165f ), "TierBase ducking + running reaches move tier" );
	Check( Near( TierBase( g, FireMode::Primary, duckHalf ), 0.075f + ( 0.165f - 0.075f ) * 0.5f ), "TierBase ducking + moving blends from duck" );
	Check( Near( TierBase( g, FireMode::Secondary, STILL ), 0.3f ), "TierBase secondary uses the secondary tier" );
	Check( Near( SpeedBlend( 1.0f ), 0.0f ) && Near( SpeedBlend( 250.0f ), 1.0f ) && Near( SpeedBlend( 999.0f ), 1.0f ), "SpeedBlend bounds" );
}

static void TestNextAccuracyPistol( void )
{
	const Profile &g = kFixtureGlock18;
	State s;
	ResetState( g, s );
	Check( Near( NextAccuracy( g, s ), 0.9f ), "NextAccuracy pistol: first shot after reset = accMax" );
	s.accuracy = 0.1f; s.age = 0.0f;
	Check( Near( NextAccuracy( g, s ), 0.6f ), "NextAccuracy pistol: below min clamps to accMin" );
	s.accuracy = 0.5f; s.age = 0.2f;	// 0.5 + 0.275 * 0.2 = 0.555 -> clamped to 0.6
	Check( Near( NextAccuracy( g, s ), 0.6f ), "NextAccuracy pistol: still below min after 0.2 s" );
	s.accuracy = 0.6f; s.age = 0.5f;	// 0.6 + 0.1375 = 0.7375
	Check( Near( NextAccuracy( g, s ), 0.7375f ), "NextAccuracy pistol: partial age is linear" );
	s.age = 9.0f;
	Check( Near( NextAccuracy( g, s ), 0.9f ), "NextAccuracy pistol: long age clamps to accMax" );
	const Profile &py = kFixtureDeagle;
	ResetState( py, s );
	Check( Near( NextAccuracy( py, s ), 0.9f ), "NextAccuracy python: first shot = accMax" );
	s.accuracy = 0.1f; s.age = 0.0f;
	Check( Near( NextAccuracy( py, s ), 0.55f ), "NextAccuracy python: floor is 0.55" );
}

static void TestNextAccuracyShots( void )
{
	const Profile &m = kFixtureMP5Navy;
	State s;
	ResetState( m, s );
	Check( Near( NextAccuracy( m, s ), 0.0f ), "NextAccuracy shots: kEff 0 -> 0 (first shot perfect)" );
	s.shots = 5; s.age = 0.39f;
	Check( Near( NextAccuracy( m, s ), 0.45f + 25.0f / 220.1f ), "NextAccuracy shots: age < 0.4 no decay" );
	s.age = 0.47f;	// (0.47 - 0.4) / 0.0225 = 3.11 -> 3 fewer
	Check( Near( NextAccuracy( m, s ), 0.45f + 4.0f / 220.1f ), "NextAccuracy shots: 3 decayed after 0.47 s" );
	s.age = 5.0f;
	Check( Near( NextAccuracy( m, s ), 0.0f ), "NextAccuracy shots: decay below 0 -> 0" );
	s.shots = 9; s.age = 0.0f;
	Check( Near( NextAccuracy( m, s ), 0.75f ), "NextAccuracy shots: cap 0.75 at k = 9" );
	s.shots = 15;
	Check( Near( NextAccuracy( m, s ), 0.75f ), "NextAccuracy shots: cap 0.75 at k = 15" );
	s.shots = 8;
	Check( Near( NextAccuracy( m, s ), 0.45f + 64.0f / 220.1f ), "NextAccuracy shots: k = 8 below cap" );
	const Profile &sg = kFixtureM3;
	ResetState( sg, s );
	Check( Near( NextAccuracy( sg, s ), 1.0f ), "NextAccuracy fixed -> 1" );
}

static void TestConsumeShot( void )
{
	const Profile &g = kFixtureGlock18;
	State s;
	ResetState( g, s );
	float before = NextSpread( g, FireMode::Primary, s, STILL );
	float spread = ConsumeShot( g, FireMode::Primary, s, STILL );
	Check( Near( spread, before ) && Near( spread, 0.01f ), "ConsumeShot pistol: spread equals NextSpread, resting 0.0100" );
	Check( Near( s.accuracy, Quantize( 0.9f - 0.325f * 0.275f ), 0.0005f ) && s.age == 0.0f, "ConsumeShot pistol: stores accNext - W*K, age 0" );

	const Profile &m = kFixtureMP5Navy;
	ResetState( m, s );
	Check( Near( ConsumeShot( m, FireMode::Primary, s, STILL ), 0.0f ) && s.shots == 1 && s.age == 0.0f, "ConsumeShot shots: first shot 0, shots = 1" );
	s.shots = 15; s.age = 0.0f;
	ConsumeShot( m, FireMode::Primary, s, STILL );
	Check( s.shots == 15, "ConsumeShot shots: capped at 15" );
	s.shots = 3; s.age = 0.47f;
	ConsumeShot( m, FireMode::Primary, s, STILL );
	Check( s.shots == 1, "ConsumeShot shots: stores kEff + 1 after decay" );

	const Profile &sg = kFixtureM3;
	ResetState( sg, s );
	State copy = s;
	ConsumeShot( sg, FireMode::Primary, s, STILL );
	Check( memcmp( &copy, &s, sizeof( State )) == 0, "ConsumeShot fixed: state untouched" );
}

static void TestProfileTable( void )
{
	const Profile &g = kFixtureGlock18, &py = kFixtureDeagle;
	const Profile &m = kFixtureMP5Navy, &sg = kFixtureM3;
	State s;

	// resting (first shot after reset) and maximum (accuracy at accMin)
	ResetState( g, s );
	Check( Near( NextSpread( g, FireMode::Primary, s, STILL ), 0.0100f ) && Near( NextSpread( g, FireMode::Primary, s, DUCK ), 0.0075f )
		&& Near( NextSpread( g, FireMode::Primary, s, RUN ), 0.0165f ) && Near( NextSpread( g, FireMode::Primary, s, AIR ), 0.1000f ), "table: Glock primary resting" );
	Check( Near( NextSpread( g, FireMode::Secondary, s, STILL ), 0.0300f ) && Near( NextSpread( g, FireMode::Secondary, s, DUCK ), 0.0095f )
		&& Near( NextSpread( g, FireMode::Secondary, s, RUN ), 0.0450f ) && Near( NextSpread( g, FireMode::Secondary, s, AIR ), 0.1200f ), "table: Glock secondary resting (moving is the TF extension x1.5)" );
	s.accuracy = 0.0f; s.age = 0.0f;	// clamps to accMin 0.6
	Check( Near( NextSpread( g, FireMode::Primary, s, STILL ), 0.0400f ) && Near( NextSpread( g, FireMode::Primary, s, DUCK ), 0.0300f )
		&& Near( NextSpread( g, FireMode::Primary, s, RUN ), 0.0660f ) && Near( NextSpread( g, FireMode::Primary, s, AIR ), 0.4000f ), "table: Glock primary maximum" );
	Check( Near( NextSpread( g, FireMode::Secondary, s, STILL ), 0.1200f ) && Near( NextSpread( g, FireMode::Secondary, s, DUCK ), 0.0380f )
		&& Near( NextSpread( g, FireMode::Secondary, s, RUN ), 0.1800f ) && Near( NextSpread( g, FireMode::Secondary, s, AIR ), 0.4800f ), "table: Glock secondary maximum" );

	ResetState( py, s );
	Check( Near( NextSpread( py, FireMode::Primary, s, STILL ), 0.0130f ) && Near( NextSpread( py, FireMode::Primary, s, DUCK ), 0.0115f )
		&& Near( NextSpread( py, FireMode::Primary, s, RUN ), 0.0250f ) && Near( NextSpread( py, FireMode::Primary, s, AIR ), 0.1500f ), "table: Python resting" );
	s.accuracy = 0.0f; s.age = 0.0f;
	Check( Near( NextSpread( py, FireMode::Primary, s, STILL ), 0.0585f ) && Near( NextSpread( py, FireMode::Primary, s, DUCK ), 0.05175f )
		&& Near( NextSpread( py, FireMode::Primary, s, RUN ), 0.1125f ) && Near( NextSpread( py, FireMode::Primary, s, AIR ), 0.6750f ), "table: Python maximum" );

	// MP5 ground: 0 then 0.0182 .. 0.0296, then 0.0300 from the 10th shot
	const float mp5Expect[] = { 0.0f, 0.0182f, 0.0187f, 0.0196f, 0.0209f, 0.0225f, 0.0245f, 0.0269f, 0.0296f, 0.0300f, 0.0300f };
	bool ok = true;
	ResetState( m, s );
	for( int i = 0; i < 11; i++ )
	{
		float sp = NextSpread( m, FireMode::Primary, s, STILL );
		if( !Near( sp, mp5Expect[i], 0.00006f ))
			ok = false;
		s.shots = i + 1 > 15 ? 15 : i + 1;
		s.age = 0.0f;
	}
	Check( ok, "table: MP5 ground spread by shot 0..10" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, FireMode::Primary, s, AIR ), 0.1500f ) && Near( NextSpread( m, FireMode::Primary, s, RUN ), 0.0450f )
		&& Near( NextSpread( m, FireMode::Primary, s, DUCK ), 0.0150f ), "table: MP5 maximum air 0.15, TF moving 0.045, ducking 0.015" );
	ResetState( m, s );
	s.shots = 1; s.age = 0.0f;
	Check( Near( NextSpread( m, FireMode::Primary, s, AIR ), 5.0f * 0.0182f, 0.0003f ), "table: MP5 air is x5 of ground" );

	ResetState( sg, s );
	Check( Near( NextSpread( sg, FireMode::Primary, s, STILL ), 0.0675f ) && Near( NextSpread( sg, FireMode::Secondary, s, STILL ), 0.1345f, 0.0002f ), "table: Shotgun resting primary 0.0675, secondary 0.1345" );
	float ratio = NextSpread( sg, FireMode::Secondary, s, STILL ) / NextSpread( sg, FireMode::Primary, s, STILL );
	Check( Near( ratio, 1.992f, 0.001f ), "table: Shotgun secondary/primary ratio 1.992 (criterion 9)" );
	Check( Near( NextSpread( sg, FireMode::Primary, s, RUN ), 0.10125f ) && Near( NextSpread( sg, FireMode::Primary, s, DUCK ), 0.03375f )
		&& Near( NextSpread( sg, FireMode::Primary, s, AIR ), 0.1350f ), "table: Shotgun TF extension moving x1.5, ducking x0.5, air x2" );
	Check( Near( NextSpread( sg, FireMode::Secondary, s, RUN ) / NextSpread( sg, FireMode::Primary, s, RUN ), ratio, 0.0005f )
		&& Near( NextSpread( sg, FireMode::Secondary, s, AIR ) / NextSpread( sg, FireMode::Primary, s, AIR ), ratio, 0.0005f ), "table: Shotgun secondary keeps its ratio in every state" );

	// criterion 8: Glock secondary > primary in every tier at resting accuracy
	ResetState( g, s );
	const Movement states[4] = { STILL, DUCK, RUN, AIR };
	bool secWider = true;
	for( int i = 0; i < 4; i++ )
		if( !( NextSpread( g, FireMode::Secondary, s, states[i] ) > NextSpread( g, FireMode::Primary, s, states[i] )))
			secWider = false;
	Check( secWider, "table: Glock secondary > primary in all four tiers (criterion 8)" );

	// criteria 2-4 ordering at resting accuracy for the pistols and the shotgun, on the second shot for MP5
	const Profile *profs[4] = { &g, &py, &m, &sg };
	bool order = true;
	for( int i = 0; i < 4; i++ )
	{
		ResetState( *profs[i], s );
		if( profs[i]->kind == ProfileKind::Shots ) { s.shots = 1; s.age = 0.0f; }
		float duck = NextSpread( *profs[i], FireMode::Primary, s, DUCK );
		float stand = NextSpread( *profs[i], FireMode::Primary, s, STILL );
		Movement walkMv = { true, false, 96.0f };
		float walk = NextSpread( *profs[i], FireMode::Primary, s, walkMv );
		float run = NextSpread( *profs[i], FireMode::Primary, s, RUN );
		float air = NextSpread( *profs[i], FireMode::Primary, s, AIR );
		if( !( duck < stand && stand < walk && walk < run && run < air ))
			order = false;
	}
	Check( order, "table: crouched < standing < walking < running < airborne for every weapon (criteria 2-4)" );
	// same ordering for the Glock secondary tiers
	{
		ResetState( g, s );
		Movement walkMv = { true, false, 96.0f };
		float duck = NextSpread( g, FireMode::Secondary, s, DUCK ), stand = NextSpread( g, FireMode::Secondary, s, STILL );
		float walk = NextSpread( g, FireMode::Secondary, s, walkMv ), run = NextSpread( g, FireMode::Secondary, s, RUN );
		float air = NextSpread( g, FireMode::Secondary, s, AIR );
		Check( duck < stand && stand < walk && walk < run && run < air && Near( run, stand * 1.5f ), "table: Glock secondary crouched < standing < walking < running < airborne, running = standing x1.5" );
	}
}

static void TestSequences( void )
{
	const Profile &g = kFixtureGlock18, &py = kFixtureDeagle, &m = kFixtureMP5Navy;
	State s;
	float out[40];

	// Glock secondary 10 shots at 0.2 s
	ResetState( g, s );
	FireBurst( g, FireMode::Secondary, s, STILL, 10, 0.2f, 1, out );
	Check( Near( out[0], 0.03f ) && out[9] > out[8] && Near( out[9], 0.12f, 0.0005f ), "sequence: Glock secondary reaches the 0.1200 maximum by shot 10" );
	bool mono = true;
	for( int i = 1; i < 10; i++ )
		if( out[i] < out[i - 1] - 0.0001f ) mono = false;
	Check( mono, "sequence: Glock secondary spread rises monotonically" );
	State rec = s;
	AdvanceAge( rec, 1.42f );
	Check( Near( NextAccuracy( g, rec ), 0.9f, 0.002f ), "sequence: Glock recovers to 0.9 at 1.42 s" );
	rec = s;
	AdvanceAge( rec, 0.7f );
	float partial = NextAccuracy( g, rec );
	Check( partial > 0.6f + 0.05f && partial < 0.9f - 0.05f, "sequence: Glock partial recovery at 0.7 s is partial" );

	// Glock primary 17 shots at 0.3 s: widens, never reaches the maximum in a magazine (OQ-A2)
	ResetState( g, s );
	FireBurst( g, FireMode::Primary, s, STILL, 17, 0.3f, 1, out );
	mono = true;
	for( int i = 1; i < 17; i++ )
		if( out[i] < out[i - 1] - 0.00005f ) mono = false;
	Check( mono && out[16] > out[0] + 0.005f && out[16] < 0.0400f, "sequence: Glock primary widens slightly, below the maximum within a magazine (OQ-A2)" );

	// Python at 0.75 s stays at the resting spread (OQ-A2)
	ResetState( py, s );
	FireBurst( py, FireMode::Primary, s, STILL, 6, 0.75f, 1, out );
	bool flat = true;
	for( int i = 0; i < 6; i++ )
		if( !Near( out[i], 0.013f, 0.00005f ) ) flat = false;
	Check( flat, "sequence: Python at 0.75 s stays at 0.0130 (OQ-A2)" );
	// Python fired at 0.2 s does widen
	ResetState( py, s );
	FireBurst( py, FireMode::Primary, s, STILL, 3, 0.2f, 1, out );
	Check( out[2] > out[0], "sequence: Python widens when fired faster than 0.4 s apart" );

	// MP5 30 shots at 0.1 s
	ResetState( m, s );
	FireBurst( m, FireMode::Primary, s, STILL, 30, 0.1f, 1, out );
	Check( Near( out[0], 0.0f ) && Near( out[29], 0.03f, 0.00005f ) && Near( out[9], 0.03f, 0.00005f ), "sequence: MP5 30 shots hit the 0.0300 cap from the 10th shot" );
	State hold = s;
	AdvanceAge( hold, 0.2f );
	Check( Near( NextSpread( m, FireMode::Primary, hold, STILL ), 0.03f, 0.00005f ), "sequence: MP5 0.2 s pause is unchanged" );
	hold = s;
	AdvanceAge( hold, 0.6f );	// (0.6 - 0.4) / 0.0225 = 8.9 -> 8 decayed, kEff 7
	Check( Near( NextSpread( m, FireMode::Primary, hold, STILL ), 0.0269f, 0.00006f ), "sequence: MP5 0.6 s pause is partial (kEff 7, 0.0269)" );
	hold = s;
	AdvanceAge( hold, 0.8f );	// 17 decayed >= 15 -> resting
	Check( Near( NextSpread( m, FireMode::Primary, hold, STILL ), 0.0f ), "sequence: MP5 0.8 s pause is resting (spread 0)" );
}

static void TestFrameRate( void )
{
	const Profile &g = kFixtureGlock18, &m = kFixtureMP5Navy;
	const int stepsPerInterval[] = { 3, 6, 14, 100 };	// 0.1 s split as 1/30 .. 1/1000 s frames (rounded to whole steps)
	float refG[10], refM[10], g2[10], m2[10];
	bool okG = true, okM = true;
	for( int v = 0; v < 4; v++ )
	{
		State sg, sm;
		ResetState( g, sg );
		ResetState( m, sm );
		FireBurst( g, FireMode::Secondary, sg, STILL, 10, 0.2f, stepsPerInterval[v], v == 0 ? refG : g2 );
		FireBurst( m, FireMode::Primary, sm, STILL, 10, 0.1f, stepsPerInterval[v], v == 0 ? refM : m2 );
		if( v == 0 )
			continue;
		for( int i = 0; i < 10; i++ )
		{
			if( fabsf( g2[i] - refG[i] ) > 0.0011f ) okG = false;
			if( fabsf( m2[i] - refM[i] ) > 0.000001f ) okM = false;
		}
	}
	Check( okG, "frame rate: Glock secondary burst identical across 30/60/144/1000 Hz stepping (0.001)" );
	Check( okM, "frame rate: MP5 burst identical across 30/60/144/1000 Hz stepping (1e-6)" );
}

// P11c: the HK USP profile (CS USP, unsilenced), [RGD] wpn_usp.cpp. Cell values from design 3.1.
static void TestUSP( void )
{
	const Profile &u = *GetProfile( WEAPON_HKUSP );
	State s;
	ResetState( u, s );
	Check( Near( NextSpread( u, FireMode::Primary, s, STILL ), 0.0080f ) && Near( NextSpread( u, FireMode::Primary, s, DUCK ), 0.0064f )
		&& Near( NextSpread( u, FireMode::Primary, s, RUN ), 0.0180f ) && Near( NextSpread( u, FireMode::Primary, s, AIR ), 0.0960f ), "USP resting: stand 0.0080, duck 0.0064, move 0.0180, air 0.0960" );
	s.accuracy = 0.0f; s.age = 0.0f;	// clamps to accMin 0.6
	Check( Near( NextSpread( u, FireMode::Primary, s, STILL ), 0.0400f ) && Near( NextSpread( u, FireMode::Primary, s, DUCK ), 0.0320f )
		&& Near( NextSpread( u, FireMode::Primary, s, RUN ), 0.0900f ) && Near( NextSpread( u, FireMode::Primary, s, AIR ), 0.4800f ), "USP maximum: stand 0.0400, duck 0.0320, move 0.0900, air 0.4800" );
	Check( Near( NextSpread( u, FireMode::Secondary, s, STILL ), NextSpread( u, FireMode::Primary, s, STILL ))
		&& Near( NextSpread( u, FireMode::Secondary, s, AIR ), NextSpread( u, FireMode::Primary, s, AIR )), "USP secondary tier equals primary (one bullet mode)" );

	// sustained fire at the fastest CS rate, one press every 0.15 s, standing
	const float expect[] = { 0.0080f, 0.0121f, 0.0162f, 0.0203f, 0.0244f, 0.0285f, 0.0326f, 0.0367f, 0.0400f, 0.0400f };
	float out[10];
	ResetState( u, s );
	FireBurst( u, FireMode::Primary, s, STILL, 10, 0.15f, 1, out );
	bool seqOk = true;
	for( int i = 0; i < 10; i++ )
		if( !Near( out[i], expect[i], 0.0002f ))
			seqOk = false;
	Check( seqOk, "USP 10 shots at 0.15 s: 0.0080 ... 0.0367, then 0.0400 from the 9th" );

	// recovery after a 9-shot burst: 1.464 s to rest
	ResetState( u, s );
	FireBurst( u, FireMode::Primary, s, STILL, 9, 0.15f, 1 );
	State half = s, full = s;
	AdvanceAge( half, 0.732f );
	AdvanceAge( full, 1.464f );
	float partial = NextSpread( u, FireMode::Primary, half, STILL );
	Check( partial > 0.0085f && partial < 0.0395f, "USP recovery at 0.732 s is partial" );
	Check( Near( NextSpread( u, FireMode::Primary, full, STILL ), 0.0080f, 0.0002f ), "USP recovery at 1.464 s is resting (0.0080)" );

	// frame rate independence: the same burst stepped in 1/30, 1/60, 1/144 and 1/1000 s frames
	const int stepsPerInterval[] = { 5, 9, 22, 150 };	// 0.15 s split in whole steps
	float ref[10], other[10];
	bool fpsOk = true;
	for( int v = 0; v < 4; v++ )
	{
		ResetState( u, s );
		FireBurst( u, FireMode::Primary, s, STILL, 10, 0.15f, stepsPerInterval[v], v == 0 ? ref : other );
		if( v == 0 )
			continue;
		for( int i = 0; i < 10; i++ )
			if( fabsf( other[i] - ref[i] ) > 0.001f )
				fpsOk = false;
	}
	Check( fpsOk, "USP burst identical across 30/60/144/1000 Hz stepping (0.001)" );
}

// P11i/P11m: the Colt Python. Rest cone = Half-Life weapon_357 (0.00873); P11m adds a real per-shot penalty (human, 2026-11-29)
static void TestColtPython( void )
{
	const Profile *pp = GetProfile( WEAPON_COLTPYTHON );
	Check( pp && pp->kind == ProfileKind::Pistol && !strcmp( pp->csName, "Colt Python" ), "GetProfile 26 -> the Colt Python, Pistol archetype (rest cone HL weapon_357)" );
	if( !pp )
		return;
	const Profile &c = *pp;
	Check( c.accMin == 0.625f && c.accMax == 0.875f && c.window == 1.0f && c.rate == 0.5f && COLTPYTHON_ACC_MAX == 0.875f && COLTPYTHON_ACC_MIN == 0.625f
		&& COLTPYTHON_RECOVERY_RATE == 0.5f && COLTPYTHON_RECOVERY_TIME == 1.0f, "Colt profile numbers: accMin 0.625, accMax 0.875, window 1.0, rate 0.5" );
	const float k = COLTPYTHON_CONE;
	State s;
	ResetState( c, s );
	// the rested spread is EXACTLY the HL cone, and no tier differs (no movement, ducking or jump term)
	Check( NextSpread( c, FireMode::Primary, s, STILL ) == k && NextSpread( c, FireMode::Primary, s, DUCK ) == k && NextSpread( c, FireMode::Primary, s, RUN ) == k
		&& NextSpread( c, FireMode::Primary, s, AIR ) == k && NextSpread( c, FireMode::Secondary, s, STILL ) == k, "Colt resting: stand, duck, move, air and secondary are exactly 0.00873" );
	float out[6];
	ResetState( c, s );
	FireBurst( c, FireMode::Primary, s, STILL, 6, 0.75f, 1, out );
	Check( out[0] == k && Near( out[1], 2.0f * k, 1e-6f ) && Near( out[2], 3.0f * k, 1e-6f ) && Near( out[3], 3.0f * k, 1e-6f )
		&& Near( out[4], 3.0f * k, 1e-6f ) && Near( out[5], 3.0f * k, 1e-6f ), "Colt 6 shots at 0.75 s: 1x, 2x, 3x, then the 3x cap (0.00873 / 0.01746 / 0.02619)" );
	bool rising = true;
	for( int n = 1; n < 6; n++ )
		if( out[n] < out[n - 1] )
			rising = false;
	Check( rising, "Colt burst spreads never decrease" );

	// recovery after one shot, then after three
	ResetState( c, s );
	ConsumeShot( c, FireMode::Primary, s, STILL );
	const float ages1[] = { 0.0f, 0.5f, 0.75f, 1.0f };
	const float want1[] = { 3.0f * k, 3.0f * k, 2.0f * k, k };
	bool rec1 = true;
	for( int n = 0; n < 4; n++ )
	{
		State t = s;
		AdvanceAge( t, ages1[n] );
		const float got = NextSpread( c, FireMode::Primary, t, STILL );
		if( n == 3 ? got != k : !Near( got, want1[n], 1e-6f ))
			rec1 = false;
	}
	Check( rec1, "Colt after 1 shot: age 0 / 0.5 / 0.75 / 1.0 s -> 3x / 3x / 2x / exactly rest" );
	ResetState( c, s );
	FireBurst( c, FireMode::Primary, s, STILL, 3, 0.75f, 1 );
	const float ages3[] = { 1.0f, 1.25f, 1.5f };
	const float want3[] = { 3.0f * k, 2.0f * k, k };
	bool rec3 = true;
	for( int n = 0; n < 3; n++ )
	{
		State t = s;
		AdvanceAge( t, ages3[n] );
		const float got = NextSpread( c, FireMode::Primary, t, STILL );
		if( n == 2 ? got != k : !Near( got, want3[n], 1e-6f ))
			rec3 = false;
	}
	Check( rec3, "Colt after 3 shots: age 1.0 / 1.25 / 1.5 s -> 3x / 2x / exactly rest" );
	ResetState( c, s );
	FireBurst( c, FireMode::Primary, s, STILL, 6, 0.75f, 1 );
	AdvanceAge( s, 1.5f );
	Check( ConsumeShot( c, FireMode::Primary, s, STILL ) == k, "Colt first shot after recovery from a 6-shot burst is exactly 0.00873" );
	ResetState( c, s );
	ConsumeShot( c, FireMode::Primary, s, STILL );
	AdvanceAge( s, 0.9f );
	const float part = NextSpread( c, FireMode::Primary, s, STILL );
	Check( part > k && part < 2.0f * k, "Colt shot part-way through recovery (0.9 s): wider than rest, narrower than 2x" );

	// fast fire while moving reaches the cap and never exceeds it; secondary equals primary
	ResetState( c, s );
	FireBurst( c, FireMode::Primary, s, RUN, 6, 0.1f, 1, out );
	bool capped = true;
	for( int n = 0; n < 6; n++ )
		if( out[n] > 3.0f * k + 1e-6f )
			capped = false;
	Check( Near( out[5], 3.0f * k, 1e-6f ) && capped && Near( NextSpread( c, FireMode::Secondary, s, AIR ), NextSpread( c, FireMode::Primary, s, AIR ), 1e-9f ),
		"Colt fast fire while moving reaches the 3x cap and never exceeds it; secondary equals primary" );

	// movement off: in the 2x state every movement tier is equal
	ResetState( c, s );
	ConsumeShot( c, FireMode::Primary, s, STILL );
	AdvanceAge( s, 0.75f );
	const Movement walk = { true, false, 96.0f };
	const float two = NextSpread( c, FireMode::Primary, s, STILL );
	Check( Near( two, 2.0f * k, 1e-6f ) && NextSpread( c, FireMode::Primary, s, DUCK ) == two && NextSpread( c, FireMode::Primary, s, RUN ) == two
		&& NextSpread( c, FireMode::Primary, s, walk ) == two && NextSpread( c, FireMode::Primary, s, AIR ) == two, "Colt 2x state: standing, ducking, walking, running and jumping give the same spread" );

	// frame rate independence
	const int steps[] = { 23, 45, 108, 750 };
	float ref[6], other[6];
	ResetState( c, s );
	FireBurst( c, FireMode::Primary, s, STILL, 6, 0.75f, 1, ref );
	bool fpsOk = true;
	for( int v = 0; v < 4; v++ )
	{
		ResetState( c, s );
		FireBurst( c, FireMode::Primary, s, STILL, 6, 0.75f, steps[v], other );
		for( int n = 0; n < 6; n++ )
			if( fabsf( other[n] - ref[n] ) > 0.0001f )
				fpsOk = false;
	}
	Check( fpsOk, "Colt burst within 0.0001 across 30/60/144/1000 Hz stepping" );

	// prediction round trip: what the server writes (+0.0004 against the x1000 truncation) and the client reads
	ResetState( c, s );
	bool predOk = true;
	for( int shot = 0; shot < 3; shot++ )
	{
		ConsumeShot( c, FireMode::Primary, s, STILL );
		const float ageList[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
		for( int n = 0; n < 5; n++ )
		{
			State server = s;
			AdvanceAge( server, ageList[n] );
			State client;
			client.accuracy = Quantize( floorf(( server.accuracy + 0.0004f ) * 1000.0f ) / 1000.0f );
			client.shots = server.shots;
			client.age = floorf(( server.age + 0.0004f ) * 1000.0f ) / 1000.0f;
			if( fabsf( NextSpread( c, FireMode::Primary, client, STILL ) - NextSpread( c, FireMode::Primary, server, STILL )) > 0.0001f )
				predOk = false;
			if( n == 0 && client.accuracy != server.accuracy )
				predOk = false;	// exact at the cadence points
		}
		AdvanceAge( s, 0.75f );
	}
	Check( predOk, "Colt prediction round trip: client spread within 0.0001 of the server's after each of 3 quick shots" );
	Check( COLTPYTHON_CONE == 0.00873f && COLTPYTHON_PUNCH_X == -10.0f && COLTPYTHON_CYCLE_TIME == 0.75f, "Colt HL constants: cone 0.00873, punch -10, cycle 0.75 s" );
}

static void TestHelpers( void )
{
	State s = { 0.5f, 0, 9.5f };
	AdvanceAge( s, -1.0f );
	Check( Near( s.age, 9.5f ), "AdvanceAge negative ignored" );
	AdvanceAge( s, 0.0f );
	Check( Near( s.age, 9.5f ), "AdvanceAge zero ignored" );
	AdvanceAge( s, 5.0f );
	Check( Near( s.age, kAgeCap ), "AdvanceAge caps at 10" );
	Check( Near( Quantize( 0.12345f ), 0.123f, 0.00001f ), "Quantize 0.12345 -> 0.123" );
	Check( Near( Quantize( 0.12355f ), 0.124f, 0.00001f ), "Quantize 0.12355 -> 0.124" );
	Check( Near( Quantize( Quantize( 0.12355f )), Quantize( 0.12355f ), 0.000001f ), "Quantize idempotent" );

	State r;
	ResetState( kFixtureGlock18, r );
	Check( Near( r.accuracy, 0.9f ) && r.shots == 0 && Near( r.age, kAgeCap ), "ResetState pistol" );
	ResetState( kFixtureMP5Navy, r );
	Check( Near( r.accuracy, 0.0f ) && r.shots == 0 && Near( r.age, kAgeCap ), "ResetState shots" );
	ResetState( kFixtureM3, r );
	Check( r.shots == 0 && Near( r.age, kAgeCap ), "ResetState fixed" );

	Movement walk = { true, false, 96.0f }, slow = { true, false, 0.5f };
	Check( !strcmp( TierName( AIR ), "air" ) && !strcmp( TierName( RUN ), "move" ) && !strcmp( TierName( walk ), "walk" )
		&& !strcmp( TierName( DUCK ), "duck" ) && !strcmp( TierName( STILL ), "stand" ) && !strcmp( TierName( slow ), "stand" ), "TierName all tiers" );
}

// P11o, reworked by P12g: the AWP profile (Settle archetype; the Primary tiers are the scoped settled values, the Secondary tiers the
// unscoped ones = scoped + 0.08). Settled = age >= 2.45 s (State::age = kAgeCap after ResetState of a fresh state).
static State At( float age ) { State s = { 0.0f, 0, age }; return s; }
static const Movement STAND0 = { true, false, 0.0f };
static const Movement DUCK0 = { true, true, 0.0f };
static const Movement S5 = { true, false, 5.0f };
static const Movement S10 = { true, false, 10.0f };
// real speeds (2026-12-05): the sniper blend is 10 -> 80 u/s (was 10 -> 150), so each P12g test speed v became 10 + ( v - 10 ) / 2 with the same blend and spread
static const Movement S80 = { true, false, 45.0f };	// was 80 (the blend midpoint)
static const Movement CW50 = { true, true, 30.0f };	// was 50
static const Movement M150 = { true, false, 80.0f };	// was 150 (the move speed)
static const Movement M200 = { true, false, 105.0f };	// was 200
static const Movement M250 = { true, false, 130.0f };	// was 250
static const Movement M300 = { true, false, 155.0f };	// was 300
static float Sp( const Profile &a, FireMode m, float age, const Movement &mv ) { return NextSpread( a, m, At( age ), mv ); }

static void TestAWP( void )
{
	const Profile *pp = GetProfile( WEAPON_AWP );
	Check( pp && pp->kind == ProfileKind::Settle && !strcmp( pp->csName, "AWP" ), "GetProfile 18 -> the AWP, Settle archetype" );
	if( !pp )
		return;
	const Profile &a = *pp;
	State s = { 0.9f, 0, kAgeCap };	// a fresh weapon, as the context constructor builds it (settled)
	ResetState( a, s );
	const Movement WALK125 = { true, false, 67.5f };
	auto acc = []( float spread ) { return 1.0f - spread / 0.25f; };	// P12g A1: accuracy = 1 - spread / 0.25
	// P15dd.3 Q1 (human 2027-01-02): zoomed with the ACOG (Primary) 85 / 85 / 72 %, not zoomed (Secondary, the Default AWP) 75 / 75 / 62 %, air 0.85 / 0.875
	Check( Near( NextSpread( a, FireMode::Primary, s, STILL ), 0.0375f ) && Near( NextSpread( a, FireMode::Primary, s, DUCK ), 0.0375f )
		&& Near( NextSpread( a, FireMode::Primary, s, RUN ), 0.07f ) && Near( NextSpread( a, FireMode::Primary, s, AIR ), 0.85f ), "P15dd.3 AWP zoomed settled: stand 0.0375 (85 %), duck 0.0375 (85 %), moving 0.07 (72 %), air 0.85" );
	Check( Near( NextSpread( a, FireMode::Secondary, s, STILL ), 0.0625f ) && Near( NextSpread( a, FireMode::Secondary, s, DUCK ), 0.0625f )
		&& Near( NextSpread( a, FireMode::Secondary, s, RUN ), 0.095f ) && Near( NextSpread( a, FireMode::Secondary, s, AIR ), 0.875f ), "P15dd.3 AWP not zoomed settled: stand 0.0625 (75 %), duck 0.0625 (75 %), moving 0.095 (62 %), air 0.875" );
	Check( Near( acc( NextSpread( a, FireMode::Primary, s, STILL )), 0.85f ) && Near( acc( NextSpread( a, FireMode::Secondary, s, STILL )), 0.75f ) && Near( acc( NextSpread( a, FireMode::Secondary, s, RUN )), 0.62f ), "P15dd.3 AWP: the accuracy scale reads 85 % zoomed and 75 % not zoomed standing" );
	// right after a shot (the worst tiers): zoomed 79 / 82 / 57 %, not zoomed 69 / 72 / 47 %
	State w = { 0.0f, 0, 0.0f };
	const Movement MOVE = { true, false, 80.0f };
	Check( Near( Sp( a, FireMode::Primary, 0.0f, STILL ), 0.0525f ) && Near( Sp( a, FireMode::Primary, 0.0f, DUCK ), 0.045f ) && Near( Sp( a, FireMode::Primary, 0.0f, MOVE ), 0.1075f ),
		"P15dd.3 AWP zoomed right after a shot: stand 0.0525 (79 %), duck 0.045 (82 %), moving 0.1075 (57 %)" );
	Check( Near( Sp( a, FireMode::Secondary, 0.0f, STILL ), 0.0775f ) && Near( Sp( a, FireMode::Secondary, 0.0f, DUCK ), 0.07f ) && Near( Sp( a, FireMode::Secondary, 0.0f, MOVE ), 0.1325f ),
		"P15dd.3 AWP not zoomed right after a shot: stand 0.0775 (69 %), duck 0.07 (72 %), moving 0.1325 (47 %)" );
	(void)w;
	Check( Near( NextSpread( a, FireMode::Primary, s, WALK125 ), 0.0375f + ( 0.07f - 0.0375f ) * ( 57.5f / 70.0f ), 1e-4f ), "P15dd.3 AWP zoomed settled at 67.5 u/s: the 10 -> 80 u/s blend is unchanged" );
	Check( Near( TierBase( a, FireMode::Primary, STILL ), 0.0375f ), "AWP TierBase( primary, still ) = 0.0375" );
	bool plus = true;
	const Movement all[] = { STILL, DUCK, MOVE };
	for( const Movement &m : all )
		if( !Near( NextSpread( a, FireMode::Secondary, s, m ) - NextSpread( a, FireMode::Primary, s, m ), AWP_UNSCOPED_ADD, 1e-4f ))
			plus = false;
	Check( plus && Near( AWP_UNSCOPED_ADD, 0.025f ) && Near( NextSpread( a, FireMode::Secondary, s, AIR ) - NextSpread( a, FireMode::Primary, s, AIR ), 0.025f, 1e-4f ), "P15dd.3 AWP not zoomed = zoomed + 0.025 (10 points) for stand, duck, move and air" );
	// the Scout keeps the old sniper tiers (D1) and the NPC AWP profile is the old one (D8)
	const Profile *npc = NpcProfile( WEAPON_AWP ), *sc = GetProfile( WEAPON_SCOUT );
	State n = { 0.9f, 0, kAgeCap };
	ResetState( *npc, n );
	Check( npc && sc && Near( NextSpread( *npc, FireMode::Primary, n, STILL ), 0.005f ) && Near( NextSpread( *npc, FireMode::Secondary, n, STILL ), 0.085f ) && Near( NextSpread( *npc, FireMode::Primary, n, RUN ), 0.0375f )
		&& Near( NextSpread( *sc, FireMode::Primary, n, STILL ), 0.005f ) && Near( NextSpread( *sc, FireMode::Primary, n, RUN ), 0.0375f ) && NpcProfile( WEAPON_HKUSP ) == GetProfile( WEAPON_HKUSP ) && NpcProfile( 0 ) == GetProfile( 0 ),
		"P15dd.3 D8 / D1: NpcProfile( AWP ) keeps the old scoped 0.0050 / unscoped 0.0850 tiers, the Scout keeps 0.0050 / 0.0375, every other id is GetProfile" );
}

// P12g criteria 1, 2, 4, 5 and A10's ConsumeShot
// P15dd.3 D8: the four tests below pin the single-player NPC AWP profile (NpcProfile( WEAPON_AWP ) = the old scoped-AWP sniper profile, byte for byte what P12g built)
static void TestAWPSettle( void )
{
	const Profile *pp = NpcProfile( WEAPON_AWP );
	if( !pp )
	{
		Check( false, "AWPSettle: the AWP profile exists" );
		return;
	}
	const Profile &a = *pp;
	const FireMode P = FireMode::Primary, U = FireMode::Secondary;
	Check( Near( Settle( a, At( 0.0f )), 0.0f ) && Near( Settle( a, At( 1.0f )), 0.0f ) && Near( Settle( a, At( 1.45f )), 0.0f ), "Settle: 0 at ages 0, 1.0 and 1.45" );
	Check( Near( Settle( a, At( 1.95f )), 0.5f ) && Near( Settle( a, At( 2.45f )), 1.0f ) && Near( Settle( a, At( 5.0f )), 1.0f ) && Near( Settle( a, At( 10.0f )), 1.0f ), "Settle: 0.5 at 1.95, 1 at 2.45, 5 and 10" );
	Check( Near( Settle( a, At( 1.451f )), 0.001f, 1e-5f ), "Settle: 0.001 at 1.451 (linear)" );
	Check( Settle( kFixtureM3, At( 0.0f )) == 1.0f && Settle( kFixtureMP5Navy, At( 0.0f )) == 1.0f, "Settle: 1 for every other archetype" );
	Check( Near( Sp( a, P, 1.45f, STAND0 ), 0.0200f ) && Near( Sp( a, P, 1.95f, STAND0 ), 0.0125f ) && Near( Sp( a, P, 2.45f, STAND0 ), 0.0050f ) && Near( Sp( a, P, 10.0f, STAND0 ), 0.0050f ), "AWP scoped standing: 0.0200 / 0.0125 / 0.0050 at 1.45 / 1.95 / 2.45 s and 0.0050 at 10 s" );
	bool inRange = true;
	for( int i = 0; i <= 1000; i++ )
	{
		const float v = Sp( a, P, i * 0.01f, STAND0 );
		if( v < 0.0050f - 1e-4f || v > 0.0200f + 1e-4f )
			inRange = false;
	}
	Check( inRange, "AWP scoped standing: ages 0 to 10 s all within [0.0050, 0.0200]" );
	Check( Near( Sp( a, P, 1.45f, DUCK0 ), 0.0125f ) && Near( Sp( a, P, 1.95f, DUCK0 ), 0.0088f, 1.5e-4f ) && Near( Sp( a, P, 2.45f, DUCK0 ), 0.0050f ), "AWP scoped crouched: 0.0125 / 0.0088 / 0.0050" );
	Check( Near( Sp( a, P, 1.45f, M150 ), 0.0750f ) && Near( Sp( a, P, 1.95f, M150 ), 0.0563f, 1.5e-4f ) && Near( Sp( a, P, 2.45f, M150 ), 0.0375f ), "AWP scoped moving 80 u/s: 0.0750 / 0.0563 / 0.0375" );
	Check( Near( Sp( a, P, 1.451f, STAND0 ), 0.0200f ) && Near( Sp( a, P, 1.451f, DUCK0 ), 0.0125f ) && Near( Sp( a, P, 1.451f, M150 ), 0.0750f ), "AWP edge: 1 ms after the bolt still gets the worst value (stand, duck, moving)" );
	// criterion 4: unscoped = scoped + 0.08 on the ground at every settle, air constant
	bool plus008 = true;
	const Movement mvs[] = { STAND0, DUCK0, S80, CW50, M150, M250 };
	const float ages[] = { 1.45f, 1.95f, 2.45f };
	for( const Movement &m : mvs )
		for( float age : ages )
			if( !Near( Sp( a, U, age, m ) - Sp( a, P, age, m ), 0.08f ))
				plus008 = false;
	Check( plus008, "AWP unscoped = scoped + 0.08 for six stances at settle 0, 0.5 and 1" );
	Check( Near( Sp( a, P, 0.0f, AIR ), 0.85f ) && Near( Sp( a, P, 1.95f, AIR ), 0.85f ) && Near( Sp( a, P, 10.0f, AIR ), 0.85f )
		&& Near( Sp( a, U, 0.0f, AIR ), 0.93f ) && Near( Sp( a, U, 1.95f, AIR ), 0.93f ) && Near( Sp( a, U, 10.0f, AIR ), 0.93f ), "AWP air: 0.85 scoped, 0.93 unscoped whatever the settle" );
	// criterion 5: the accuracy of each A2 value
	Check( Near( AccuracyFromSpread( 0.0050f ), 0.98f ) && Near( AccuracyFromSpread( 0.0125f ), 0.95f ) && Near( AccuracyFromSpread( 0.0200f ), 0.92f )
		&& Near( AccuracyFromSpread( 0.0375f ), 0.85f ) && Near( AccuracyFromSpread( 0.0750f ), 0.70f ), "AccuracyFromSpread: 98 / 95 / 92 / 85 / 70 percent" );
	Check( AccuracyFromSpread( 0.0f ) == 1.0f && AccuracyFromSpread( 0.85f ) == 0.0f && AccuracyFromSpread( 0.25f ) == 0.0f, "AccuracyFromSpread: 1 at 0, clamped to 0 at 0.25 and in the air" );
	Check( Near( SpreadForAccuracy( 0.98f ), 0.005f ) && Near( SpreadForAccuracy( 0.70f ), 0.075f ), "SpreadForAccuracy( 0.98 ) = 0.005, ( 0.70 ) = 0.075" );
	// ConsumeShot: the shot gets the stance and settle at the moment of the shot, then the clock restarts
	State s = At( 10.0f );
	const float first = ConsumeShot( a, P, s, STAND0 );
	Check( Near( first, 0.0050f ) && s.age == 0.0f && s.accuracy == 0.0f && s.shots == 0, "AWP ConsumeShot( settled ): 0.0050, then age 0, accuracy 0, shots 0" );
	Check( Near( NextSpread( a, P, s, STAND0 ), 0.0200f ), "AWP right after a shot: next spread 0.0200" );
	AdvanceAge( s, 1.45f );
	const bool at145 = Near( NextSpread( a, P, s, STAND0 ), 0.0200f );
	AdvanceAge( s, 0.5f );
	const bool at195 = Near( NextSpread( a, P, s, STAND0 ), 0.0125f );
	AdvanceAge( s, 0.5f );
	Check( at145 && at195 && Near( NextSpread( a, P, s, STAND0 ), 0.0050f ), "AWP after a shot: 0.0200 at 1.45 s, 0.0125 at 1.95 s, 0.0050 at 2.45 s" );
}

// P12g criterion 3: the speed blend (10 u/s still, 80 u/s moving since the real speeds; was 150) and the tier names
static void TestAWPSpeedBlend( void )
{
	const Profile *pp = NpcProfile( WEAPON_AWP );
	if( !pp )
	{
		Check( false, "AWPSpeedBlend: the AWP profile exists" );
		return;
	}
	const Profile &a = *pp;
	const FireMode P = FireMode::Primary;
	Check( Near( MoveBlend( a, 0.0f ), 0.0f ) && Near( MoveBlend( a, 5.0f ), 0.0f ) && Near( MoveBlend( a, 10.0f ), 0.0f ) && Near( MoveBlend( a, 45.0f ), 0.5f )
		&& Near( MoveBlend( a, 80.0f ), 1.0f ) && Near( MoveBlend( a, 118.0f ), 1.0f ) && Near( MoveBlend( a, 250.0f ), 1.0f ), "MoveBlend: 0 up to 10 u/s, 0.5 at 45, 1 from 80 u/s (real speeds)" );
	Check( Near( MoveBlend( kFixtureM3, 125.5f ), SpeedBlend( 125.5f )), "MoveBlend: other archetypes use SpeedBlend" );
	Check( Near( Sp( a, P, 10.0f, S80 ), 0.02125f, 1e-5f ) && Near( Sp( a, P, 1.45f, S80 ), 0.0475f ), "AWP scoped standing 45 u/s: 0.0213 settled, 0.0475 right after the bolt" );
	Check( Near( Sp( a, P, 1.45f, S5 ), Sp( a, P, 1.45f, STAND0 )) && Near( Sp( a, P, 10.0f, S10 ), Sp( a, P, 10.0f, STAND0 )) && Near( Sp( a, P, 1.45f, S10 ), 0.0200f ), "AWP: 5 and 10 u/s equal the still value" );
	Check( Near( Sp( a, P, 1.45f, M150 ), Sp( a, P, 1.45f, M250 )) && Near( Sp( a, P, 1.45f, M200 ), 0.0750f ) && Near( Sp( a, P, 10.0f, M150 ), Sp( a, P, 10.0f, M300 )) && Near( Sp( a, P, 10.0f, M200 ), 0.0375f ), "AWP: 80, 105 and 130 u/s equal the moving value" );
	Check( Near( Sp( a, P, 10.0f, CW50 ), 0.014286f, 1e-5f ) && Near( Sp( a, P, 1.45f, CW50 ), 0.030357f, 1e-5f ), "AWP crouch-walk 30 u/s: 0.0143 settled, 0.0304 worst" );
	const Movement WALKING = { true, false, 45.0f };
	Check( !strcmp( TierNameFor( a, S5 ), "stand" ) && !strcmp( TierNameFor( a, DUCK0 ), "duck" ) && !strcmp( TierNameFor( a, S10 ), "stand" ) && !strcmp( TierNameFor( a, WALKING ), "walk" )
		&& !strcmp( TierNameFor( a, M150 ), "move" ) && !strcmp( TierNameFor( a, AIR ), "air" ), "TierNameFor( AWP ): stand, duck, stand, walk, move, air" );
	const Profile *usp = GetProfile( WEAPON_HKUSP );
	const Movement cases[] = { STAND0, DUCK0, S80, M150, M250, AIR, { true, false, 0.5f } };
	bool same = usp != NULL;
	for( const Movement &m : cases )
		if( usp && strcmp( TierNameFor( *usp, m ), TierName( m )))
			same = false;
	Check( same, "TierNameFor( USP ) equals TierName (unchanged readout for other weapons)" );
}

// P12g A10: holster, deploy and reload do not settle the rifle; a newly obtained AWP starts settled
static void TestAWPHolster( void )
{
	const Profile *pp = NpcProfile( WEAPON_AWP );
	if( !pp )
	{
		Check( false, "AWPHolster: the AWP profile exists" );
		return;
	}
	const Profile &a = *pp;
	const FireMode P = FireMode::Primary;
	State r = { 0.5f, 3, 0.5f };
	ResetState( a, r );
	Check( Near( r.age, 0.5f ) && r.accuracy == 0.0f && r.shots == 0, "ResetState( AWP ) keeps the age, zeroes accuracy and shots" );
	State s = At( 10.0f );
	ConsumeShot( a, P, s, STAND0 );
	AdvanceAge( s, 0.5f );
	ResetState( a, s );	// holster
	AdvanceAge( s, 0.3f );
	ResetState( a, s );	// deploy
	AdvanceAge( s, 0.7f );
	const bool at15 = Near( s.age, 1.5f ) && Near( Settle( a, s ), 0.05f, 1e-4f ) && NextSpread( a, P, s, STAND0 ) > 0.0050f + 1e-4f;
	AdvanceAge( s, 0.94f );
	const bool at244 = Near( s.age, 2.44f ) && NextSpread( a, P, s, STAND0 ) > 0.0050f + 1e-4f;
	AdvanceAge( s, 0.01f );
	Check( at15 && at244 && Near( NextSpread( a, P, s, STAND0 ), 0.0050f ), "AWP holster + redeploy 0.5 s after a shot: not settled before 2.45 s" );
	State t = At( 10.0f );
	ConsumeShot( a, P, t, STAND0 );
	AdvanceAge( t, 0.2f );
	ResetState( a, t );	// reload
	AdvanceAge( t, 1.5f );
	const bool at17 = NextSpread( a, P, t, STAND0 ) > 0.0050f + 1e-4f;
	AdvanceAge( t, 0.75f );
	Check( at17 && Near( NextSpread( a, P, t, STAND0 ), 0.0050f ), "AWP reload during the settle: same clock, settled at 2.45 s" );
	State n = At( 0.0f );
	MarkRested( n );
	Check( n.age == kAgeCap && Near( NextSpread( a, P, n, STAND0 ), 0.0050f ), "MarkRested: a newly obtained AWP fires settled" );
	State c = { 0.9f, 0, kAgeCap };
	Check( Near( Settle( a, c ), 1.0f ), "AWP state built like the context constructor is settled" );
	State pst = At( 0.0f );
	ResetState( kFixtureGlock18, pst );
	Check( pst.age == kAgeCap, "ResetState( Pistol ) still sets age = kAgeCap" );
}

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

// P14l: the XM1014 profile (Fixed, cone 0.0725 in every tier, default sustained-fire rule)
static void TestXM1014Profile( void )
{
	const Profile *x = GetProfile( WEAPON_XM1014 );
	Check( x && x->kind == ProfileKind::Fixed && !strcmp( x->csName, "XM1014" ), "GetProfile 25 -> the XM1014, Fixed archetype" );
	if( !x )
		return;
	const float c = 0.0725f;
	const Tier &p = x->primary, &sc = x->secondary;
	Check( Near( p.stand, c, 1e-6f ) && Near( p.duck, c * 0.5f, 1e-6f ) && Near( p.move, c * 1.5f, 1e-6f ) && Near( p.air, c * 2.0f, 1e-6f ), "XM1014 primary tiers: stand 0.0725, duck x0.5, move x1.5, air x2" );
	Check( Near( sc.stand, p.stand, 1e-6f ) && Near( sc.air, p.air, 1e-6f ), "XM1014 secondary = primary" );
	const Sustained s = SustainedFor( WEAPON_XM1014 );
	Check( Near( s.minAccuracy, 70.0f ) && Near( s.drop, 1.0f ) && Near( s.stableTime, 1.5f ), "XM1014 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
	const Movement WALK = { true, false, 0.0f };
	State st; ResetState( *x, st );
	Check( Near( NextSpread( *x, FireMode::Primary, st, WALK ), c, 1e-6f ), "XM1014 spread standing still: 0.0725" );
}

// P15ca.9: the Serbu profile (the M3's Fixed archetype: cone 0.0675 in every tier, the M3 range crosshair, default sustained-fire rule)
static void TestSerbuProfile( void )
{
	const Profile *x = GetProfile( WEAPON_SERBU ), *m3 = GetProfile( WEAPON_M3 );
	Check( x && m3 && x->kind == ProfileKind::Fixed && !strcmp( x->csName, "Serbu" ), "GetProfile 47 -> the Serbu, Fixed archetype" );
	if( !x || !m3 )
		return;
	const float c = 0.0675f;
	const Tier &p = x->primary, &sc = x->secondary;
	Check( Near( p.stand, c, 1e-6f ) && Near( p.duck, c * 0.5f, 1e-6f ) && Near( p.move, c * 1.5f, 1e-6f ) && Near( p.air, c * 2.0f, 1e-6f ) && Near( sc.stand, p.stand, 1e-6f ), "Serbu tiers (the M3's): stand 0.0675, duck x0.5, move x1.5, air x2, secondary = primary" );
	Check( x->crosshair.gap == CrosshairGap::Range && x->crosshair.gap == m3->crosshair.gap && Near( x->crosshair.restRange, m3->crosshair.restRange ) && Near( x->crosshair.shotRange, m3->crosshair.shotRange )
		&& Near( x->crosshair.anchorGap, m3->crosshair.anchorGap ) && Near( x->crosshair.maxGap, m3->crosshair.maxGap ), "Serbu crosshair: the M3 range model and numbers" );
	const Sustained s = SustainedFor( WEAPON_SERBU );
	Check( Near( s.minAccuracy, 70.0f ) && Near( s.drop, 1.0f ) && Near( s.stableTime, 1.5f ), "Serbu sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
	const Movement WALK = { true, false, 0.0f };
	State st; ResetState( *x, st );
	Check( Near( NextSpread( *x, FireMode::Primary, st, WALK ), c, 1e-6f ), "Serbu spread standing still: 0.0675" );
}

// P14m: the Glock 18 profile (CS Glock 18 semi values: air 1.0, moving 0.165, ducking 0.075, standing 0.1; accuracy 0.6..0.9, default sustained-fire rule)
static void TestGlock18Profile( void )
{
	const Profile *g = GetProfile( WEAPON_GLOCK18 );
	Check( g && g->kind == ProfileKind::Pistol && !strcmp( g->csName, "Glock 18" ), "GetProfile 27 -> the Glock 18, Pistol archetype" );
	if( !g )
		return;
	State s;
	ResetState( *g, s );
	Check( Near( NextSpread( *g, FireMode::Primary, s, STILL ), 0.0100f ) && Near( NextSpread( *g, FireMode::Primary, s, DUCK ), 0.0075f )
		&& Near( NextSpread( *g, FireMode::Primary, s, RUN ), 0.0165f ) && Near( NextSpread( *g, FireMode::Primary, s, AIR ), 0.1000f ), "Glock 18 resting (accuracy 0.9): stand 0.0100, duck 0.0075, move 0.0165, air 0.1000" );
	s.accuracy = 0.0f; s.age = 0.0f;	// clamps to accMin 0.6
	Check( Near( NextSpread( *g, FireMode::Primary, s, STILL ), 0.0400f ) && Near( NextSpread( *g, FireMode::Primary, s, DUCK ), 0.0300f )
		&& Near( NextSpread( *g, FireMode::Primary, s, RUN ), 0.0660f ) && Near( NextSpread( *g, FireMode::Primary, s, AIR ), 0.4000f ), "Glock 18 maximum (accuracy 0.6): stand 0.0400, duck 0.0300, move 0.0660, air 0.4000" );
	Check( Near( NextSpread( *g, FireMode::Secondary, s, STILL ), NextSpread( *g, FireMode::Primary, s, STILL )) && Near( NextSpread( *g, FireMode::Secondary, s, AIR ), NextSpread( *g, FireMode::Primary, s, AIR )), "Glock 18 secondary tier equals primary (one bullet mode)" );
	// the accuracy drops per shot at the fastest cycle (0.15 s), then clamps, and recovers at rest
	float out[10];
	ResetState( *g, s );
	FireBurst( *g, FireMode::Primary, s, STILL, 10, 0.15f, 1, out );
	bool rising = true;
	for( int i = 1; i < 10; i++ )
		rising = rising && out[i] >= out[i - 1] - 1e-6f;
	Check( Near( out[0], 0.0100f, 0.0002f ) && rising && out[9] <= 0.0400f + 1e-6f && out[9] > out[0], "Glock 18 10 shots at 0.15 s: the spread grows from 0.0100 and never exceeds 0.0400" );
	State full = s;
	AdvanceAge( full, 3.0f );
	Check( Near( NextSpread( *g, FireMode::Primary, full, STILL ), 0.0100f, 0.0002f ), "Glock 18 recovery after 3 s is resting (0.0100)" );
	const Sustained su = SustainedFor( WEAPON_GLOCK18 );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ), "Glock 18 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
}

// P15ay.1: the Desert Eagle profile (CS Desert Eagle values: air 1.5, moving 0.25, ducking 0.115, standing 0.13; accuracy 0.55..0.9, default sustained-fire rule)
static void TestDeagleProfile( void )
{
	const Profile *d = GetProfile( WEAPON_DEAGLE );
	Check( d && d->kind == ProfileKind::Pistol && !strcmp( d->csName, "Desert Eagle" ), "GetProfile 41 -> the Desert Eagle, Pistol archetype" );
	if( !d )
		return;
	const Profile &f = kFixtureDeagle;
	Check( Near( d->primary.air, f.primary.air ) && Near( d->primary.move, f.primary.move ) && Near( d->primary.duck, f.primary.duck ) && Near( d->primary.stand, f.primary.stand )
		&& Near( d->secondary.air, f.primary.air ) && Near( d->secondary.stand, f.primary.stand ) && Near( d->accMin, f.accMin ) && Near( d->accMax, f.accMax ) && Near( d->window, f.window ) && Near( d->rate, f.rate ),
		"the Desert Eagle profile equals the P10a kFixtureDeagle numbers (air 1.5, move 0.25, duck 0.115, stand 0.13, acc 0.55 .. 0.9, window 0.4, rate 0.35)" );
	State s;
	ResetState( *d, s );
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.0130f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.0115f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.0250f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.1500f ), "Desert Eagle resting (accuracy 0.9): stand 0.0130, duck 0.0115, move 0.0250, air 0.1500" );
	s.accuracy = 0.0f; s.age = 0.0f;	// clamps to accMin 0.55
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.0585f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.05175f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.1125f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.6750f ), "Desert Eagle maximum (accuracy 0.55): stand 0.0585, duck 0.0518, move 0.1125, air 0.6750" );
	Check( Near( NextSpread( *d, FireMode::Secondary, s, STILL ), NextSpread( *d, FireMode::Primary, s, STILL )), "Desert Eagle secondary tier equals primary (one bullet mode)" );
	const Sustained su = SustainedFor( WEAPON_DEAGLE );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ), "Desert Eagle sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
}

// P15bl.1: the Five-seveN profile (CS Five-SeveN values: air 1.5, moving 0.255, ducking 0.075, standing 0.15; accuracy 0.725..0.92, default sustained-fire rule)
static void TestFiveSevenProfile( void )
{
	const Profile *d = GetProfile( WEAPON_FIVESEVEN );
	Check( d && d->kind == ProfileKind::Pistol && !strcmp( d->csName, "Five-seveN" ), "GetProfile 45 -> the Five-seveN, Pistol archetype" );
	if( !d )
		return;
	Check( Near( d->primary.air, 1.5f ) && Near( d->primary.move, 0.255f ) && Near( d->primary.duck, 0.075f ) && Near( d->primary.stand, 0.15f )
		&& Near( d->secondary.air, 1.5f ) && Near( d->secondary.stand, 0.15f ) && Near( d->accMin, 0.725f ) && Near( d->accMax, 0.92f ) && Near( d->window, 0.275f ) && Near( d->rate, 0.25f ),
		"the Five-seveN profile has the CS numbers (air 1.5, move 0.255, duck 0.075, stand 0.15, acc 0.725 .. 0.92, window 0.275, rate 0.25)" );
	State s;
	ResetState( *d, s );
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.0120f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.0060f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.0204f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.1200f ), "Five-seveN resting (accuracy 0.92): stand 0.0120, duck 0.0060, move 0.0204, air 0.1200" );
	s.accuracy = 0.0f; s.age = 0.0f;	// clamps to accMin 0.725
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.04125f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.020625f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.070125f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.4125f ), "Five-seveN maximum (accuracy 0.725): stand 0.0413, duck 0.0206, move 0.0701, air 0.4125" );
	Check( Near( NextSpread( *d, FireMode::Secondary, s, STILL ), NextSpread( *d, FireMode::Primary, s, STILL )), "Five-seveN secondary tier equals primary (one bullet mode)" );
	const Sustained su = SustainedFor( WEAPON_FIVESEVEN );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ), "Five-seveN sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
	// the per-shot accuracy rule: acc -= ( 0.275 - dt ) * 0.25, clamped to [0.725, 0.92]
	State a;
	ResetState( *d, a );
	ConsumeShot( *d, FireMode::Primary, a, STILL );
	AdvanceAge( a, 0.1f );
	Check( Near( NextAccuracy( *d, a ), 0.92f - ( 0.275f - 0.1f ) * 0.25f, 0.0005f ), "Five-seveN: two shots 0.1 s apart lower the accuracy by ( 0.275 - 0.1 ) * 0.25" );
	a.accuracy = 0.1f; a.age = 0.0f;
	Check( Near( NextAccuracy( *d, a ), 0.725f ), "Five-seveN: the accuracy clamps at the minimum 0.725" );
	a.age = 99.0f;
	Check( Near( NextAccuracy( *d, a ), 0.92f ), "Five-seveN: the accuracy clamps at the maximum 0.92" );
}

// P15ca.13: the P228 profile (CS Elites values: air 1.3, moving 0.175, ducking 0.08, standing 0.1; accuracy 0.55..0.88, default sustained-fire rule)
static void TestP228Profile( void )
{
	const Profile *d = GetProfile( WEAPON_P228 );
	Check( d && d->kind == ProfileKind::Pistol && !strcmp( d->csName, "P228" ), "GetProfile 48 -> the P228, Pistol archetype" );
	if( !d )
		return;
	Check( Near( d->primary.air, 1.5f ) && Near( d->primary.move, 0.255f ) && Near( d->primary.duck, 0.075f ) && Near( d->primary.stand, 0.15f )
		&& Near( d->secondary.air, 1.5f ) && Near( d->secondary.stand, 0.15f ) && Near( d->accMin, 0.6f ) && Near( d->accMax, 0.9f ) && Near( d->window, 0.325f ) && Near( d->rate, 0.3f ),
		"the P228 profile has the CS numbers (air 1.5, move 0.255, duck 0.075, stand 0.15, acc 0.6 .. 0.9, window 0.325, rate 0.3)" );
	State s;
	ResetState( *d, s );
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.0150f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.0075f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.0255f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.1500f ), "P228 resting (accuracy 0.9): stand 0.0150, duck 0.0075, move 0.0255, air 0.1500" );
	s.accuracy = 0.0f; s.age = 0.0f;	// clamps to accMin 0.6
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.06f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.03f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.102f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.6f ), "P228 maximum (accuracy 0.6): stand 0.06, duck 0.03, move 0.102, air 0.6" );
	Check( Near( NextSpread( *d, FireMode::Secondary, s, STILL ), NextSpread( *d, FireMode::Primary, s, STILL )), "P228 secondary tier equals primary (one bullet mode)" );
	const Sustained su = SustainedFor( WEAPON_P228 );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ), "P228 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
	// the per-shot accuracy rule: acc -= ( 0.325 - dt ) * 0.3, clamped to [0.6, 0.9]
	State a;
	ResetState( *d, a );
	ConsumeShot( *d, FireMode::Primary, a, STILL );
	AdvanceAge( a, 0.1f );
	Check( Near( NextAccuracy( *d, a ), 0.9f - ( 0.325f - 0.1f ) * 0.3f, 0.0005f ), "P228: two shots 0.1 s apart lower the accuracy by ( 0.325 - 0.1 ) * 0.3" );
	a.accuracy = 0.1f; a.age = 0.0f;
	Check( Near( NextAccuracy( *d, a ), 0.6f ), "P228: the accuracy clamps at the minimum 0.6" );
	a.age = 99.0f;
	Check( Near( NextAccuracy( *d, a ), 0.9f ), "P228: the accuracy clamps at the maximum 0.9" );
}

// P15ca.8: the Beretta M9 profile (CS Elites values: air 1.3, moving 0.175, ducking 0.08, standing 0.1; accuracy 0.55..0.88, default sustained-fire rule)
static void TestBerettaM9Profile( void )
{
	const Profile *d = GetProfile( WEAPON_BERETTAM9 );
	Check( d && d->kind == ProfileKind::Pistol && !strcmp( d->csName, "Beretta M9" ), "GetProfile 46 -> the Beretta M9, Pistol archetype" );
	if( !d )
		return;
	Check( Near( d->primary.air, 1.3f ) && Near( d->primary.move, 0.175f ) && Near( d->primary.duck, 0.08f ) && Near( d->primary.stand, 0.1f )
		&& Near( d->secondary.air, 1.3f ) && Near( d->secondary.stand, 0.1f ) && Near( d->accMin, 0.55f ) && Near( d->accMax, 0.88f ) && Near( d->window, 0.325f ) && Near( d->rate, 0.275f ),
		"the Beretta M9 profile has the CS numbers (air 1.3, move 0.175, duck 0.08, stand 0.1, acc 0.55 .. 0.88, window 0.325, rate 0.275)" );
	State s;
	ResetState( *d, s );
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.0120f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.0096f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.0210f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.1560f ), "Beretta M9 resting (accuracy 0.88): stand 0.0120, duck 0.0096, move 0.0210, air 0.1560" );
	s.accuracy = 0.0f; s.age = 0.0f;	// clamps to accMin 0.55
	Check( Near( NextSpread( *d, FireMode::Primary, s, STILL ), 0.045f ) && Near( NextSpread( *d, FireMode::Primary, s, DUCK ), 0.036f )
		&& Near( NextSpread( *d, FireMode::Primary, s, RUN ), 0.07875f ) && Near( NextSpread( *d, FireMode::Primary, s, AIR ), 0.585f ), "Beretta M9 maximum (accuracy 0.55): stand 0.045, duck 0.036, move 0.0788, air 0.585" );
	Check( Near( NextSpread( *d, FireMode::Secondary, s, STILL ), NextSpread( *d, FireMode::Primary, s, STILL )), "Beretta M9 secondary tier equals primary (one bullet mode)" );
	const Sustained su = SustainedFor( WEAPON_BERETTAM9 );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ), "Beretta M9 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
	// the per-shot accuracy rule: acc -= ( 0.325 - dt ) * 0.275, clamped to [0.55, 0.88]
	State a;
	ResetState( *d, a );
	ConsumeShot( *d, FireMode::Primary, a, STILL );
	AdvanceAge( a, 0.1f );
	Check( Near( NextAccuracy( *d, a ), 0.88f - ( 0.325f - 0.1f ) * 0.275f, 0.0005f ), "Beretta M9: two shots 0.1 s apart lower the accuracy by ( 0.325 - 0.1 ) * 0.275" );
	a.accuracy = 0.1f; a.age = 0.0f;
	Check( Near( NextAccuracy( *d, a ), 0.55f ), "Beretta M9: the accuracy clamps at the minimum 0.55" );
	a.age = 99.0f;
	Check( Near( NextAccuracy( *d, a ), 0.88f ), "Beretta M9: the accuracy clamps at the maximum 0.88" );
}

// P15ay.2: the Galil profile (Rifle archetype, the CS Galil formula [RGD] wpn_galil.cpp: air 0.04 + 0.3 * acc, moving 0.04 + 0.07 * acc, else 0.0375 * acc; acc = 0.35 + k^3 / 200, max 1.25, 0.2 at rest) and the default sustained fire
static void TestGalilProfile( void )
{
	const Profile *p = GetProfile( WEAPON_GALIL );
	Check( p && p->kind == ProfileKind::Rifle && !strcmp( p->csName, "Galil" ) && p->rifle.accRest == 0.2f && p->rifle.accBase == 0.35f && p->rifle.accDivisor == 200.0f
		&& p->rifle.accMax == 1.25f && p->rifle.exponent == 3 && p->decayDelay == 0.4f && p->decayStep == 0.0225f && p->shotsCap == 15,
		"P15ay.2 GetProfile 42 -> the Galil, Rifle archetype with the CS numbers (rest 0.2, 0.35 + k^3 / 200, max 1.25, decay 0.4 s / 0.0225 s, cap 15)" );
	if( !p )
		return;
	const Profile &m = *p;
	const FireMode P = FireMode::Primary;
	State s;
	ResetState( m, s );
	Check( Near( NextSpread( m, P, s, STILL ), 0.0375f * 0.2f, 0.00002f ) && Near( NextSpread( m, P, s, DUCK ), 0.0375f * 0.2f, 0.00002f ) && Near( NextSpread( m, P, s, AIR ), 0.04f + 0.3f * 0.2f, 0.00002f )
		&& Near( NextSpread( m, P, s, RUN ), 0.04f + 0.07f * 0.2f, 0.00002f ), "P15ay.2 Galil resting (acc 0.2): standing and ducking 0.0075, air 0.1, moving 0.0540" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.04f + 0.3f * 1.25f ) && Near( NextSpread( m, P, s, RUN ), 0.04f + 0.07f * 1.25f ) && Near( NextSpread( m, P, s, STILL ), 0.0375f * 1.25f )
		&& Near( NextSpread( m, FireMode::Secondary, s, STILL ), NextSpread( m, P, s, STILL )),
		"P15ay.2 Galil maximum (acc 1.25): air 0.415, moving 0.1275, standing 0.0469; the secondary tier equals the primary (one mode)" );
	const Sustained su = SustainedFor( WEAPON_GALIL );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ), "P15ay.2 Galil sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
}

// P15bf.1: the UMP-45 profile (CS UMP45: air 0.24, ground 0.04, acc = k^2 / 210 + 0.5 (max 1.0), 0 at rest; wpn_ump45.cpp:73-94)
static void TestUMP45Profile( void )
{
	const Profile *p = GetProfile( WEAPON_UMP45 );
	Check( p && p->kind == ProfileKind::Rifle && !strcmp( p->csName, "UMP-45" ) && p->rifle.accRest == 0.0f && p->rifle.accBase == 0.5f && p->rifle.accDivisor == 210.0f
		&& p->rifle.accMax == 1.0f && p->rifle.exponent == 2 && p->decayDelay == 0.4f && p->decayStep == 0.0225f && p->shotsCap == 15,
		"P15bf.1 GetProfile 44 -> the UMP-45, Rifle archetype with the CS numbers (rest 0, 0.5 + k^2 / 210, max 1.0, decay 0.4 s / 0.0225 s, cap 15)" );
	if( !p )
		return;
	const Profile &m = *p;
	const FireMode P = FireMode::Primary;
	State s;
	ResetState( m, s );
	Check( Near( NextSpread( m, P, s, STILL ), 0.0f, 0.00002f ) && Near( NextSpread( m, P, s, DUCK ), 0.0f, 0.00002f ) && Near( NextSpread( m, P, s, AIR ), 0.0f, 0.00002f ) && Near( NextSpread( m, P, s, RUN ), 0.0f, 0.00002f ),
		"P15bf.1 UMP-45 resting (acc 0): no spread standing, ducking, moving or in the air" );
	s.shots = 1; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), 0.04f * ( 0.5f + 1.0f / 210.0f ), 0.00002f ) && Near( NextSpread( m, P, s, AIR ), 0.24f * ( 0.5f + 1.0f / 210.0f ), 0.00002f ),
		"P15bf.1 UMP-45 after one counted shot: standing 0.04 x ( 0.5 + 1 / 210 ), air 0.24 x the same" );
	s.shots = 10; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), 0.04f * ( 0.5f + 100.0f / 210.0f ), 0.00002f ), "P15bf.1 UMP-45 at k = 10: 0.04 x 0.97619" );
	s.shots = 11; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), 0.04f * 1.0f, 0.00002f ) && Near( NextSpread( m, P, s, AIR ), 0.24f * 1.0f, 0.00002f ), "P15bf.1 UMP-45 at k = 11: the accuracy is capped at 1.0 (standing 0.04, air 0.24)" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), 0.04f, 0.00002f ) && Near( NextSpread( m, P, s, RUN ), NextSpread( m, P, s, STILL ), 0.00002f ) && Near( NextSpread( m, P, s, DUCK ), NextSpread( m, P, s, STILL ), 0.00002f )
		&& Near( NextSpread( m, FireMode::Secondary, s, STILL ), NextSpread( m, P, s, STILL )),
		"P15bf.1 UMP-45 at k = 15: moving and ducking equal standing (CS has no such term); the secondary tier equals the primary (one mode)" );
	const Sustained su = SustainedFor( WEAPON_UMP45 );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ), "P15bf.1 UMP-45 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no SustainedFor row" );
}

// P12d: the M3 profile (the P10a shotgun numbers, now a real weapon)
static void TestM3Profile( void )
{
	const Profile *m3 = GetProfile( WEAPON_M3 );
	Check( m3 && m3->kind == ProfileKind::Fixed && !strcmp( m3->csName, "M3" ), "GetProfile 21 -> the M3, Fixed archetype" );
	if( !m3 )
		return;
	const Tier &p = m3->primary, &f = kFixtureM3.primary, &sc = m3->secondary;
	Check( Near( p.air, f.air, 1e-6f ) && Near( p.move, f.move, 1e-6f ) && Near( p.duck, f.duck, 1e-6f ) && Near( p.stand, f.stand, 1e-6f ), "M3 primary tiers equal the P10a shotgun fixture" );
	Check( Near( sc.air, p.air, 1e-6f ) && Near( sc.move, p.move, 1e-6f ) && Near( sc.duck, p.duck, 1e-6f ) && Near( sc.stand, p.stand, 1e-6f ), "M3 secondary = primary (no second fire mode)" );
	State s;
	ResetState( *m3, s );
	const Movement WALK = { true, false, 68.75f }, TOP = { true, false, 134.01f };	// real speeds: the walk key, and the M3 top speed with 3.6 kg
	Check( Near( NextSpread( *m3, FireMode::Primary, s, STILL ), 0.0675f, 1e-6f ) && Near( NextSpread( *m3, FireMode::Primary, s, DUCK ), 0.03375f, 1e-6f )
		&& Near( NextSpread( *m3, FireMode::Primary, s, RUN ), 0.10125f, 1e-6f ) && Near( NextSpread( *m3, FireMode::Primary, s, AIR ), 0.135f, 1e-6f ), "M3 spread: stand 0.0675, duck 0.03375, run 0.10125, air 0.135" );
	const float kWalk = 0.0675f + ( 0.10125f - 0.0675f ) * SpeedBlend( 68.75f ), kTop = 0.0675f + ( 0.10125f - 0.0675f ) * SpeedBlend( 134.01f );
	Check( Near( NextSpread( *m3, FireMode::Primary, s, WALK ), kWalk, 1e-4f ) && Near( kWalk, 0.0831f, 1e-3f ), "M3 spread at the walk 68.75 u/s (kRunRef 147.5)" );
	Check( Near( NextSpread( *m3, FireMode::Primary, s, TOP ), kTop, 1e-4f ) && Near( kTop, 0.0981f, 1e-3f ), "M3 spread at its top speed 134.0 u/s (real speeds)" );
	for( int i = 0; i < 10; i++ )
		ConsumeShot( *m3, FireMode::Primary, s, STILL );
	Check( Near( NextSpread( *m3, FireMode::Primary, s, STILL ), 0.0675f, 1e-6f ), "M3 spread is unchanged after 10 consumed shots (no widening, criterion 12)" );
}

// P12o-B: the Rifle kind (the CS rifle formula, FAMAS G2 profile)
static void TestRifleKind( void )
{
	const Profile *f = GetProfile( WEAPON_FAMASG2 );
	Check( f && f->kind == ProfileKind::Rifle && !strcmp( f->csName, "FAMAS" ), "GetProfile 17 -> the FAMAS, Rifle archetype" );
	if( !f )
		return;
	Check( f->crosshair.gap == CrosshairGap::Spread, "FAMAS crosshair gap model is Spread (the P10b default)" );
	State s;
	ResetState( *f, s );
	Check( s.shots == 0 && s.age == kAgeCap, "Rifle ResetState: no counted shots, rested" );
	Check( Near( NextAccuracy( *f, s ), 0.2f, 1e-6f ), "Rifle NextAccuracy k=0 -> 0.2 (rested)" );
	State k = s;
	k.shots = 1; k.age = 0.0f;
	Check( Near( NextAccuracy( *f, k ), 0.30465f, 1e-4f ), "Rifle NextAccuracy k=1 -> 0.3 + 1/215 = 0.30465" );
	k.shots = 2;
	Check( Near( NextAccuracy( *f, k ), 0.33721f, 1e-4f ), "Rifle NextAccuracy k=2 -> 0.33721" );
	k.shots = 5;
	Check( Near( NextAccuracy( *f, k ), 0.88140f, 1e-4f ), "Rifle NextAccuracy k=5 -> 0.88140" );
	k.shots = 6;
	Check( Near( NextAccuracy( *f, k ), 1.0f, 1e-6f ), "Rifle NextAccuracy k=6 -> 1.0 (capped)" );
	k.shots = 15;
	Check( Near( NextAccuracy( *f, k ), 1.0f, 1e-6f ), "Rifle NextAccuracy k=15 -> 1.0" );

	// spread = offset + scale * acc
	Check( Near( NextSpread( *f, FireMode::Primary, s, STILL ), 0.004f, 1e-5f ) && Near( NextSpread( *f, FireMode::Secondary, s, STILL ), 0.014f, 1e-5f ),
		"Rifle spread, rested, standing: Primary (semi, burst) 0.004, Secondary (full-auto, +0.01) 0.014" );
	Check( Near( NextSpread( *f, FireMode::Primary, s, DUCK ), 0.004f, 1e-5f ) && Near( NextSpread( *f, FireMode::Secondary, s, DUCK ), 0.014f, 1e-5f ),
		"Rifle spread, rested, ducking: the same as standing" );
	Check( Near( NextSpread( *f, FireMode::Primary, s, RUN ), 0.030f + 0.07f * 0.2f, 1e-5f ) && Near( NextSpread( *f, FireMode::Secondary, s, RUN ), 0.040f + 0.07f * 0.2f, 1e-5f ),
		"Rifle spread, rested, at running speed: 0.030 + 0.07 acc (Secondary +0.01)" );
	Check( Near( NextSpread( *f, FireMode::Primary, k, AIR ), 0.030f + 0.3f * 1.0f, 1e-5f ) && Near( NextSpread( *f, FireMode::Secondary, k, AIR ), 0.040f + 0.3f * 1.0f, 1e-5f ),
		"Rifle spread in the air, k=15: 0.030 + 0.3 acc (Secondary +0.01)" );
	k.shots = 1;
	Check( Near( NextSpread( *f, FireMode::Primary, k, AIR ), 0.030f + 0.3f * 0.30465f, 1e-4f ), "Rifle spread in the air, k=1: 0.030 + 0.3 x 0.30465" );

	// ModeForTrigger: the mode flags are Semi 1, Full-Auto 2, Burst 4
	const Profile *usp = GetProfile( WEAPON_HKUSP );
	Check( ModeForTrigger( *f, 2 ) == FireMode::Secondary && ModeForTrigger( *f, 1 ) == FireMode::Primary && ModeForTrigger( *f, 4 ) == FireMode::Primary
		&& ModeForTrigger( *f, 0 ) == FireMode::Primary, "ModeForTrigger (Rifle): Full-Auto -> Secondary, Semi, Burst and none -> Primary" );
	Check( usp && ModeForTrigger( *usp, 2 ) == FireMode::Primary && ModeForTrigger( *usp, 1 ) == FireMode::Primary, "ModeForTrigger (a non-Rifle profile): always Primary" );

	// ConsumeShot: the Shots rule (k + 1 with the P10a decay, cap 15)
	State c;
	ResetState( *f, c );
	const float first = ConsumeShot( *f, FireMode::Secondary, c, STILL );
	Check( Near( first, 0.014f, 1e-5f ) && c.shots == 1 && c.age == 0.0f, "Rifle ConsumeShot: returns the pre-shot spread (0.014), shots 1, age 0" );
	for( int i = 0; i < 20; i++ )
		ConsumeShot( *f, FireMode::Secondary, c, STILL );
	Check( c.shots == 15, "Rifle ConsumeShot: the shot count stops at the cap 15" );
	c.shots = 10; c.age = 0.4f + 3.5f * 0.0225f;
	Check( Near( NextAccuracy( *f, c ), 1.0f, 1e-4f ), "Rifle decay: 10 shots, 0.4 s + 3 steps later -> k = 7" );
	c.shots = 10; c.age = 0.4f + 8.5f * 0.0225f;
	Check( Near( NextAccuracy( *f, c ), 0.3f + 8.0f / 215.0f, 1e-4f ), "Rifle decay: 10 shots, 0.4 s + 8 steps later -> k = 2 (acc 0.3 + 8/215)" );
	c.shots = 3; c.age = 10.0f;
	Check( Near( NextAccuracy( *f, c ), 0.2f, 1e-6f ), "Rifle decay: fully decayed -> rested 0.2" );
	AdvanceAge( c, 1.0f );

	// the other profiles are not changed by the new kind
	const Profile *awp = GetProfile( WEAPON_AWP ), *m3 = GetProfile( WEAPON_M3 ), *colt = GetProfile( WEAPON_COLTPYTHON );
	State u;
	ResetState( *usp, u );
	Check( usp && awp && m3 && colt && Near( NextSpread( *usp, FireMode::Primary, u, STILL ), 0.1f * ( 1.0f - 0.92f ), 1e-5f ) && Near( NextSpread( *m3, FireMode::Primary, u, STILL ), 0.0675f, 1e-6f )
		&& awp->kind == ProfileKind::Settle && colt->kind == ProfileKind::Pistol, "the USP, Colt, AWP and M3 profiles are unchanged by the Rifle kind (spot values)" );
}

// P12r: the AUG A3 profile (CS AUG formula, [RGD] wpn_aug.cpp:92-117): the same cone in Semi and Full-Auto, the zoom never matters
static void TestAugA3Profile( void )
{
	const Profile *a = GetProfile( WEAPON_AUGA3 );
	Check( a && a->kind == ProfileKind::Rifle && !strcmp( a->csName, "AUG" ) && a->crosshair.gap == CrosshairGap::Spread, "P12r GetProfile 19 -> the AUG, Rifle archetype, Spread crosshair gap" );
	if( !a )
		return;
	State s;
	ResetState( *a, s );
	Check( Near( NextAccuracy( *a, s ), 0.2f, 1e-6f ), "P12r AUG NextAccuracy k=0 -> 0.2 (rested)" );
	State k = s;
	k.shots = 1; k.age = 0.0f;
	Check( Near( NextAccuracy( *a, k ), 0.30465f, 1e-4f ), "P12r AUG NextAccuracy k=1 -> 0.30465" );
	k.shots = 5;
	Check( Near( NextAccuracy( *a, k ), 0.88140f, 1e-4f ), "P12r AUG NextAccuracy k=5 -> 0.88140" );
	k.shots = 6;
	Check( Near( NextAccuracy( *a, k ), 1.0f, 1e-6f ), "P12r AUG NextAccuracy k=6 -> 1.0 (capped)" );
	Check( Near( NextSpread( *a, FireMode::Primary, s, STILL ), 0.004f, 1e-5f ), "P12r AUG standing rest spread 0.004 (0.02 x 0.2)" );
	Check( Near( NextSpread( *a, FireMode::Primary, s, AIR ), 0.035f + 0.4f * 0.2f, 1e-5f ), "P12r AUG air rest spread 0.035 + 0.4 x 0.2 = 0.115" );
	Check( Near( NextSpread( *a, FireMode::Primary, s, RUN ), 0.035f + 0.07f * 0.2f, 1e-5f ), "P12r AUG running rest spread 0.035 + 0.07 x 0.2" );
	bool same = true;
	const Movement tiers[] = { STILL, DUCK, RUN, AIR };
	for( const Movement &mv : tiers )
		for( int shots = 0; shots <= 15; shots += 5 )
		{
			State t = s;
			t.shots = shots; t.age = 0.0f;
			same = same && NextSpread( *a, ModeForTrigger( *a, 2 ), t, mv ) == NextSpread( *a, ModeForTrigger( *a, 1 ), t, mv );
		}
	Check( same, "P12r AUG: Full-Auto and Semi give the same spread in every tier and at every shot count (CS has no full-auto penalty for the AUG)" );
	Check( auga3::KickFor( true, false, 100.0f ).upBase == 1.0f && auga3::KickFor( false, false, 0.0f ).upBase == 1.25f && auga3::KickFor( false, true, 50.0f ).upBase == 1.0f
		&& auga3::KickFor( true, true, 0.0f ).upBase == 0.575f && auga3::KickFor( true, false, 0.0f ).upBase == 0.625f, "P12r auga3::KickFor: moving, then air, then ducking, else standing (CS order)" );
}

// P12s: the AR-10 profile (Settle archetype reproducing the CS SG550 formula, [RGD] wpn_sg550.cpp:96-136)
static void TestAR10Profile( void )
{
	const Profile *p = GetProfile( WEAPON_AR10 );
	Check( p && p->kind == ProfileKind::Settle && !strcmp( p->csName, "SG550" ), "P12s GetProfile 20 -> the AR-10, Settle archetype" );
	if( !p )
		return;
	const Profile &a = *p;
	const FireMode P = FireMode::Primary, U = FireMode::Secondary;
	const float u = 0.025f;
	const Movement RUN150 = { true, false, 80.0f };	// the move speed (150 before the real speeds)
	const Movement DUCKRUN = { true, true, 200.0f };
	State s;
	ResetState( a, s );
	s.age = 0.0f;
	Check( Near( NextSpread( a, P, s, STILL ), 0.0175f, 1e-5f ) && Near( NextSpread( a, P, s, DUCK ), 0.014f, 1e-5f ), "P12s AR-10 scoped right after a shot: standing 0.0175, ducking 0.014" );
	s.age = 0.25f;
	Check( Near( NextSpread( a, P, s, STILL ), 0.013125f, 2e-5f ), "P12s AR-10 scoped standing 0.25 s after a shot: 0.0131 (CS acc 0.7375)" );
	s.age = AR10_SETTLE_TIME;
	Check( Near( NextSpread( a, P, s, STILL ), 0.001f, 1e-5f ) && Near( NextSpread( a, P, s, DUCK ), 0.0008f, 1e-5f ), "P12s AR-10 scoped settled (0.943 s): standing 0.001, ducking 0.0008" );
	s.age = 5.0f;
	Check( Near( NextSpread( a, P, s, STILL ), 0.001f, 1e-5f ), "P12s AR-10 scoped standing at 5 s: still 0.001" );
	bool unscoped = true, moving = true, air = true;
	const float ages[] = { 0.0f, 0.25f, 0.5f, AR10_SETTLE_TIME, 3.0f };
	for( float age : ages )
	{
		State t;
		ResetState( a, t );
		t.age = age;
		unscoped = unscoped && Near( NextSpread( a, U, t, STILL ), NextSpread( a, P, t, STILL ) + u, 1e-5f ) && Near( NextSpread( a, U, t, DUCK ), NextSpread( a, P, t, DUCK ) + u, 1e-5f );
		moving = moving && Near( NextSpread( a, P, t, RUN150 ), 0.15f, 1e-5f ) && Near( NextSpread( a, P, t, RUN ), 0.15f, 1e-5f ) && Near( NextSpread( a, P, t, DUCKRUN ), 0.15f, 1e-5f )
			&& Near( NextSpread( a, U, t, RUN150 ), 0.15f + u, 1e-5f );
		air = air && Near( NextSpread( a, P, t, AIR ), 0.1575f, 1e-5f ) && Near( NextSpread( a, U, t, AIR ), 0.1575f + u, 1e-5f );
	}
	Check( unscoped, "P12s AR-10 unscoped = scoped + 0.025 (standing and ducking, at five ages)" );
	Check( moving, "P12s AR-10 moving at 80 u/s or faster: 0.15 at every age (+ 0.025 unscoped)" );
	Check( air, "P12s AR-10 air: 0.1575 at every age (TF deviation, OQ-S4), + 0.025 unscoped" );
	State m;
	ResetState( a, m );
	m.age = AR10_SETTLE_TIME;
	Check( Near( NextSpread( a, P, m, { true, false, 45.0f } ), 0.001f + ( 0.15f - 0.001f ) * ( 35.0f / 70.0f ), 1e-4f ), "P12s AR-10 45 u/s settled: the AWP movement blend (10 -> 80 u/s)" );
	State k;
	ResetState( a, k );
	k.age = 0.0f;
	ResetState( a, k );
	Check( k.age == 0.0f, "P12s AR-10 ResetState keeps the age (Settle: the clock survives holster, deploy and reload)" );
	MarkRested( k );
	Check( Near( NextSpread( a, P, k, STILL ), 0.001f, 1e-5f ), "P12s AR-10 MarkRested: the next shot is the settled one" );
	State c;
	ResetState( a, c );
	MarkRested( c );
	const float first = ConsumeShot( a, P, c, STILL );
	Check( Near( first, 0.001f, 1e-5f ) && c.age == 0.0f && c.shots == 0 && Near( NextSpread( a, P, c, STILL ), 0.0175f, 1e-5f ), "P12s AR-10 ConsumeShot( rested ): 0.001, then age 0 and the next spread 0.0175" );
}

// P13b: the HK MP7 profile (Shots archetype, the CS MP5 Navy formula, [RGD] wpn_mp5navy.cpp:72,76,88-91; the live profile equals the fixture kFixtureMP5Navy)
static void TestMP7Profile( void )
{
	const Profile *p = GetProfile( WEAPON_MP7 );
	Check( p && p->kind == ProfileKind::Shots && !strcmp( p->csName, "MP7" ) && p->shotsDivisor == 220.1f && p->shotsBase == 0.45f && p->shotsAccMax == 0.75f
		&& p->decayDelay == 0.4f && p->decayStep == 0.0225f && p->shotsCap == 15, "P13b GetProfile 22 -> the MP7, Shots archetype with the CS numbers (220.1, 0.45, 0.75, 0.4 s, 0.0225 s, cap 15)" );
	if( !p )
		return;
	const Profile &m = *p;
	const FireMode P = FireMode::Primary;
	const float mp5Expect[] = { 0.0f, 0.0182f, 0.0187f, 0.0196f, 0.0209f, 0.0225f, 0.0245f, 0.0269f, 0.0296f, 0.0300f, 0.0300f };
	State s;
	ResetState( m, s );
	bool ok = true;
	for( int i = 0; i < 11; i++ )
	{
		if( !Near( NextSpread( m, P, s, STILL ), mp5Expect[i], 0.00006f ))
			ok = false;
		s.shots = i + 1 > 15 ? 15 : i + 1;
		s.age = 0.0f;
	}
	Check( ok, "P13b MP7 standing spread by shot 0..10 equals the CS MP5 Navy table (0, 0.0182 .. 0.0296, 0.0300)" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.1500f ) && Near( NextSpread( m, P, s, RUN ), 0.0450f ) && Near( NextSpread( m, P, s, DUCK ), 0.0150f ),
		"P13b MP7 maximum: air 0.15, moving 0.045 (x1.5), ducking 0.015 (x0.5)" );
	s.shots = 5; s.age = 0.4f + 0.0225f * 2.0f + 0.001f;
	State k;
	ResetState( m, k );
	k.shots = 3; k.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, k, STILL ), 1e-6f ), "P13b MP7 decay: 5 shots, 0.4 s + two steps later -> counted as 3 shots" );
	s.shots = 40; s.age = 0.0f;
	k.shots = 15;
	Check( Near( NextSpread( m, P, s, STILL ), 0.0300f ) && Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, k, STILL ), 1e-6f ), "P13b MP7 cap: 40 counted shots give the 15 shot spread (0.0300)" );
	bool same = true;
	for( int shots = 0; shots <= 15; shots++ )
		for( float age : { 0.0f, 0.3f, 0.5f, 1.0f } )
		{
			State a, b;
			ResetState( m, a ); ResetState( kFixtureMP5Navy, b );
			a.shots = b.shots = shots; a.age = b.age = age;
			for( const Movement &mv : { STILL, DUCK, RUN, AIR } )
				same = same && Near( NextSpread( m, P, a, mv ), NextSpread( kFixtureMP5Navy, P, b, mv ), 1e-7f ) && Near( NextSpread( m, FireMode::Secondary, a, mv ), NextSpread( m, P, a, mv ), 1e-7f );
		}
	Check( same, "P13b MP7 equals the MP5 Navy fixture in every tier, shot count and age; Secondary equals Primary (one bullet mode)" );
	const Sustained su = SustainedFor( WEAPON_MP7 );
	Check( su.minAccuracy == kDefaultMinAccuracy && su.drop == kDefaultAccuracyDrop && su.stableTime == kDefaultAccuracyStableTime && su.burstDrop == kDefaultAccuracyDrop,
		"P13b SustainedFor( MP7 ) -> the defaults (min 70, drop 1, stable 1.5 s)" );
}

// P13c: the FN P90 profile (Rifle archetype with no offsets, the CS P90 formula, [RGD] wpn_p90.cpp:73-84, :95-98)
static void TestP90Profile( void )
{
	const Profile *p = GetProfile( WEAPON_P90 );
	Check( p && p->kind == ProfileKind::Rifle && !strcmp( p->csName, "P90" ) && p->rifle.accRest == 0.2f && p->rifle.accBase == 0.45f && p->rifle.accDivisor == 175.0f
		&& p->rifle.accMax == 1.0f && p->rifle.exponent == 2 && p->decayDelay == 0.4f && p->decayStep == 0.0225f && p->shotsCap == 15, "P13c GetProfile 23 -> the P90, Rifle archetype with the CS numbers (rest 0.2, 0.45 + k^2 / 175, max 1.0, decay 0.4 s / 0.0225 s, cap 15)" );
	if( !p )
		return;
	const Profile &m = *p;
	const FireMode P = FireMode::Primary;
	const float expect[] = { 0.009f, 0.02051f, 0.02128f, 0.02256f, 0.02436f, 0.02668f, 0.02951f, 0.03285f, 0.03671f, 0.04108f, 0.045f, 0.045f };
	State s;
	ResetState( m, s );
	bool ok = true;
	for( int i = 0; i < 12; i++ )
	{
		if( !Near( NextSpread( m, P, s, STILL ), expect[i], 0.00002f ))
			ok = false;
		s.shots = i + 1 > 15 ? 15 : i + 1;
		s.age = 0.0f;
	}
	Check( ok, "P13c P90 standing spread by shot 0..11: 0.009 at rest (acc 0.2), 0.0205 .. 0.0411, then 0.045 (acc capped at 1.0)" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.3f ) && Near( NextSpread( m, P, s, RUN ), 0.115f ) && Near( NextSpread( m, P, s, DUCK ), 0.045f ) && Near( NextSpread( m, P, s, STILL ), 0.045f ),
		"P13c P90 maximum: air 0.3, moving 0.115 (at 118 u/s or more), ducking and standing 0.045 (CS has no ducking term)" );
	const Movement WALK125 = { true, false, 65.0f };
	Check( Near( NextSpread( m, P, s, WALK125 ), 0.045f + ( 0.115f - 0.045f ) * ( 64.0f / 146.5f ), 1e-5f ), "P13c P90 65 u/s: the linear speed blend of the Rifle kind (not the CS step above 170 u/s)" );
	s.shots = 0; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.06f ) && Near( NextSpread( m, P, s, RUN ), 0.023f ), "P13c P90 rested: air 0.06, moving 0.023 (acc 0.2)" );
	State k;
	ResetState( m, k );
	s.shots = 5; s.age = 0.4f + 0.0225f * 2.0f + 0.001f;
	k.shots = 3; k.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, k, STILL ), 1e-6f ), "P13c P90 decay: 5 shots, 0.4 s + two steps later -> counted as 3 shots" );
	s.shots = 40; s.age = 0.0f;
	k.shots = 15; k.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, k, STILL ), 1e-6f ) && Near( NextSpread( m, P, s, STILL ), 0.045f ), "P13c P90 cap: 40 counted shots give the 15 shot spread (0.045)" );
	bool same = true;
	for( int shots = 0; shots <= 15; shots++ )
		for( const Movement &mv : { STILL, DUCK, RUN, AIR } )
		{
			State b;
			ResetState( m, b );
			b.shots = shots; b.age = 0.0f;
			same = same && Near( NextSpread( m, FireMode::Secondary, b, mv ), NextSpread( m, P, b, mv ), 1e-7f ) && Near( ModeForTrigger( m, 2 ) == FireMode::Secondary ? NextSpread( m, FireMode::Secondary, b, mv ) : 0.0f, NextSpread( m, P, b, mv ), 1e-7f );
		}
	Check( same, "P13c P90: Full-Auto (Secondary) and Semi (Primary) share one cone in every tier and at every shot count" );
	const Sustained su = SustainedFor( WEAPON_P90 );
	Check( su.minAccuracy == kDefaultMinAccuracy && su.drop == kDefaultAccuracyDrop && su.stableTime == kDefaultAccuracyStableTime && su.burstDrop == kDefaultAccuracyDrop, "P13c SustainedFor( P90 ) -> the defaults (min 70, drop 1, stable 1.5 s)" );
}

// P14v: the AK-47 profile (Rifle archetype, the CS AK-47 formula [RGD] wpn_ak47.cpp:75-100) and its 2 % sustained-fire override
static void TestAK47Profile( void )
{
	const Profile *p = GetProfile( WEAPON_AK47 );
	Check( p && p->kind == ProfileKind::Rifle && !strcmp( p->csName, "AK-47" ) && p->rifle.accRest == 0.2f && p->rifle.accBase == 0.35f && p->rifle.accDivisor == 200.0f
		&& p->rifle.accMax == 1.25f && p->rifle.exponent == 3 && p->decayDelay == 0.4f && p->decayStep == 0.0225f && p->shotsCap == 15,
		"P14v GetProfile 28 -> the AK-47, Rifle archetype with the CS numbers (rest 0.2, 0.35 + k^3 / 200, max 1.25, decay 0.4 s / 0.0225 s, cap 15)" );
	if( !p )
		return;
	const Profile &m = *p;
	const FireMode P = FireMode::Primary;
	// acc = 0.2 at rest, 0.355 / 0.39 / 0.485 / 0.67 / 0.975 for 1..5 counted shots, 1.25 from the 6th; standing spread 0.0275 x acc
	const float acc[] = { 0.2f, 0.355f, 0.39f, 0.485f, 0.67f, 0.975f, 1.25f, 1.25f };
	State s;
	ResetState( m, s );
	bool ok = true;
	for( int i = 0; i < 8; i++ )
	{
		if( !Near( NextSpread( m, P, s, STILL ), 0.0275f * acc[i], 0.00002f ))
			ok = false;
		s.shots = i + 1;
		s.age = 0.0f;
	}
	Check( ok, "P14v AK-47 standing spread by shot 0..7: 0.0055 at rest, 0.0098, 0.0107, 0.0133, 0.0184, 0.0268, then 0.0344 (acc capped at 1.25)" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.04f + 0.4f * 1.25f ) && Near( NextSpread( m, P, s, RUN ), 0.04f + 0.07f * 1.25f ) && Near( NextSpread( m, P, s, DUCK ), 0.0275f * 1.25f ) && Near( NextSpread( m, P, s, STILL ), 0.0275f * 1.25f ),
		"P14v AK-47 maximum: air 0.54, moving 0.1275 (at 118 u/s or more), ducking and standing 0.0344 (CS has no ducking term)" );
	s.shots = 0; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.04f + 0.4f * 0.2f ) && Near( NextSpread( m, P, s, RUN ), 0.04f + 0.07f * 0.2f ), "P14v AK-47 rested: air 0.12, moving 0.054 (acc 0.2)" );
	State k;
	ResetState( m, k );
	s.shots = 5; s.age = 0.4f + 0.0225f * 2.0f + 0.001f;
	k.shots = 3; k.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, k, STILL ), 1e-6f ), "P14v AK-47 decay: 5 shots, 0.4 s + two steps later -> counted as 3 shots" );
	bool same = true;
	for( int shots = 0; shots <= 15; shots++ )
		for( const Movement &mv : { STILL, DUCK, RUN, AIR } )
		{
			State b;
			ResetState( m, b );
			b.shots = shots; b.age = 0.0f;
			same = same && Near( NextSpread( m, FireMode::Secondary, b, mv ), NextSpread( m, P, b, mv ), 1e-7f );
		}
	Check( same, "P14v AK-47: Full-Auto (Secondary) equals Primary in every tier and at every shot count (CS has no full-auto term)" );
}

// P14w: the MAC-10 profile (Rifle archetype with no offsets, the CS MAC-10 formula [RGD] wpn_mac10.cpp:67-90) and its default sustained fire
static void TestMac10Profile( void )
{
	const Profile *p = GetProfile( WEAPON_MAC10 );
	Check( p && p->kind == ProfileKind::Rifle && !strcmp( p->csName, "MAC-10" ) && p->rifle.accRest == 0.15f && p->rifle.accBase == 0.6f && p->rifle.accDivisor == 200.0f
		&& p->rifle.accMax == 1.65f && p->rifle.exponent == 3 && p->decayDelay == 0.4f && p->decayStep == 0.0225f && p->shotsCap == 15,
		"P14w GetProfile 29 -> the MAC-10, Rifle archetype with the CS numbers (rest 0.15, 0.6 + k^3 / 200, max 1.65, decay 0.4 s / 0.0225 s, cap 15)" );
	if( !p )
		return;
	const Profile &m = *p;
	const FireMode P = FireMode::Primary;
	// acc = 0.15 at rest, 0.605 / 0.64 / 0.735 / 0.92 / 1.225 for 1..5 counted shots, 1.65 from the 6th; standing spread 0.03 x acc
	const float acc[] = { 0.15f, 0.605f, 0.64f, 0.735f, 0.92f, 1.225f, 1.65f, 1.65f };
	State s;
	ResetState( m, s );
	bool ok = true;
	for( int i = 0; i < 8; i++ )
	{
		if( !Near( NextSpread( m, P, s, STILL ), 0.03f * acc[i], 0.00002f ))
			ok = false;
		s.shots = i + 1;
		s.age = 0.0f;
	}
	Check( ok, "P14w MAC-10 standing spread by shot 0..7: 0.0045 at rest, 0.018, 0.0192, 0.022, 0.0276, 0.0368, then 0.0495 (acc capped at 1.65)" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.375f * 1.65f ) && Near( NextSpread( m, P, s, RUN ), 0.03f * 1.65f ) && Near( NextSpread( m, P, s, DUCK ), 0.03f * 1.65f ) && Near( NextSpread( m, P, s, STILL ), 0.03f * 1.65f ),
		"P14w MAC-10 maximum: air 0.619, moving, ducking and standing all 0.0495 (CS has no moving or ducking term)" );
	s.shots = 3; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, s, RUN ), 1e-7f ) && Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, s, DUCK ), 1e-7f ), "P14w MAC-10: standing = ducking = moving at any shot count" );
	s.shots = 0; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.375f * 0.15f ), "P14w MAC-10 rested in the air: 0.375 x 0.15" );
	State k;
	ResetState( m, k );
	s.shots = 5; s.age = 0.4f + 0.0225f * 2.0f + 0.001f;
	k.shots = 3; k.age = 0.0f;
	Check( Near( NextSpread( m, P, s, STILL ), NextSpread( m, P, k, STILL ), 1e-6f ), "P14w MAC-10 decay: 5 shots, 0.4 s + two steps later -> counted as 3 shots" );
	bool same = true;
	for( int shots = 0; shots <= 15; shots++ )
		for( const Movement &mv : { STILL, DUCK, RUN, AIR } )
		{
			State b;
			ResetState( m, b );
			b.shots = shots; b.age = 0.0f;
			same = same && Near( NextSpread( m, FireMode::Secondary, b, mv ), NextSpread( m, P, b, mv ), 1e-7f );
		}
	Check( same, "P14w MAC-10: Full-Auto (Secondary) equals Primary in every tier and at every shot count" );
	const Sustained su = SustainedFor( WEAPON_MAC10 );
	Check( Near( su.minAccuracy, kDefaultMinAccuracy ) && Near( su.drop, kDefaultAccuracyDrop ) && Near( su.stableTime, kDefaultAccuracyStableTime ) && Near( su.burstDrop, kDefaultAccuracyDrop ) && Near( su.maxSpread, kSustainedMaxSpread ),
		"P14w SustainedFor( MAC-10 ) = the defaults { 70, 1, 1.5 }" );
}

// P15d: the C4 fires no shot, so the per-shot sustained drop never applies: it is exempt by construction (no profile, no SustainedFor row, the defaults)
static void TestAK47Mac10ModeCone( void )
{
	// P15j: Semi and Full-Auto give the AK-47 and the MAC-10 one cone (Q-J3); the sustained drop is per click in both modes
	const int ids[2] = { WEAPON_AK47, WEAPON_MAC10 };
	const Movement tiers[4] = { AIR, RUN, DUCK, STILL };
	const int shotsList[5] = { 0, 1, 5, 15, 30 };
	bool modesOk = true, coneOk = true;
	for( int w = 0; w < 2; w++ )
	{
		const Profile *p = GetProfile( ids[w] );
		modesOk = modesOk && p && ModeForTrigger( *p, 1 ) == FireMode::Primary && ModeForTrigger( *p, 2 ) == FireMode::Secondary;
		for( int t = 0; p && t < 4; t++ )
			for( int i = 0; i < 5; i++ )
			{
				State st = State(); st.accuracy = 0.0f; st.shots = shotsList[i]; st.age = 0.1f;
				coneOk = coneOk && Near( NextSpread( *p, FireMode::Primary, st, tiers[t] ), NextSpread( *p, FireMode::Secondary, st, tiers[t] ), 1e-7f );
			}
	}
	Check( modesOk, "P15j AK-47 / MAC-10: ModeForTrigger( Semi ) is Primary, ( Full-Auto ) is Secondary" );
	Check( coneOk, "P15j AK-47 / MAC-10: Primary and Secondary give the same spread (shots 0, 1, 5, 15, 30; air, moving, ducking, standing): one cone for Semi and Full-Auto" );
	const Sustained ak = SustainedFor( WEAPON_AK47 ), mac = SustainedFor( WEAPON_MAC10 );
	Check( Near( ak.drop, 2.0f ) && Near( ak.burstDrop, 2.0f ) && Near( mac.drop, kDefaultAccuracyDrop ) && Near( mac.minAccuracy, kDefaultMinAccuracy ) && Near( mac.stableTime, kDefaultAccuracyStableTime ),
		"P15j sustained fire: AK-47 drops 2 per round (Semi included), MAC-10 the defaults 1 / 70 / 1.5" );
}

static void TestC4Sustained( void )
{
	const Sustained su = SustainedFor( WEAPON_C4 );
	Check( Near( su.minAccuracy, kDefaultMinAccuracy ) && Near( su.drop, kDefaultAccuracyDrop ) && Near( su.stableTime, kDefaultAccuracyStableTime ) && Near( su.burstDrop, kDefaultAccuracyDrop ),
		"P15d SustainedFor( C4 ) = the defaults { 70, 1, 1.5 } (no row: the C4 fires no shot, exempt by construction)" );
	Check( GetProfile( WEAPON_C4 ) == NULL, "P15d GetProfile( C4 ) == nullptr (no accuracy profile: no spread, no crosshair model)" );
	Check( Near( SustainedFor( WEAPON_AK47 ).drop, 2.0f ) && Near( SustainedFor( WEAPON_AR10 ).drop, 5.0f ), "P15d the other sustained rows are untouched" );
}

// P15ao: the M4A1 profile (Rifle archetype, the CS M4A1 formula unsilenced [RGD] wpn_m4a1.cpp) and its default sustained fire
static void TestM4A1Profile( void )
{
	const Profile *p = GetProfile( WEAPON_M4A1 );
	Check( p && p->kind == ProfileKind::Rifle && !strcmp( p->csName, "M4A1" ) && p->rifle.accRest == 0.2f && p->rifle.accBase == 0.3f && p->rifle.accDivisor == 220.0f
		&& p->rifle.accMax == 1.0f && p->rifle.exponent == 3 && p->decayDelay == 0.4f && p->decayStep == 0.0225f && p->shotsCap == 15,
		"P15ao GetProfile 36 -> the M4A1, Rifle archetype with the CS numbers (rest 0.2, 0.3 + k^3 / 220, max 1.0, decay 0.4 s / 0.0225 s, cap 15)" );
	if( !p )
		return;
	const Profile &m = *p;
	const FireMode P = FireMode::Primary;
	// acc = 0.2 at rest, 0.3045 / 0.3364 / 0.4227 / 0.5909 / 0.8682 for 1..5 counted shots, 1.0 from the 6th; standing spread 0.02 x acc
	const float acc[] = { 0.2f, 0.30455f, 0.33636f, 0.42273f, 0.59091f, 0.86818f, 1.0f, 1.0f };
	State s;
	ResetState( m, s );
	bool ok = true;
	for( int i = 0; i < 8; i++ )
	{
		if( !Near( NextSpread( m, P, s, STILL ), 0.02f * acc[i], 0.00002f ) || !Near( NextSpread( m, P, s, DUCK ), 0.02f * acc[i], 0.00002f ))
			ok = false;
		s.shots = i + 1;
		s.age = 0.0f;
	}
	Check( ok, "P15ao M4A1 standing and ducking spread by shot 0..7: 0.004 at rest, 0.0061, 0.0067, 0.0085, 0.0118, 0.0174, then 0.02 (acc capped at 1.0)" );
	s.shots = 15; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.035f + 0.4f * 1.0f ) && Near( NextSpread( m, P, s, RUN ), 0.035f + 0.07f * 1.0f ) && Near( NextSpread( m, P, s, STILL ), 0.02f ),
		"P15ao M4A1 maximum: air 0.435, moving 0.105, standing 0.02" );
	s.shots = 0; s.age = 0.0f;
	Check( Near( NextSpread( m, P, s, AIR ), 0.035f + 0.4f * 0.2f ) && Near( NextSpread( m, P, s, RUN ), 0.035f + 0.07f * 0.2f ), "P15ao M4A1 rested: air 0.115, moving 0.049 (acc 0.2)" );
	bool same = true;
	for( int shots = 0; shots <= 15; shots++ )
		for( const Movement &mv : { STILL, DUCK, RUN, AIR } )
		{
			State b;
			ResetState( m, b );
			b.shots = shots; b.age = 0.0f;
			same = same && Near( NextSpread( m, FireMode::Secondary, b, mv ), NextSpread( m, P, b, mv ), 1e-7f );
		}
	Check( same, "P15ao M4A1: Full-Auto (Secondary) equals Primary in every tier and at every shot count" );
}

static void TestM4A1Sustained( void )
{
	const Sustained su = SustainedFor( WEAPON_M4A1 );
	Check( Near( su.minAccuracy, kDefaultMinAccuracy ) && Near( su.drop, kDefaultAccuracyDrop ) && Near( su.stableTime, kDefaultAccuracyStableTime ) && Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ),
		"P15ao SustainedFor( M4A1 ) = the defaults { 70, 1, 1.5 }" );
	State s;
	s.accuracy = 0.0f; s.shots = 0; s.age = 0.0f; s.sustained = 100.0f;
	for( int i = 0; i < 30; i++ )
		NoteSustainedShot( su, s );
	Check( Near( s.sustained, 70.0f ), "P15ao 30 shots from 100 %: the 70 % floor is reached and held" );
	State r = s;
	r.age = 0.0f;
	AdvanceSustained( su, r, 1.8f, STILL );
	Check( Near( r.sustained, 100.0f ), "P15ao recovery standing still: 70 -> 100 after 0.3 s hold + 1.5 s" );
	State k = s;
	k.age = 0.0f;
	AdvanceSustained( su, k, 1.5f, DUCK );
	Check( Near( k.sustained, 100.0f ), "P15ao recovery crouched: the whole range takes 1.2 s" );
	State mv = s;
	mv.age = 0.0f;
	AdvanceSustained( su, mv, 3.0f, RUN );
	Check( Near( mv.sustained, 70.0f ), "P15ao recovery is paused while moving" );
}

// P15ap (human 2026-12-09: "the accuracy should be similar to AWP"): the Scout runs on the AWP's Settle tiers through the same shared path; the settle timing is its own bolt
// cycle (hold 1.25 s, then 1.0 s). Settled = age >= 2.25 s. The CS flat per-stance cone is NOT used.
static void TestScoutProfile( void )
{
	const Profile *pp = GetProfile( WEAPON_SCOUT );
	const Profile *aw = NpcProfile( WEAPON_AWP );
	Check( pp && aw && pp->kind == ProfileKind::Settle && !strcmp( pp->csName, "Scout" ), "P15ap GetProfile( Scout ) -> the Scout, Settle archetype" );
	if( !pp || !aw )
		return;
	const Profile &a = *pp;
	const FireMode P = FireMode::Primary, U = FireMode::Secondary;
	Check( Near( Settle( a, At( 0.0f )), 0.0f ) && Near( Settle( a, At( 1.25f )), 0.0f ) && Near( Settle( a, At( 1.75f )), 0.5f ) && Near( Settle( a, At( 2.25f )), 1.0f ) && Near( Settle( a, At( 10.0f )), 1.0f ),
		"P15ap Scout settle: 0 until the 1.25 s bolt cycle, 0.5 at 1.75 s, 1 at 2.25 s" );
	Check( Near( Sp( a, P, 10.0f, STAND0 ), 0.0050f ) && Near( Sp( a, P, 10.0f, DUCK0 ), 0.0050f ) && Near( Sp( a, P, 10.0f, M150 ), 0.0375f ) && Near( Sp( a, P, 10.0f, AIR ), 0.85f ),
		"P15ap Scout scoped settled = the AWP's: stand 0.0050, duck 0.0050, moving 0.0375, air 0.85" );
	Check( Near( Sp( a, P, 1.25f, STAND0 ), 0.0200f ) && Near( Sp( a, P, 1.75f, STAND0 ), 0.0125f ) && Near( Sp( a, P, 2.25f, STAND0 ), 0.0050f ) && Near( Sp( a, P, 1.25f, DUCK0 ), 0.0125f ) && Near( Sp( a, P, 1.25f, M150 ), 0.0750f ),
		"P15ap Scout scoped right after a bolt cycle: stand 0.0200 / 0.0125 / 0.0050 at 1.25 / 1.75 / 2.25 s, duck 0.0125, moving 0.0750" );
	bool sameTiers = true, plus008 = true;
	for( int i = 0; i < 4; i++ )
	{
		const Movement mv[4] = { STAND0, DUCK0, M150, AIR };
		for( float age : { 0.0f, 1.25f, 1.75f, 2.25f, 10.0f } )
		{
			sameTiers = sameTiers && Near( Sp( a, P, age, mv[i] ), Sp( *aw, P, age <= 1.25f ? 1.45f : ( age >= 2.25f ? 2.45f : 1.45f + ( age - 1.25f ) ), mv[i] ));
			plus008 = plus008 && Near( Sp( a, U, age, mv[i] ) - Sp( a, P, age, mv[i] ), 0.08f, 1e-4f );
		}
	}
	Check( sameTiers, "P15ap Scout scoped spread equals the AWP's at the same point of the settle (both stand, duck, moving, air)" );
	Check( plus008, "P15ap Scout unscoped = scoped + 0.08 (the AWP's add) at every settle point" );
	State s = At( 10.0f );
	const float first = ConsumeShot( a, P, s, STAND0 );
	Check( Near( first, 0.0050f ) && s.age == 0.0f && Near( NextSpread( a, P, s, STAND0 ), 0.0200f ), "P15ap Scout: a settled shot 0.0050, the next one right after it 0.0200 (not the flat CS cone)" );
	AdvanceAge( s, 1.25f );
	const bool at125 = Near( NextSpread( a, P, s, STAND0 ), 0.0200f );
	AdvanceAge( s, 1.0f );
	Check( at125 && Near( NextSpread( a, P, s, STAND0 ), 0.0050f ), "P15ap Scout after a shot: 0.0200 at 1.25 s, 0.0050 at 2.25 s" );
	Check( Near( Sp( a, P, 1.25f, S80 ), 0.0475f ) && Near( Sp( a, P, 10.0f, S80 ), 0.02125f, 1e-5f ), "P15ap Scout 45 u/s: the sniper blend 10 -> 80 u/s, 0.0475 right after the bolt, 0.0213 settled" );
}

static void TestScoutSustained( void )
{
	const Sustained su = SustainedFor( WEAPON_SCOUT );
	Check( Near( su.minAccuracy, SCOUT_SUSTAINED_MIN ) && Near( su.drop, SCOUT_SUSTAINED_DROP ) && Near( su.stableTime, SCOUT_SUSTAINED_STABLE_TIME ) && Near( su.minAccuracy, 70.0f ) && Near( su.drop, 1.0f ) && Near( su.stableTime, 1.5f ),
		"P15ap SustainedFor( Scout ) = { 70, 1, 1.5 }, the explicit row (sniper rule)" );
	State s;
	s.accuracy = 0.0f; s.shots = 0; s.age = 0.0f; s.sustained = 100.0f;
	NoteSustainedShot( su, s );
	Check( Near( s.sustained, 99.0f ), "P15ap Scout: one shot drops 1 percentage point" );
	for( int i = 0; i < 40; i++ )
		NoteSustainedShot( su, s );
	Check( Near( s.sustained, 70.0f ), "P15ap Scout: sustained shots reach the 70 % floor and stay" );
	State r = s;
	r.age = 0.0f;
	AdvanceSustained( su, r, 1.8f, STILL );
	Check( Near( r.sustained, 100.0f ), "P15ap Scout recovery standing still: 70 -> 100 within 1.5 s (after the hold)" );
	State k = s;
	k.age = 0.0f;
	AdvanceSustained( su, k, 1.5f, DUCK );
	Check( Near( k.sustained, 100.0f ), "P15ap Scout recovery crouched: the whole range takes 1.2 s" );
	State mv = s;
	mv.age = 0.0f;
	AdvanceSustained( su, mv, 3.0f, RUN );
	Check( Near( mv.sustained, 70.0f ), "P15ap Scout recovery is paused while moving" );
}

static void TestAK47Sustained( void )
{
	const Sustained su = SustainedFor( WEAPON_AK47 );
	Check( Near( su.minAccuracy, 70.0f ) && Near( su.drop, 2.0f ) && Near( su.stableTime, 1.5f ) && Near( su.burstDrop, 2.0f ) && Near( su.maxSpread, kSustainedMaxSpread ), "P14v SustainedFor( AK-47 ) = { 70, 2, 1.5, burst 2 }" );
	Check( Near( SustainedFor( WEAPON_FAMASG2 ).drop, 2.0f ) && Near( SustainedFor( WEAPON_AR10 ).drop, 5.0f ) && SustainedFor( WEAPON_P90 ).drop == kDefaultAccuracyDrop, "P14v the other overrides are untouched (FAMAS 2, AR-10 5, P90 the default 1)" );
	State s;
	s.accuracy = 0.0f; s.shots = 0; s.age = 0.0f; s.sustained = 100.0f;
	float seq[16];
	for( int i = 0; i < 16; i++ )
	{
		NoteSustainedShot( su, s );
		seq[i] = s.sustained;
	}
	Check( Near( seq[0], 98.0f ) && Near( seq[1], 96.0f ) && Near( seq[13], 72.0f ) && Near( seq[14], 70.0f ) && Near( seq[15], 70.0f ), "P14v 16 shots from 100 %: 98, 96, ... 72, 70 after 15 shots, then the floor holds at 70" );
	State r = s;
	r.age = 0.0f;
	AdvanceSustained( su, r, 1.8f, STILL );
	Check( Near( r.sustained, 100.0f ), "P14v recovery standing still: 70 -> 100 after 0.3 s hold + 1.5 s" );
	State k = s;
	k.age = 0.0f;
	AdvanceSustained( su, k, 1.5f, DUCK );
	Check( Near( k.sustained, 100.0f ), "P14v recovery crouched: the whole range takes 1.2 s (1.2 + 0.3 hold = 1.5 s)" );
	State h = s;
	h.age = 0.0f;
	AdvanceSustained( su, h, 0.9f, STILL );
	Check( Near( h.sustained, 70.0f + 30.0f / 1.5f * 0.6f, 1e-3f ), "P14v recovery is linear: 0.6 s after the hold gives 12 points" );
	State mv = s;
	mv.age = 0.0f;
	AdvanceSustained( su, mv, 3.0f, RUN );
	Check( Near( mv.sustained, 70.0f ), "P14v recovery is paused while moving" );
}

// P13d: the Dragunov profile (Settle archetype reproducing the CS G3SG1 formula, [RGD] wpn_g3sg1.cpp:91-131, built like the AR-10) and its sustained-fire properties
static void TestDragunovProfile( void )
{
	const Profile *p = GetProfile( WEAPON_DRAGUNOV );
	Check( p && p->kind == ProfileKind::Settle && !strcmp( p->csName, "G3SG1" ), "P13d GetProfile 24 -> the Dragunov, Settle archetype" );
	if( !p )
		return;
	const Profile &d = *p;
	const FireMode P = FireMode::Primary, U = FireMode::Secondary;
	const float u = 0.025f;
	const Movement RUN150 = { true, false, 80.0f };	// the move speed (150 before the real speeds)
	const Movement DUCKRUN = { true, true, 200.0f };
	State s;
	ResetState( d, s );
	s.age = 0.0f;
	Check( Near( NextSpread( d, P, s, STILL ), 0.02475f, 1e-5f ) && Near( NextSpread( d, P, s, DUCK ), 0.01575f, 1e-5f ), "P13d Dragunov scoped right after a shot: standing 0.02475, ducking 0.01575 (acc 0.55)" );
	s.age = 0.5f;
	Check( Near( NextSpread( d, P, s, STILL ), 0.055f * 0.30f, 2e-5f ), "P13d Dragunov scoped standing 0.5 s after a shot: 0.0165 (CS acc 0.70)" );
	s.age = DRAGUNOV_SETTLE_TIME;
	Check( Near( NextSpread( d, P, s, STILL ), 0.0011f, 1e-5f ) && Near( NextSpread( d, P, s, DUCK ), 0.0007f, 1e-5f ), "P13d Dragunov scoped settled (1.433 s): standing 0.0011, ducking 0.0007 (acc 0.98)" );
	s.age = 5.0f;
	Check( Near( NextSpread( d, P, s, STILL ), 0.0011f, 1e-5f ), "P13d Dragunov scoped standing at 5 s: still 0.0011" );
	bool unscoped = true, moving = true, air = true;
	const float ages[] = { 0.0f, 0.25f, 0.5f, DRAGUNOV_SETTLE_TIME, 3.0f };
	for( float age : ages )
	{
		State t;
		ResetState( d, t );
		t.age = age;
		unscoped = unscoped && Near( NextSpread( d, U, t, STILL ), NextSpread( d, P, t, STILL ) + u, 1e-5f ) && Near( NextSpread( d, U, t, DUCK ), NextSpread( d, P, t, DUCK ) + u, 1e-5f );
		moving = moving && Near( NextSpread( d, P, t, RUN150 ), 0.15f, 1e-5f ) && Near( NextSpread( d, P, t, RUN ), 0.15f, 1e-5f ) && Near( NextSpread( d, P, t, DUCKRUN ), 0.15f, 1e-5f )
			&& Near( NextSpread( d, U, t, RUN150 ), 0.15f + u, 1e-5f );
		air = air && Near( NextSpread( d, P, t, AIR ), 0.2025f, 1e-5f ) && Near( NextSpread( d, U, t, AIR ), 0.2025f + u, 1e-5f );
	}
	Check( unscoped, "P13d Dragunov unscoped = scoped + 0.025 (standing and ducking, at five ages)" );
	Check( moving, "P13d Dragunov moving at 80 u/s or faster: 0.15 at every age (+ 0.025 unscoped)" );
	Check( air, "P13d Dragunov air: 0.2025 at every age (the right-after-a-shot value, as the AR-10), + 0.025 unscoped" );
	Check( Near( DRAGUNOV_SETTLE_TIME, 1.4333f, 1e-3f ), "P13d Dragunov settle time 1.433 s (0.43 / 0.3)" );
	State m;
	ResetState( d, m );
	m.age = DRAGUNOV_SETTLE_TIME;
	Check( Near( NextSpread( d, P, m, { true, false, 45.0f } ), 0.0011f + ( 0.15f - 0.0011f ) * ( 35.0f / 70.0f ), 1e-4f ), "P13d Dragunov 45 u/s settled: the AWP movement blend (10 -> 80 u/s)" );
	State c;
	ResetState( d, c );
	MarkRested( c );
	const float first = ConsumeShot( d, P, c, STILL );
	Check( Near( first, 0.0011f, 1e-5f ) && c.age == 0.0f && c.shots == 0 && Near( NextSpread( d, P, c, STILL ), 0.02475f, 1e-5f ), "P13d Dragunov ConsumeShot( rested ): 0.0011, then age 0 and the next spread 0.02475" );
}

// P13d: the sustained-fire properties of the Dragunov (sniper rule: all three explicit): drop 5 %, min 65 %, stable 1.5 s (1.2 s crouched), paused while moving
static void TestDragunovSustained( void )
{
	const Sustained su = SustainedFor( WEAPON_DRAGUNOV );
	Check( Near( su.minAccuracy, 65.0f ) && Near( su.drop, 5.0f ) && Near( su.stableTime, 1.5f ) && Near( su.burstDrop, 5.0f ) && Near( su.maxSpread, kSustainedMaxSpread ), "P13d SustainedFor( Dragunov ) = { 65, 5, 1.5, burst 5 }" );
	Check( Near( SustainedFor( WEAPON_AR10 ).minAccuracy, 70.0f ) && Near( SustainedFor( WEAPON_DRAGUNOV ).drop, SustainedFor( WEAPON_AR10 ).drop ) && Near( SustainedFor( WEAPON_DRAGUNOV ).stableTime, SustainedFor( WEAPON_AR10 ).stableTime ),
		"P13d the Dragunov takes the AR-10's drop and stable time; the AR-10 keeps its 70 % floor" );
	State s;
	s.accuracy = 0.0f; s.shots = 0; s.age = 0.0f; s.sustained = 100.0f;
	float seq[10];
	for( int i = 0; i < 10; i++ )
	{
		NoteSustainedShot( su, s );
		seq[i] = s.sustained;
	}
	Check( Near( seq[0], 95.0f ) && Near( seq[1], 90.0f ) && Near( seq[2], 85.0f ) && Near( seq[3], 80.0f ) && Near( seq[4], 75.0f ) && Near( seq[5], 70.0f ) && Near( seq[6], 65.0f ) && Near( seq[7], 65.0f ) && Near( seq[9], 65.0f ),
		"P13d 10 shots from 100 %: 95, 90, 85, 80, 75, 70, 65, then the floor holds at 65" );
	State r = s;
	r.age = 0.0f;
	AdvanceSustained( su, r, 1.8f, STILL );
	Check( Near( r.sustained, 100.0f ), "P13d recovery standing still: 65 -> 100 after 0.3 s hold + 1.5 s" );
	State h = s;
	h.age = 0.0f;
	AdvanceSustained( su, h, 0.9f, STILL );
	Check( Near( h.sustained, 65.0f + 35.0f / 1.5f * 0.6f, 1e-3f ), "P13d recovery is linear: 0.6 s after the hold gives 14 points" );
	State k = s;
	k.age = 0.0f;
	AdvanceSustained( su, k, 1.5f, DUCK );
	Check( Near( k.sustained, 100.0f ), "P13d recovery crouched: the whole range takes 1.2 s (1.2 + 0.3 hold = 1.5 s)" );
	State mv = s;
	mv.age = 0.0f;
	AdvanceSustained( su, mv, 3.0f, RUN );
	Check( Near( mv.sustained, 65.0f ), "P13d recovery is paused while moving" );
	State ar = s;
	ar.sustained = 100.0f;
	for( int i = 0; i < 10; i++ )
		NoteSustainedShot( SustainedFor( WEAPON_AR10 ), ar );
	Check( Near( ar.sustained, 70.0f ), "P13d (control) the AR-10 floors at 70 with the same drop" );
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

// P12n: the crosshair gap model is profile data
static void TestCrosshairParams( void )
{
	const Profile *m3 = GetProfile( WEAPON_M3 );
	if( !m3 )
	{
		Check( false, "CrosshairParams: the M3 profile exists" );
		return;
	}
	const CrosshairParams &c = m3->crosshair;
	Check( c.gap == CrosshairGap::Range && Near( c.restRange, 393.7f, 1e-3f ) && Near( c.shotRange, 2362.2f, 1e-3f )
		&& Near( c.anchorGap, 4.0f, 1e-3f ) && Near( c.maxGap, 48.0f, 1e-3f ), "M3 crosshair = { Range, 393.7, 2362.2, 4, 48 } (10 m, 60 m)" );
	Check( Near( c.shotRange / c.restRange, 6.0f, 1e-4f ), "M3 crosshair: the shot range is 6 x the rest range (60 m / 10 m)" );
	const int others[3] = { WEAPON_HKUSP, WEAPON_COLTPYTHON, WEAPON_AWP };
	bool spread = true;
	for( int i = 0; i < 3; i++ )
	{
		const Profile *p = GetProfile( others[i] );
		spread = spread && p && p->crosshair.gap == CrosshairGap::Spread;
	}
	Check( spread, "USP, Colt Python and AWP keep the Spread crosshair model" );
	Check( kFixtureGlock18.crosshair.gap == CrosshairGap::Spread && kFixtureDeagle.crosshair.gap == CrosshairGap::Spread
		&& kFixtureMP5Navy.crosshair.gap == CrosshairGap::Spread && kFixtureM3.crosshair.gap == CrosshairGap::Spread, "the test fixtures read Spread" );
	bool fixedOnly = true;
	int ranges = 0;
	for( int id = 0; id < 32; id++ )
	{
		const Profile *p = GetProfile( id );
		if( p && p->crosshair.gap == CrosshairGap::Range )
		{
			ranges++;
			fixedOnly = fixedOnly && p->kind == ProfileKind::Fixed;
		}
	}
	Check( fixedOnly && ranges == 2, "every Range crosshair profile (ids 0..31) is Fixed kind; only the M3 and the XM1014 (P14l) use it" );
	const Movement WALK = { true, false, 68.75f };	// the walk key (real speeds)
	const float stand = TierBase( *m3, FireMode::Primary, STILL );
	Check( Near( TierBase( *m3, FireMode::Primary, AIR ) / stand, 2.0f, 1e-4f ) && Near( TierBase( *m3, FireMode::Primary, RUN ) / stand, 1.5f, 1e-4f )
		&& Near( TierBase( *m3, FireMode::Primary, DUCK ) / stand, 0.5f, 1e-4f ), "M3 cone ratio to standing: air 2, run 1.5, duck 0.5 (the crosshair coneRatio)" );
	const float walk = TierBase( *m3, FireMode::Primary, WALK ) / stand;
	Check( walk > 1.0f && walk < 1.5f, "M3 cone ratio while walking is between 1 and 1.5" );
	State s;
	ResetState( *m3, s );
	for( int i = 0; i < 10; i++ )
		ConsumeShot( *m3, FireMode::Primary, s, STILL );
	Check( Near( NextSpread( *m3, FireMode::Primary, s, STILL ), 0.0675f, 1e-6f ) && Near( NextSpread( *m3, FireMode::Primary, s, DUCK ), 0.03375f, 1e-6f )
		&& Near( NextSpread( *m3, FireMode::Primary, s, RUN ), 0.10125f, 1e-6f ) && Near( NextSpread( *m3, FireMode::Primary, s, AIR ), 0.135f, 1e-6f ),
		"the M3 pellet cone is unchanged after 10 shots (P10a OQ-A4: the cone stays fixed)" );
}

// =====================================================================================================================
// P12u: sustained-fire accuracy (drop per shot, floor, linear recovery only while still, crouch x0.8, clamping, 100 % = no spread)
// =====================================================================================================================
static void TestSustained( void )
{
	const Sustained dflt = kDefaultSustained;
	Check( Near( dflt.minAccuracy, 70.0f ) && Near( dflt.drop, 1.0f ) && Near( dflt.stableTime, 1.5f ), "P12u defaults: min 70 %, drop 1 per shot, stable time 1.5 s (human 2026-11-30)" );
	Check( Near( kCrouchRecoveryFactor, 0.8f ) && Near( kDefaultSustained.stableTime * kCrouchRecoveryFactor, 1.2f ), "P12u: crouching recovers 20 % faster: 1.5 s -> 1.2 s" );
	{
		const Sustained a = SustainedFor( WEAPON_AR10 );
		const Sustained u = SustainedFor( WEAPON_HKUSP );
		const Sustained w = SustainedFor( WEAPON_AWP );
		Check( Near( a.drop, 5.0f ) && Near( a.minAccuracy, 70.0f ) && Near( a.stableTime, 1.5f ), "P12u AR-10: drop 5 per shot, min 70 and stable time 1.5 s (the defaults)" );
		Check( Near( u.drop, 1.0f ) && Near( w.drop, 1.0f ) && Near( w.minAccuracy, 70.0f ) && Near( w.stableTime, 1.5f ) && Near( SustainedFor( 0 ).drop, 1.0f ), "P12u: every other weapon (USP, AWP, unknown id) uses the defaults" );
	}

	// 100 % = no spread from this term; the loss is linear
	Check( Near( SustainedSpread( dflt, 100.0f ), 0.0f, 1e-7f ) && Near( SustainedSpread( dflt, 150.0f ), 0.0f, 1e-7f ), "P12u: 100 % accuracy adds exactly zero spread (above 100 clamps)" );
	Check( Near( SustainedSpread( dflt, 70.0f ), 0.03f, 1e-6f ) && Near( SustainedSpread( dflt, 0.0f ), kSustainedMaxSpread ) && Near( SustainedSpread( dflt, -5.0f ), kSustainedMaxSpread ), "P12u: spread is maxSpread * loss: 70 % -> 0.03, 0 % -> 0.10 (below 0 clamps)" );
	Check( Near( SustainedSpread( dflt, 85.0f ) * 2.0f, SustainedSpread( dflt, 70.0f ), 1e-6f ), "P12u: the spread is linear in the loss" );

	// clamping
	{
		const Sustained c = MakeSustained( 150.0f, 250.0f, -3.0f );
		const Sustained d = MakeSustained( -20.0f, -1.0f, 2.0f );
		Check( Near( c.minAccuracy, 100.0f ) && Near( c.drop, 100.0f ) && Near( c.stableTime, 0.0f ) && Near( d.minAccuracy, 0.0f ) && Near( d.drop, 0.0f ) && Near( d.stableTime, 2.0f ), "P12u MakeSustained clamps min to [0,100], drop to [0,100], stable time to >= 0" );
	}

	// P12y: the per-mode drop: burstDrop follows drop unless set; clamped to [0,100]
	{
		const Sustained a = MakeSustained( 70.0f, 3.0f, 1.5f ), b = MakeSustained( 70.0f, 2.0f, 1.5f, 4.0f ), c = MakeSustained( 70.0f, 2.0f, 1.5f, 400.0f );
		Check( Near( a.burstDrop, 3.0f ) && Near( b.drop, 2.0f ) && Near( b.burstDrop, 4.0f ) && Near( c.burstDrop, 100.0f ) && Near( kDefaultSustained.burstDrop, kDefaultSustained.drop ), "P12y MakeSustained: burstDrop = drop when not given, else its own clamped value; the default row has burstDrop = drop 1" );
		State st = State(); st.sustained = 100.0f;
		Sustained burst = b; burst.drop = b.burstDrop;
		NoteSustainedShot( b, st ); NoteSustainedShot( burst, st );
		Check( Near( st.sustained, 94.0f ), "P12y: a shot with the normal drop (2) then one with the burst drop (4) -> 94" );
	}

	// the drop per shot and the floor; the shot uses the accuracy before its own drop
	{
		const Profile *p = GetProfile( WEAPON_AR10 );
		const Sustained a = SustainedFor( WEAPON_AR10 );
		State st = State(); ResetState( *p, st );
		Check( Near( st.sustained, 100.0f ), "P12u: a new state starts at 100 %" );
		State zero = State(); ResetState( *p, zero );
		const float first = ConsumeShot( *p, FireMode::Primary, st, STILL, &a );
		Check( Near( first, NextSpread( *p, FireMode::Primary, zero, STILL ), 1e-7f ) && Near( st.sustained, 95.0f ), "P12u AR-10: the first shot has no sustained spread, then 100 -> 95" );
		float prev = 95.0f;
		bool steps = true;
		for( int i = 0; i < 5; i++ ) { ConsumeShot( *p, FireMode::Primary, st, STILL, &a ); steps = steps && Near( st.sustained, prev - 5.0f > 70.0f ? prev - 5.0f : 70.0f ); prev = st.sustained; }
		Check( steps && Near( st.sustained, 70.0f ), "P12u AR-10: -5 per shot down to the 70 % floor in six shots" );
		ConsumeShot( *p, FireMode::Primary, st, STILL, &a );
		Check( Near( st.sustained, 70.0f ), "P12u: the floor holds (a seventh shot stays at 70 %)" );
		State fresh = State(); ResetState( *p, fresh );
		const float rested = NextSpread( *p, FireMode::Primary, fresh, STILL, &a );
		const float sustained = NextSpread( *p, FireMode::Primary, st, STILL, &a );
		Check( Near( sustained - rested, 0.03f, 1e-6f ), "P12u: at the floor the next shot is 0.03 wider than a rested one, on top of the Settle spread" );
		Check( Near( NextSpread( *p, FireMode::Primary, st, STILL ), rested, 1e-7f ), "P12u: NextSpread without a Sustained argument ignores the term (existing callers unchanged)" );
		// a floor of 100 % or a drop of 0 never loses accuracy
		State z = State(); ResetState( *p, z );
		const Sustained none = MakeSustained( 100.0f, 5.0f, 1.5f ), nodrop = MakeSustained( 70.0f, 0.0f, 1.5f );
		ConsumeShot( *p, FireMode::Primary, z, STILL, &none ); ConsumeShot( *p, FireMode::Primary, z, STILL, &nodrop );
		Check( Near( z.sustained, 100.0f ), "P12u: min 100 % or drop 0 keeps 100 %" );
	}
	// drop 1 (the default): 30 shots reach the floor, quantised to 0.01
	{
		const Profile *p = GetProfile( WEAPON_HKUSP );
		State st = State(); ResetState( *p, st );
		for( int i = 0; i < 12; i++ ) ConsumeShot( *p, FireMode::Primary, st, STILL, &dflt );
		Check( Near( st.sustained, 88.0f ), "P12u default: 12 shots at 1 per shot -> 88 %" );
		for( int i = 0; i < 40; i++ ) ConsumeShot( *p, FireMode::Primary, st, STILL, &dflt );
		Check( Near( st.sustained, 70.0f ), "P12u default: the floor is 70 %" );
		Check( Near( QuantizeSustained( 87.3349f ), 87.33f, 1e-4f ) && Near( QuantizeSustained( 87.336f ), 87.34f, 1e-4f ), "P12u: QuantizeSustained rounds to 0.01" );
	}

	// recovery
	{
		const Sustained a = SustainedFor( WEAPON_AR10 );
		State st = State(); st.sustained = 70.0f; st.age = 10.0f;
		AdvanceSustained( a, st, 0.75f, STILL );
		Check( Near( st.sustained, 85.0f, 1e-3f ), "P12u recovery: standing still, 0.75 s of 1.5 s -> 70 + 15 = 85 % (linear)" );
		AdvanceSustained( a, st, 0.75f, STILL );
		Check( Near( st.sustained, 100.0f, 1e-3f ), "P12u recovery: the full range 70 -> 100 takes the stable time 1.5 s" );
		AdvanceSustained( a, st, 5.0f, STILL );
		Check( Near( st.sustained, 100.0f ), "P12u recovery: never above 100 %" );
		State d = State(); d.sustained = 70.0f; d.age = 10.0f;
		AdvanceSustained( a, d, 1.2f, DUCK );
		Check( Near( d.sustained, 100.0f, 1e-3f ), "P12u recovery: crouching, 1.2 s (0.8 x 1.5) restores the full range" );
		State d2 = State(); d2.sustained = 70.0f; d2.age = 10.0f;
		AdvanceSustained( a, d2, 0.6f, DUCK );
		State s2 = State(); s2.sustained = 70.0f; s2.age = 10.0f;
		AdvanceSustained( a, s2, 0.6f, STILL );
		Check( Near( d2.sustained, 85.0f, 1e-3f ) && Near( s2.sustained, 82.0f, 1e-3f ), "P12u recovery: 0.6 s crouched 70 -> 85, standing 70 -> 82 (the crouch is 1.25 x as fast)" );
		// moving pauses it (does not reset it)
		State m = State(); m.sustained = 80.0f; m.age = 10.0f;
		AdvanceSustained( a, m, 2.0f, RUN );
		Check( Near( m.sustained, 80.0f ), "P12u recovery: moving pauses it, the value is kept" );
		const Movement walk = { true, false, 9.0f }, slow = { true, false, 10.0f }, crouchWalk = { true, true, 60.0f };
		AdvanceSustained( a, m, 0.1f, slow ); AdvanceSustained( a, m, 0.1f, crouchWalk ); AdvanceSustained( a, m, 0.1f, AIR );
		Check( Near( m.sustained, 80.0f ), "P12u recovery: 10 u/s and above, crouch-walking and the air all pause it" );
		AdvanceSustained( a, m, 0.15f, walk );
		Check( m.sustained > 80.0f && IsStill( walk ) && !IsStill( slow ) && !IsStill( AIR ) && IsStill( DUCK ), "P12u recovery: below 10 u/s on the ground counts as still" );
		// the hold after a shot: a weapon fired at its cycle rate keeps losing accuracy
		State h = State(); h.sustained = 70.0f; h.age = 0.0f;
		AdvanceSustained( a, h, 0.25f, STILL );
		Check( Near( h.sustained, 70.0f ), "P12u recovery: nothing runs in the first 0.3 s after a shot (0.25 s)" );
		h.age = 0.25f;
		AdvanceSustained( a, h, 0.15f, STILL );
		Check( Near( h.sustained, 70.0f + 30.0f / 1.5f * 0.1f, 1e-3f ), "P12u recovery: only the part of a step beyond the hold counts (0.1 s of 0.15 s)" );
		// a floor above the value lifts it; stable time 0 = instant
		State f = State(); f.sustained = 10.0f; f.age = 10.0f;
		AdvanceSustained( a, f, 0.0f, STILL );
		Check( Near( f.sustained, 70.0f ), "P12u: a value below the floor is lifted to it" );
		const Sustained instant = MakeSustained( 70.0f, 5.0f, 0.0f );
		AdvanceSustained( instant, f, 0.01f, STILL );
		Check( Near( f.sustained, 100.0f ), "P12u: stable time 0 recovers at once while still" );
		State neg = State(); neg.sustained = 70.0f; neg.age = 10.0f;
		AdvanceSustained( a, neg, -1.0f, STILL );
		Check( Near( neg.sustained, 70.0f ), "P12u recovery: a non-positive step is ignored" );
	}
	// sustained fire at the AR-10 cycle (0.25 s, standing): it keeps losing; resting restores it
	{
		const Profile *p = GetProfile( WEAPON_AR10 );
		const Sustained a = SustainedFor( WEAPON_AR10 );
		State st = State(); ResetState( *p, st ); MarkRested( st );
		for( int shot = 0; shot < 8; shot++ )
		{
			ConsumeShot( *p, FireMode::Primary, st, STILL, &a );
			for( int i = 0; i < 25; i++ ) { AdvanceSustained( a, st, 0.01f, STILL ); AdvanceAge( st, 0.01f ); }
		}
		Check( st.sustained < 80.0f, "P12u AR-10: eight shots 0.25 s apart, standing still: the accuracy is far below 100 % (never keeps it)" );
		for( int i = 0; i < 190; i++ ) { AdvanceSustained( a, st, 0.01f, STILL ); AdvanceAge( st, 0.01f ); }
		Check( Near( st.sustained, 100.0f, 0.5f ), "P12u AR-10: 1.9 s of rest (0.3 s hold + 1.5 s) restores it" );
	}
	// networking: the x100 scale with the 0.004 bias round-trips to the same value on the client
	{
		bool same = true;
		for( int i = 0; i <= 10000; i += 7 )
		{
			const float v = QuantizeSustained( i / 100.0f );
			const float sent = floorf(( v + 0.004f ) * 100.0f ) / 100.0f;	// the delta encoder truncates
			same = same && Near( QuantizeSustained( sent ), v, 1e-4f );
		}
		Check( same, "P12u networking: sustained * 100 with the 0.004 bias survives the truncating delta encoder (client re-quantises to the server value)" );
	}
	// the other kinds: the term adds to Pistol / Fixed too; one ConsumeShot = one trigger pull = one drop
	{
		State st = State(); st.sustained = 70.0f;
		const Profile *m3 = GetProfile( WEAPON_M3 ), *usp = GetProfile( WEAPON_HKUSP );
		State r = State(); ResetState( *m3, r );
		Check( Near( NextSpread( *m3, FireMode::Primary, st, STILL, &dflt ) - NextSpread( *m3, FireMode::Primary, r, STILL, &dflt ), 0.03f, 1e-6f )
			&& Near( NextSpread( *usp, FireMode::Primary, st, STILL, &dflt ) - NextSpread( *usp, FireMode::Primary, st, STILL ), 0.03f, 1e-6f ), "P12u: the term is added on the Fixed (M3) and Pistol (USP) kinds as well" );
		State s1 = State(); ResetState( *m3, s1 );
		ConsumeShot( *m3, FireMode::Primary, s1, STILL, &dflt );
		Check( Near( s1.sustained, 99.0f ), "P12u: one ConsumeShot (one trigger pull, 8 M3 pellets) drops 1 point once" );
	}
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
	TestGetProfile();
	TestTierBase();
	TestNextAccuracyPistol();
	TestNextAccuracyShots();
	TestConsumeShot();
	TestProfileTable();
	TestSequences();
	TestFrameRate();
	TestHelpers();
	TestUSP();
	TestColtPython();
	TestAWP();
	TestAWPSettle();
	TestAWPSpeedBlend();
	TestAWPHolster();
	TestAWPKick();
	TestScoutProfile();	// P15ap
	TestScoutSustained();	// P15ap
	TestM3Profile();
	TestXM1014Profile();
	TestSerbuProfile();	// P15ca.9
	TestGlock18Profile();
	TestDeagleProfile();	// P15ay.1
	TestFiveSevenProfile();	// P15bl.1
	TestBerettaM9Profile();	// P15ca.8
	TestP228Profile();	// P15ca.13
	TestGalilProfile();	// P15ay.2
	TestUMP45Profile();	// P15bf.1
	TestCrosshairParams();
	TestRifleKind();
	TestAugA3Profile();
	TestCsKickBack();
	TestAR10Profile();
	TestMP7Profile();
	TestP90Profile();
	TestAK47Profile();	// P14v
	TestMac10Profile();	// P14w
	TestAK47Sustained();
	TestM4A1Profile();	// P15ao
	TestM4A1Sustained();	// P15ao
	TestAK47Mac10ModeCone();	// P15j
	TestC4Sustained();	// P15d
	TestDragunovProfile();
	TestDragunovSustained();
	TestDragunovPunch();
	TestCsSniperPunch();
	TestSustained();	// P12u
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
