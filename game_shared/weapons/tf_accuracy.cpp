/*
tf_accuracy.cpp - Tactical Force P10a: shared accuracy (bullet spread) model

Sources ("[RGD]" = ReGameDLL_CS commit 1f16a7f25c14225931f8df1abc51f68d18ded839, regamedll/dlls/):
  wpn_shared/wpn_glock18.cpp:120-151 spread by state, :178-186 accuracy update, :18/:75/:280 start 0.9
  wpn_shared/wpn_deagle.cpp:78-90 spread by state, :113-121 accuracy update, :15/:63/:198 start 0.9
  wpn_shared/wpn_mp5navy.cpp:72,76 spread, :88-91 accuracy from shots fired, :13/:61/:176 start 0
  wpn_shared/wpn_m3.cpp:3 M3_CONE_VECTOR 0.0675
  weapons.cpp:1124-1154 shots-fired decay (0.4 s delay then one shot per 0.0225 s, cap 15)
  weapons.h:600 MP5N_ACCURACY_DIVISOR 220.1, :512/:595/:903/:1060 *_MAX_SPEED 250
"[CSC]" = Velaron/cs16-client commit 4120cba6ca205bed0e0b5e02a9ed51e08d73b080 cl_dll/ammo.cpp crosshair factors
(air x2, run x1.5, duck x0.5), used only for states where the CS weapon has no spread term (TF extension).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_accuracy.h"
#include "glock.h"
#include "python.h"
#include "mp5.h"
#include "shotgun.h"
#include <math.h>

namespace tf_accuracy
{

namespace
{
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
constexpr Profile kGlock = {
	ProfileKind::Pistol,
	{ 1.0f, 0.165f, 0.075f, 0.1f },		// primary: air, moving, ducking, standing
	{ 1.2f, 0.3f * 1.5f, 0.095f, 0.3f },	// secondary. moving = standing x1.5 is a TF EXTENSION (CS burst moving is 0.185, tighter than standing 0.3,
									// which breaks "moving is wider than standing"); air 1.2, ducking 0.095 and standing 0.3 are [RGD]
	0.6f, 0.9f, 0.325f, 0.275f,		// accMin accMax window rate  [RGD] wpn_glock18.cpp:178-186
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Glock-18"
};

// Desert Eagle -> Python. [RGD] wpn_deagle.cpp:78-90, :113-121
constexpr Profile kPython = {
	ProfileKind::Pistol,
	{ 1.5f, 0.25f, 0.115f, 0.13f },
	{ 1.5f, 0.25f, 0.115f, 0.13f },
	0.55f, 0.9f, 0.4f, 0.35f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"Desert Eagle"
};

// MP5 Navy -> MP5 bullets. [RGD] wpn_mp5navy.cpp:72 (air 0.2 * acc), :76 (ground 0.04 * acc).
// moving 0.04 * 1.5 and ducking 0.04 * 0.5 are TF extensions (OQ-A1).
constexpr Profile kMP5 = {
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
constexpr Profile kShotgun = {
	ProfileKind::Fixed,
	kShotgunPrimary,
	ScaleTier( kShotgunPrimary, kShotgunSecondaryRatio ),
	0.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
	"M3"
};

// Profile registry: one row per bullet weapon. Adding a weapon = add its Profile above and one row here.
struct RegistryEntry { int weaponId; const Profile *profile; };
constexpr RegistryEntry kRegistry[] = {
	{ WEAPON_GLOCK, &kGlock },
	{ WEAPON_PYTHON, &kPython },
	{ WEAPON_MP5, &kMP5 },
	{ WEAPON_SHOTGUN, &kShotgun },
};

float Clampf( float v, float lo, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

// shots-fired still counted after the decay of `age` seconds since the last shot
int EffectiveShots( const Profile &p, const State &s )
{
	double over = (double)s.age - (double)p.decayDelay;
	int decayed = over > 0.0 ? (int)floor( over / (double)p.decayStep ) : 0;
	int k = s.shots - decayed;
	return k > 0 ? k : 0;
}

float ShotsAccuracy( const Profile &p, int k )
{
	if( k <= 0 )
		return 0.0f;
	float acc = p.shotsBase + (float)( k * k ) / p.shotsDivisor;
	return acc > p.shotsAccMax ? p.shotsAccMax : acc;
}
}

#ifdef TF_DEV_TESTS
// Dev-only (P10b E14): lets a test give any weapon id a profile at run time. Empty by default.
static int g_overrideId[8];
static const Profile *g_overrideProfile[8];
static int g_overrideCount = 0;

void DevSetProfileOverride( int weaponId, const Profile *profile )
{
	for( int i = 0; i < g_overrideCount; i++ )
	{
		if( g_overrideId[i] == weaponId )
		{
			g_overrideProfile[i] = profile;
			return;
		}
	}
	if( profile && g_overrideCount < 8 )
	{
		g_overrideId[g_overrideCount] = weaponId;
		g_overrideProfile[g_overrideCount++] = profile;
	}
}
#endif

const Profile *GetProfile( int weaponId )
{
#ifdef TF_DEV_TESTS
	for( int i = 0; i < g_overrideCount; i++ )
		if( g_overrideId[i] == weaponId && g_overrideProfile[i] )
			return g_overrideProfile[i];
#endif
	for( const RegistryEntry &e : kRegistry )
		if( e.weaponId == weaponId )
			return e.profile;
	return nullptr;
}

void ResetState( const Profile &p, State &s )
{
	s.accuracy = 0.0f;
	s.shots = 0;
	s.age = kAgeCap;
	if( p.kind == ProfileKind::Pistol )
		s.accuracy = p.accMax;
}

float Quantize( float accuracy )
{
	return (float)( floor( (double)accuracy * 1000.0 + 0.5 ) / 1000.0 );
}

void AdvanceAge( State &s, float seconds )
{
	if( seconds <= 0.0f )
		return;
	s.age += seconds;
	if( s.age > kAgeCap )
		s.age = kAgeCap;
}

float NextAccuracy( const Profile &p, const State &s )
{
	switch( p.kind )
	{
	case ProfileKind::Pistol:
		return Clampf( s.accuracy + p.rate * s.age, p.accMin, p.accMax );
	case ProfileKind::Shots:
		return ShotsAccuracy( p, EffectiveShots( p, s ));
	default:
		return 1.0f;
	}
}

float SpeedBlend( float speed2D )
{
	return Clampf(( speed2D - 1.0f ) / ( kRunRef - 1.0f ), 0.0f, 1.0f );
}

float TierBase( const Profile &p, FireMode m, const Movement &mv )
{
	const Tier &t = ( m == FireMode::Secondary ) ? p.secondary : p.primary;
	if( !mv.onGround )
		return t.air;
	float still = mv.ducking ? t.duck : t.stand;
	float k = SpeedBlend( mv.speed2D );
	return still + ( t.move - still ) * k;
}

float NextSpread( const Profile &p, FireMode m, const State &s, const Movement &mv )
{
	float base = TierBase( p, m, mv );
	switch( p.kind )
	{
	case ProfileKind::Pistol:
		return base * ( 1.0f - NextAccuracy( p, s ));
	case ProfileKind::Shots:
		return base * NextAccuracy( p, s );
	default:
		return base;
	}
}

float ConsumeShot( const Profile &p, FireMode m, State &s, const Movement &mv )
{
	float spread = NextSpread( p, m, s, mv );
	if( p.kind == ProfileKind::Pistol )
	{
		float accNext = NextAccuracy( p, s );
		s.accuracy = Quantize( accNext - p.window * p.rate );
		s.age = 0.0f;
	}
	else if( p.kind == ProfileKind::Shots )
	{
		int k = EffectiveShots( p, s ) + 1;
		s.shots = k > p.shotsCap ? p.shotsCap : k;
		s.age = 0.0f;
	}
	return spread;
}

const char *TierName( const Movement &mv )
{
	if( !mv.onGround )
		return "air";
	float k = SpeedBlend( mv.speed2D );
	if( k >= 1.0f )
		return "move";
	if( k > 0.0f )
		return "walk";
	return mv.ducking ? "duck" : "stand";
}

}
