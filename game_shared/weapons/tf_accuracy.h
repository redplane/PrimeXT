/*
tf_accuracy.h - Tactical Force P10a: shared accuracy (bullet spread) model
Compiled into both the client and the server DLL (game_shared/weapons/*.cpp). Pure functions, no engine calls,
so the client prediction and the server agree exactly.

Reference values come from CS 1.6 (ReGameDLL_CS, commit 1f16a7f25c14225931f8df1abc51f68d18ded839, "[RGD]")
(the per-kind formulas are gone since P15dg.3); the model is the human's weapon table in tf_accuracy.cpp.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_speed.h"


/*
Adding a weapon's accuracy (documentation only, nothing here is compiled; P15dg)
1. In the weapon's header add <W>_MAX_ACCURACY, <W>_MIN_ACCURACY, <W>_ACCURACY_DROP and <W>_ACCURACY_RESTORE_TIME (the human names the four values),
   and one TF_ACC_ROW in kWeaponAccuracy in tf_accuracy.cpp. A shotgun also adds its pellet cone row in kShotgunPatterns.
2. In the weapon's constructor call SetAccuracy( ... ); in its fire code call `ConsumeShotSpread()` after the empty / underwater / clip checks and pass the
   spread to FireBullets. Nothing else in the model, the networking, the prediction, the readout or the crosshair changes: they read the AccuracyFor row.
A single-player NPC gun uses the same row (no optic, never zoomed; its own aim error is separate, tf_npc_aim).
*/
namespace tf_accuracy
{

// P12n: how the P10b dynamic crosshair derives its gap from the profile. Spread (default, every weapon but the M3) = the gap of the
// spread the next shot would have. Range = the gap is proportional to cone x distance: it shows the pellet spread at restRange and
// opens to the spread at shotRange on each shot. Range is exact only for a constant cone: the shotgun patterns (PatternFor) use it.
enum class CrosshairGap { Spread = 0, Range };
struct CrosshairParams
{
	CrosshairGap gap;
	float restRange;	// world units: distance whose pellet spread the rest crosshair shows (Range only)
	float shotRange;	// world units: distance shown right after a shot (Range only)
	float anchorGap;	// 480-line units drawn for the STANDING cone at restRange (the calibration)
	float maxGap;		// 480-line units: the Range model's cap (Spread keeps crosshair_math::kMaxGap)
};

struct Movement { bool onGround; bool ducking; float speed2D; };

constexpr float kAgeCap = 10.0f;			// s: the recoil age cap
constexpr float kAccuracyRefSpread = 0.25f;	// P12g A1: spread of 0 % accuracy (CS scoped AWP moving spread)
constexpr float SpreadForAccuracy( float acc ) { return kAccuracyRefSpread * ( 1.0f - acc ); }	// A1
constexpr float kCrouchRecoveryFactor = 0.8f;	// crouched and idle restores in 0.8 x the gun's restore time (20 % faster)
constexpr float kStillSpeed = 10.0f;		// u/s: "standing still"
bool IsStill( const Movement &mv );	// on the ground and below kStillSpeed
float AccuracyFromSpread( float spread );	// P12g A1: 1 - spread / 0.25, clamped to [0, 1] (air spreads read 0)

// ---- P15dg.1: one accuracy percentage per gun instance (human 2027-01-02 / 2027-01-03; decisions in plans/.../weapon-accuracy-p15dg/requirement.md) ----
// The only accuracy model of the game (players since task 113, single-player NPCs since task 114; the Counter-Strike per-kind formulas are gone).
// A gun has a max, a min, a drop per shot and a restore time (seconds per point, a per-gun value). The instance stores a DEFICIT: how many points
// it is below its cap (cap = min( 100, max + the zoomed optic's bonus )). Accuracy = max( min, cap - deficit ); spread = kAccuracyRefSpread x ( 1 - accuracy ).
// A shot fires at the accuracy minus the movement penalty (which never changes the stored value), then the deficit grows by drop x ( 1 - the optic's cut ).
// Restore only while the next shot is ready and the player is still: +1 point per restoreTime down to a deficit of kStandingMargin; crouched and idle for
// kCrouchIdleTime: +1 point per restoreTime x kCrouchRecoveryFactor down to 0. Moving or in the air: the restore pauses.
// The deficit is NOT quantised inside AdvanceAccuracy (quantising every small step drifts: 0.67 points per 200 steps of 0.01 s); the network seam quantises
// it with QuantizePercent. ConsumeAccuracyShot quantises (once per shot).
constexpr float kDefaultRestoreTime = 0.15f;	// s per point: only the default argument of MakeWeaponAccuracy; the model reads WeaponAccuracy::restoreTime
constexpr float kStandingMargin = 5.0f;		// points: standing restores only up to max - 5
constexpr float kCrouchIdleTime = 1.0f;		// s crouched, still, not firing before the fast restore to max
constexpr float kCrouchIdleCap = 10.0f;		// s (network range)
constexpr float kWalkPenalty = 5.0f, kRunPenalty = 20.0f, kAirPenalty = 40.0f;	// points, on the shot only
constexpr float kRecoilDecayDelay = 0.4f, kRecoilDecayStep = 0.0225f;	// the P10a shots-fired decay (the Counter-Strike kick input, not accuracy)
constexpr int kRecoilShotsCap = 15;

struct WeaponAccuracy { float maxAccuracy; float minAccuracy; float drop; float burstDrop; float restoreTime; };	// percent, percent, points, points per Burst round, s per point
struct Optic { float maxBonus; float dropCut; };	// points added to the max while zoomed, fraction 0..1 cut from the drop while zoomed
constexpr Optic kNoOptic = { 0.0f, 0.0f };
struct AccuracyState { float deficit = 0.0f; float crouchIdle = 0.0f; int shots = 0; float age = kAgeCap; };
enum class MoveClass { Still, Walk, Run, Air };

WeaponAccuracy MakeWeaponAccuracy( float maxAccuracy, float minAccuracy, float drop, float restoreTime = kDefaultRestoreTime, float burstDrop = -1.0f );	// clamps: max [0,100], min [0,max], drops [0,100] (burstDrop < 0 = drop), restoreTime >= 0.01
const WeaponAccuracy *AccuracyFor( int weaponId );	// the human's table; nullptr = not a gun that fires with a spread (C4, knife, shield, grenades, tools, dev weapons)
#ifdef TF_DEV_TESTS
void DevSetAccuracyOverride( int weaponId, const WeaponAccuracy *row );	// dev only (P15dg.3): a row for any weapon id at run time; nullptr clears; AccuracyFor returns it first
#endif
float Cap( const WeaponAccuracy &w, const Optic &o, bool zoomed );
float DeficitFloor( const Movement &mv );	// 0 ducking, kStandingMargin otherwise
float Current( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv );	// max( min, cap - deficit ), the deficit clamped to the stance floor and to cap - min at once
MoveClass ClassOf( const Movement &mv );
const char *MoveClassName( MoveClass c );	// "still" | "walk" | "run" | "air"
float MovementPenalty( const Movement &mv );
float ShotAccuracy( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv );	// max( 0, Current - penalty )
float SpreadForPercent( float percent );	// kAccuracyRefSpread x ( 1 - clamp( percent, 0, 100 ) / 100 )
float NextShotSpread( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv );
float ConsumeAccuracyShot( const WeaponAccuracy &w, const Optic &o, bool zoomed, bool burstMode, AccuracyState &s, const Movement &mv );	// returns the shot's spread
void AdvanceAccuracy( const WeaponAccuracy &w, const Optic &o, bool zoomed, AccuracyState &s, float dt, const Movement &mv, float readySeconds );
float ReadySeconds( float nextAttackAfterStep, float dt, bool burstRunning );	// the part of dt after the gun's next-shot timer ran out (0 while a burst runs)
float RecoveredPercent( const WeaponAccuracy &w, const Optic &o, bool zoomed, const AccuracyState &s, const Movement &mv );	// 100 = back at the best value the stance can reach
void MarkRested( AccuracyState &s );	// a newly obtained instance: deficit 0, no recoil
float QuantizePercent( float points );	// round to 0.01 (the network scale)
float QuantizeSeconds( float seconds );	// round to 0.001 (the network scale of the crouch-idle time)
int RecoilShots( const AccuracyState &s );	// the shots-fired count after the P10a decay (the Counter-Strike kick input)

// Shotgun pellet patterns: the weapon's fixed cone (the standing value of the old Fixed profile) and its range crosshair. The accuracy adds an aim error to the whole pattern.
struct ShotgunPattern { int weaponId; float cone; CrosshairParams crosshair; };
const ShotgunPattern *PatternFor( int weaponId );	// M3, XM1014, Serbu; nullptr for every other gun

}
