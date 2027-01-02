/*
tf_accuracy.h - Tactical Force P10a: shared accuracy (bullet spread) model
Compiled into both the client and the server DLL (game_shared/weapons/*.cpp). Pure functions, no engine calls,
so the client prediction and the server agree exactly.

Reference values come from CS 1.6 (ReGameDLL_CS, commit 1f16a7f25c14225931f8df1abc51f68d18ded839, "[RGD]")
and are cited next to the profile table in tf_accuracy.cpp.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_speed.h"


/*
Adding a weapon's accuracy profile (documentation only, nothing here is compiled)
1. In tf_accuracy.cpp add a constexpr Profile and one row in kRegistry (weapon id + &profile). Nothing else in
   the model, networking, prediction, readout or the P10b crosshair changes: they read Profile data through
   GetProfile( weaponId ) and the generic functions below.
2. In the weapon's fire code call `float spread = ConsumeShotSpread( tf_accuracy::FireMode::Primary );`
   after the empty/underwater/clip checks and pass it to FireBullets, then `NoteShotResult( dir )`.
Archetypes (ProfileKind): Pistol = Glock/Desert Eagle formula (accuracy recovers with time, each shot costs
`window * rate`); Shots = MP5/rifle formula (shots-fired counter, acc = min(base + k^2 / divisor, accMax),
decays after decayDelay, one shot per decayStep); Fixed = constant cone per tier, no sustained term;
Settle (P12g, the AWP) = a settled tier and a worst tier (right after a shot) blended by the time since the last shot:
the worst value until `holdTime`, then linearly to the settled value over `settleTime`. The clock survives holster/deploy/reload.
Crosshair (P12n): `crosshair` is Spread (zero) by default; set { CrosshairGap::Range, ... } only on a Fixed-kind profile (see kM3).
To keep an exact HL cone at rest on a Pistol profile, use base = cone / ( 1 - accMax ) with ( 1 - accMax ) a power of two (see kColtPython).
Hypothetical Colt M1911 (a Pistol archetype, CS USP-like numbers; the values are an example, not a CS source):
	constexpr Profile kM1911 = {
		ProfileKind::Pistol,
		{ 1.3f, 0.225f, 0.08f, 0.1f },	// primary: air, moving, ducking, standing
		{ 1.3f, 0.225f, 0.08f, 0.1f },	// secondary (same: one bullet mode)
		0.55f, 0.92f, 0.3f, 0.3f,	// accMin accMax window rate
		0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0,
		"M1911" };
	// ... and in kRegistry:  { WEAPON_M1911, &kM1911 },
Illustration only (the real M4A1, P15ao, is the Rifle profile kM4A1 in tf_accuracy.cpp): an M4A1-like Shots archetype: { ProfileKind::Shots, { 0.4f, 0.07f, 0.02f, 0.035f }, same,
	0,0,0,0, 220.0f, 0.3f, 0.75f, 0.4f, 0.0225f, 15, "M4A1" }.
*/
namespace tf_accuracy
{

enum class ProfileKind { Pistol, Shots, Fixed, Settle, Rifle };
enum class FireMode { Primary, Secondary };

// Spread bases per movement tier. Multiplied by the accuracy term (Fixed kind: used as is).
struct Tier { float air, move, duck, stand; };

// P12g Settle kind: the spread blends from `worst` (settle 0, right after a shot) to the settled tier (Profile::primary /
// ::secondary, settle 1). Settle = clamp(( age - holdTime ) / settleTime, 0, 1). Speed blend: still tier at or below
// stillSpeed, moving tier at or above moveSpeed, linear between (replaces SpeedBlend for this kind only).
struct SettleParams
{
	Tier worstPrimary;		// scoped, settle 0
	Tier worstSecondary;		// unscoped, settle 0
	float holdTime;			// s after a shot during which settle stays 0 (AWP: AWP_CYCLE_TIME 1.45)
	float settleTime;		// s for settle 0 -> 1 (AWP: 1.0)
	float stillSpeed;		// u/s (AWP: 10)
	float moveSpeed;		// u/s (AWP: 150)
};

// P12n: how the P10b dynamic crosshair derives its gap from the profile. Spread (default, every weapon but the M3) = the gap of the
// spread the next shot would have. Range = the gap is proportional to cone x distance: it shows the pellet spread at restRange and
// opens to the spread at shotRange on each shot. Range is exact only for a constant cone, so it is allowed for Fixed profiles only.
enum class CrosshairGap { Spread = 0, Range };
struct CrosshairParams
{
	CrosshairGap gap;
	float restRange;	// world units: distance whose pellet spread the rest crosshair shows (Range only)
	float shotRange;	// world units: distance shown right after a shot (Range only)
	float anchorGap;	// 480-line units drawn for the STANDING cone at restRange (the calibration)
	float maxGap;		// 480-line units: the Range model's cap (Spread keeps crosshair_math::kMaxGap)
};

// P12o-B Rifle kind (CS rifle formula, [RGD] wpn_famas.cpp:95-130): spread = offset + scale * acc, where scale = Profile::primary / ::secondary
// (the same for both modes of the FAMAS) and offset is the tier of RifleParams selected by FireMode (Secondary = full-auto, +0.01).
// acc(k) = accRest with no counted shots, else min( accBase + k^exponent / accDivisor, accMax ); k = the shots-fired count with the P10a decay
// (Profile::decayDelay / decayStep / shotsCap are used by this kind too).
struct RifleParams
{
	Tier offsetPrimary, offsetSecondary;
	float accRest;
	float accBase, accDivisor, accMax;
	int exponent;
};

struct Profile
{
	ProfileKind kind;
	Tier primary;
	Tier secondary;		// equal to primary when the weapon has one bullet mode
	// Pistol kind: acc = clamp(acc + rate * age, accMin, accMax); on a shot acc -= window * rate
	float accMin, accMax, window, rate;
	// Shots kind: acc(k) = min(shotsBase + k^2 / shotsDivisor, shotsAccMax)
	float shotsDivisor, shotsBase, shotsAccMax, decayDelay, decayStep;
	int shotsCap;
	const char *csName;	// readout and logs
	SettleParams settle;	// P12g: Settle kind only. Zero-filled in every existing initializer
	CrosshairParams crosshair;	// P12n: trailing, zero-filled = Spread (P10b behaviour)
	RifleParams rifle;		// P12o-B: Rifle kind only, appended after `crosshair`; zero-filled in every other initializer
};

struct Movement { bool onGround; bool ducking; float speed2D; };

// Networked weapon state (weapon_data_t: fuser1 = accuracy, iuser1 = shots, fuser4 = age).
// P12u: sustained-fire accuracy. `sustained` is a percentage (100 = the bullet goes where the crosshair centre is, the term adds no spread).
struct State { float accuracy; int shots; float age; float sustained = 100.0f; };

constexpr float kRunRef = tf_speed::kBaseMaxSpeed;	// the top speed with no weapon penalty (250 until P14c, 225 until 2026-12-05, now the real 118: running at the top speed is fully "moving")
constexpr float kAgeCap = 10.0f;
constexpr float kAccuracyRefSpread = 0.25f;	// P12g A1: spread of 0 % accuracy (CS scoped AWP moving spread)
constexpr float SpreadForAccuracy( float acc ) { return kAccuracyRefSpread * ( 1.0f - acc ); }	// A1

// P12u sustained-fire accuracy ("a weapon never keeps its accuracy under sustained fire"). The three per-weapon properties live on CBaseWeaponContext
// (m_flMinAccuracy, m_flAccuracyDrop, m_flAccuracyStableTime; SetSustainedAccuracy clamps them) and are passed here as a Sustained.
// Each shot: sustained = max( minAccuracy, sustained - drop ). Recovery: only while the player stands still on the ground (speed2D < kStillSpeed) and
// kRecoveryHold seconds after the last shot, linear: the whole range minAccuracy -> 100 takes stableTime (x kCrouchRecoveryFactor ducking, i.e. 20 % faster).
// Moving (or being in the air) PAUSES the recovery; it does not reset it. Spread added = maxSpread * ( 1 - sustained / 100 ), on top of every other term.
constexpr float kDefaultMinAccuracy = 70.0f;	// percent, human 2026-11-30
constexpr float kDefaultAccuracyDrop = 1.0f;	// percentage points per shot (once per shot: a multi-pellet M3 pull counts once, every fired round of a FAMAS burst counts, P12w)
constexpr float kDefaultAccuracyStableTime = 1.5f;	// seconds for min -> 100 standing still
constexpr float kCrouchRecoveryFactor = 0.8f;	// the effective stable time while ducking
constexpr float kStillSpeed = 10.0f;		// u/s: "standing still" (the AWP / AR-10 still speed)
constexpr float kRecoveryHold = 0.3f;		// s after a shot before the recovery runs, so a weapon fired at its cycle rate keeps losing accuracy
constexpr float kSustainedMaxSpread = 0.10f;	// spread at 0 % sustained accuracy (the term is linear in the loss; at the 70 % default floor 0.03)
struct Sustained { float minAccuracy; float drop; float stableTime; float maxSpread; float burstDrop; };	// P12y: burstDrop = the drop per round fired in Burst trigger mode (equal to drop unless a weapon overrides it)
constexpr Sustained kDefaultSustained = { kDefaultMinAccuracy, kDefaultAccuracyDrop, kDefaultAccuracyStableTime, kSustainedMaxSpread, kDefaultAccuracyDrop };
Sustained MakeSustained( float minAccuracy, float drop, float stableTime, float burstDrop = -1.0f );	// clamps: min [0,100], drop and burstDrop [0,100] (burstDrop < 0 = same as drop), stable >= 0; maxSpread the default
Sustained SustainedFor( int weaponId );	// the weapon's values (the defaults, the AR-10 row): for the HUD, which has no context in cl_lw 0
float SustainedSpread( const Sustained &su, float sustained );	// maxSpread * ( 1 - sustained / 100 ), sustained clamped to [0,100]
bool IsStill( const Movement &mv );	// on the ground and below kStillSpeed
void NoteSustainedShot( const Sustained &su, State &s );	// the drop, floored at minAccuracy, quantised to 0.01
void AdvanceSustained( const Sustained &su, State &s, float seconds, const Movement &mv );	// recovery; call BEFORE AdvanceAge (uses s.age as the time since the shot)
float QuantizeSustained( float percent );	// round to 0.01 (the network scale)

const Profile *NpcProfile( int weaponId );	// P15dd.3 D8: what a single-player NPC fires with: the AWP keeps its old sniper profile, every other id = GetProfile
const Profile *GetProfile( int weaponId );	// nullptr = not a bullet weapon (behaviour unchanged)
#ifdef TF_DEV_TESTS
void DevSetProfileOverride( int weaponId, const Profile *profile );	// dev only: nullptr clears
#endif
void ResetState( const Profile &p, State &s );	// deploy / reload / holster / construction
float NextAccuracy( const Profile &p, const State &s );	// accuracy term the next shot would use
float SpeedBlend( float speed2D );	// 0 up to the 1 u/s dead zone, 1 at kRunRef and above
float TierBase( const Profile &p, FireMode m, const Movement &mv );
float NextSpread( const Profile &p, FireMode m, const State &s, const Movement &mv, const Sustained *su = nullptr );	// spread if fired now; su = P12u term added
float ConsumeShot( const Profile &p, FireMode m, State &s, const Movement &mv, const Sustained *su = nullptr );	// the shot's spread, updates s (su: P12u term + drop)
void AdvanceAge( State &s, float seconds );	// non-positive ignored, clamped to kAgeCap
float Quantize( float accuracy );	// round to 0.001
const char *TierName( const Movement &mv );	// "air" | "move" | "walk" | "duck" | "stand"
float AccuracyFromSpread( float spread );	// P12g A1: 1 - spread / 0.25, clamped to [0, 1] (air spreads read 0)
float Settle( const Profile &p, const State &s );	// Settle kind: ( age - holdTime ) / settleTime clamped; every other kind: 1
float MoveBlend( const Profile &p, float speed2D );	// Settle kind: ( speed - stillSpeed ) / ( moveSpeed - stillSpeed ) clamped; else SpeedBlend
void MarkRested( State &s );	// age = kAgeCap: a newly obtained weapon (pick-up). The next shot is the rested one
FireMode ModeForTrigger( const Profile &p, int triggerMode );	// P12o-B: Rifle: kFullAuto (2) -> Secondary, else Primary; every other kind: Primary
const char *TierNameFor( const Profile &p, const Movement &mv );	// TierName using MoveBlend

}
