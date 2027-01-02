/*
tf_accuracy.cpp - Tactical Force P15dg: the shared accuracy model (one accuracy percentage per gun)

The human's weapon table (2027-01-03) is kWeaponAccuracy below; the values live in the weapon headers. Since P15dg.3 it is the only accuracy model in the game:
players and single-player NPCs use it. The Counter-Strike per-kind formulas (ReGameDLL_CS pistol recovery, shots counter, rifle cubic, sniper settle) are deleted;
the shots-fired count with its P10a decay (ReGameDLL_CS weapons.cpp:1124-1154: 0.4 s delay, one shot per 0.0225 s, cap 15) stays only as the input of the
Counter-Strike kick (tf_recoil), not as accuracy.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/


#include "tf_accuracy.h"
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
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/ump45.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include <math.h>

namespace tf_accuracy
{

namespace
{
float Clampf( float v, float lo, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }
}

bool IsStill( const Movement &mv )
{
	return mv.onGround && mv.speed2D < kStillSpeed;
}

float AccuracyFromSpread( float spread )
{
	return Clampf( 1.0f - spread / kAccuracyRefSpread, 0.0f, 1.0f );
}

// ---- P15dg.1: one accuracy percentage per gun instance (see tf_accuracy.h) ----
namespace
{
// The human's final table (2027-01-03): the values live in the weapon headers (<W>_MAX_ACCURACY, _MIN_ACCURACY, _ACCURACY_DROP, _ACCURACY_RESTORE_TIME)
#define TF_ACC_ROW( id, W ) { id, { W##_MAX_ACCURACY, W##_MIN_ACCURACY, W##_ACCURACY_DROP, W##_ACCURACY_DROP, W##_ACCURACY_RESTORE_TIME } }
struct AccuracyEntry { int weaponId; WeaponAccuracy acc; };
constexpr AccuracyEntry kWeaponAccuracy[] = {
	TF_ACC_ROW( WEAPON_HKUSP, HKUSP ),
	TF_ACC_ROW( WEAPON_GLOCK18, GLOCK18 ),
	TF_ACC_ROW( WEAPON_BERETTAM9, BERETTAM9 ),
	TF_ACC_ROW( WEAPON_FIVESEVEN, FIVESEVEN ),
	TF_ACC_ROW( WEAPON_P228, P228 ),
	TF_ACC_ROW( WEAPON_DEAGLE, DEAGLE ),
	TF_ACC_ROW( WEAPON_COLTPYTHON, COLTPYTHON ),
	TF_ACC_ROW( WEAPON_MP5NAVY, MP5 ),
	TF_ACC_ROW( WEAPON_MP7, MP7 ),
	TF_ACC_ROW( WEAPON_UMP45, UMP45 ),
	TF_ACC_ROW( WEAPON_TMP, TMP ),
	TF_ACC_ROW( WEAPON_P90, P90 ),
	TF_ACC_ROW( WEAPON_MAC10, MAC10 ),
	TF_ACC_ROW( WEAPON_AUGA3, AUGA3 ),
	TF_ACC_ROW( WEAPON_M4A1, M4A1 ),
	TF_ACC_ROW( WEAPON_AK47, AK47 ),
	TF_ACC_ROW( WEAPON_GALIL, GALIL ),
	TF_ACC_ROW( WEAPON_SG552, SG552 ),
	{ WEAPON_FAMASG2, { FAMASG2_MAX_ACCURACY, FAMASG2_MIN_ACCURACY, FAMASG2_ACCURACY_DROP, FAMASG2_ACCURACY_BURST_DROP, FAMASG2_ACCURACY_RESTORE_TIME } },
	TF_ACC_ROW( WEAPON_AWP, AWP ),
	TF_ACC_ROW( WEAPON_SCOUT, SCOUT ),
	TF_ACC_ROW( WEAPON_AR10, AR10 ),
	TF_ACC_ROW( WEAPON_DRAGUNOV, DRAGUNOV ),
	TF_ACC_ROW( WEAPON_M3, M3 ),
	TF_ACC_ROW( WEAPON_XM1014, XM1014 ),
	TF_ACC_ROW( WEAPON_SERBU, SERBU ),
};
#undef TF_ACC_ROW

constexpr ShotgunPattern kShotgunPatterns[] = {
	{ WEAPON_M3, M3_CONE, { CrosshairGap::Range, M3_XHAIR_REST_RANGE, M3_XHAIR_SHOT_RANGE, M3_XHAIR_ANCHOR_GAP, M3_XHAIR_MAX_GAP } },
	{ WEAPON_XM1014, XM1014_CONE, { CrosshairGap::Range, XM1014_XHAIR_REST_RANGE, XM1014_XHAIR_SHOT_RANGE, XM1014_XHAIR_ANCHOR_GAP, XM1014_XHAIR_MAX_GAP } },
	{ WEAPON_SERBU, SERBU_CONE, { CrosshairGap::Range, SERBU_XHAIR_REST_RANGE, SERBU_XHAIR_SHOT_RANGE, SERBU_XHAIR_ANCHOR_GAP, SERBU_XHAIR_MAX_GAP } },
};

// the deficit the stance and the cap allow: at least the stance floor, at most cap - min (the value never sits below min)
float ClampDeficit( const WeaponAccuracy &w, const Optic &o, bool zoomed, float deficit, const Movement &mv )
{
	const float hi = Cap( w, o, zoomed ) - w.minAccuracy;
	float lo = DeficitFloor( mv );
	if( lo > hi )
		lo = hi;
	if( deficit < lo )
		deficit = lo;
	if( deficit > hi )
		deficit = hi;
	return deficit < 0.0f ? 0.0f : deficit;
}
}

WeaponAccuracy MakeWeaponAccuracy( float maxAccuracy, float minAccuracy, float drop, float restoreTime, float burstDrop )
{
	WeaponAccuracy w;
	w.maxAccuracy = Clampf( maxAccuracy, 0.0f, 100.0f );
	w.minAccuracy = Clampf( minAccuracy, 0.0f, w.maxAccuracy );
	w.drop = Clampf( drop, 0.0f, 100.0f );
	w.burstDrop = burstDrop < 0.0f ? w.drop : Clampf( burstDrop, 0.0f, 100.0f );
	w.restoreTime = restoreTime < 0.01f ? 0.01f : restoreTime;
	return w;
}

#ifdef TF_DEV_TESTS
// Dev-only (P10b E14, P15dg.3): lets a test give any weapon id an accuracy row at run time. Empty by default.
static int g_overrideId[8];
static const WeaponAccuracy *g_overrideRow[8];
static int g_overrideCount = 0;

void DevSetAccuracyOverride( int weaponId, const WeaponAccuracy *row )
{
	for( int i = 0; i < g_overrideCount; i++ )
	{
		if( g_overrideId[i] == weaponId )
		{
			g_overrideRow[i] = row;
			return;
		}
	}
	if( row && g_overrideCount < 8 )
	{
		g_overrideId[g_overrideCount] = weaponId;
		g_overrideRow[g_overrideCount++] = row;
	}
}
#endif

const WeaponAccuracy *AccuracyFor( int weaponId )
{
#ifdef TF_DEV_TESTS
	for( int i = 0; i < g_overrideCount; i++ )
		if( g_overrideId[i] == weaponId && g_overrideRow[i] )
			return g_overrideRow[i];
#endif
	for( const AccuracyEntry &e : kWeaponAccuracy )
		if( e.weaponId == weaponId )
			return &e.acc;
	return nullptr;
}

const ShotgunPattern *PatternFor( int weaponId )
{
	for( const ShotgunPattern &p : kShotgunPatterns )
		if( p.weaponId == weaponId )
			return &p;
	return nullptr;
}

float QuantizeSeconds( float seconds )
{
	return (float)( floor( (double)seconds * 1000.0 + 0.5 ) / 1000.0 );
}

float QuantizePercent( float points )
{
	return (float)( floor( (double)points * 100.0 + 0.5 ) / 100.0 );
}

float Cap( const WeaponAccuracy &w, const Optic &o, bool zoomed )
{
	const float c = w.maxAccuracy + ( zoomed ? o.maxBonus : 0.0f );
	return c > 100.0f ? 100.0f : c;
}

float DeficitFloor( const Movement &mv )
{
	return mv.ducking ? 0.0f : kStandingMargin;
}

float Current( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	const float v = Cap( w, o, zoomed ) - ClampDeficit( w, o, zoomed, s.deficit, mv );
	return v < w.minAccuracy ? w.minAccuracy : v;
}

MoveClass ClassOf( const Movement &mv )
{
	if( !mv.onGround )
		return MoveClass::Air;
	if( mv.speed2D < kStillSpeed )
		return MoveClass::Still;
	return mv.speed2D <= tf_speed::kRunThreshold ? MoveClass::Walk : MoveClass::Run;
}

const char *MoveClassName( MoveClass c )
{
	switch( c )
	{
	case MoveClass::Still: return "still";
	case MoveClass::Walk: return "walk";
	case MoveClass::Run: return "run";
	default: return "air";
	}
}

float MovementPenalty( const Movement &mv )
{
	switch( ClassOf( mv ))
	{
	case MoveClass::Still: return 0.0f;
	case MoveClass::Walk: return kWalkPenalty;
	case MoveClass::Run: return kRunPenalty;
	default: return kAirPenalty;
	}
}

float ShotAccuracy( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	const float v = Current( w, o, zoomed, s, mv ) - MovementPenalty( mv );
	return v < 0.0f ? 0.0f : v;
}

float SpreadForPercent( float percent )
{
	return kAccuracyRefSpread * ( 1.0f - Clampf( percent, 0.0f, 100.0f ) / 100.0f );
}

float NextShotSpread( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	return SpreadForPercent( ShotAccuracy( w, o, zoomed, s, mv ));
}

int RecoilShots( const AccuracyState &s )
{
	const double over = (double)s.age - (double)kRecoilDecayDelay;
	const int decayed = over > 0.0 ? (int)floor( over / (double)kRecoilDecayStep ) : 0;
	const int k = s.shots - decayed;
	return k > 0 ? k : 0;
}

float ConsumeAccuracyShot( const WeaponAccuracy &w, const Optic &o, bool zoomed, bool burstMode, AccuracyState &s, const Movement &mv )
{
	const float spread = NextShotSpread( w, o, zoomed, s, mv );
	const float d = ClampDeficit( w, o, zoomed, s.deficit, mv );
	const float drop = ( burstMode ? w.burstDrop : w.drop ) * ( zoomed ? 1.0f - o.dropCut : 1.0f );
	s.deficit = QuantizePercent( ClampDeficit( w, o, zoomed, d + drop, mv ));	// the movement penalty never touches the stored value
	s.crouchIdle = 0.0f;
	const int k = RecoilShots( s ) + 1;
	s.shots = k > kRecoilShotsCap ? kRecoilShotsCap : k;
	s.age = 0.0f;
	return spread;
}

void AdvanceAccuracy( const WeaponAccuracy &w, const Optic &o, bool zoomed, AccuracyState &s, float dt, const Movement &mv, float readySeconds )
{
	if( dt <= 0.0f )
		return;
	if( mv.onGround && mv.ducking && mv.speed2D < kStillSpeed )
	{
		s.crouchIdle += dt;
		if( s.crouchIdle > kCrouchIdleCap )
			s.crouchIdle = kCrouchIdleCap;
	}
	else
		s.crouchIdle = 0.0f;
	s.age += dt;
	if( s.age > kAgeCap )
		s.age = kAgeCap;
	s.deficit = ClampDeficit( w, o, zoomed, s.deficit, mv );
	if( !mv.onGround || mv.speed2D >= kStillSpeed )
		return;	// moving or in the air: the restore pauses, it does not reset
	const float ready = Clampf( readySeconds, 0.0f, dt );
	const float fast = mv.ducking ? Clampf( s.crouchIdle - kCrouchIdleTime, 0.0f, ready ) : 0.0f;
	const float slow = ready - fast;
	const float floorDef = DeficitFloor( mv );
	if( slow > 0.0f && s.deficit > kStandingMargin )
	{
		const float v = s.deficit - slow / w.restoreTime;
		s.deficit = v < kStandingMargin ? kStandingMargin : v;
	}
	if( fast > 0.0f )
	{
		const float v = s.deficit - fast / ( w.restoreTime * kCrouchRecoveryFactor );
		s.deficit = v < floorDef ? floorDef : v;
	}
	s.deficit = ClampDeficit( w, o, zoomed, s.deficit, mv );
}

float ReadySeconds( float nextAttackAfterStep, float dt, bool burstRunning )
{
	if( burstRunning )
		return 0.0f;
	return Clampf( -nextAttackAfterStep, 0.0f, dt > 0.0f ? dt : 0.0f );
}

float RecoveredPercent( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv )
{
	const float cap = Cap( w, o, zoomed );
	const float best = cap - DeficitFloor( mv );	// the best value the stance reaches
	if( best <= w.minAccuracy )
		return 100.0f;
	return Clampf( 100.0f * ( Current( w, o, zoomed, s, mv ) - w.minAccuracy ) / ( best - w.minAccuracy ), 0.0f, 100.0f );
}

void MarkRested( AccuracyState &s )
{
	s.deficit = 0.0f;
	s.crouchIdle = 0.0f;
	s.shots = 0;
	s.age = kAgeCap;
}

}
