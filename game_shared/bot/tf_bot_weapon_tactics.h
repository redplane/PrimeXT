/*
tf_bot_weapon_tactics.h - Tactical Force P15cf.4: bots fight by the weapon they hold (engine-free, both DLLs)
The range bands (close < 8 m, medium 8-30 m, long > 30 m, 1 m = 39.37 u) with a small hysteresis, the weapon kind from the registry class, the fire mode a rifle
wants per band, the zoom rule of sniper and marksman rifles, and the close-in rule of shotguns (5 m) and submachine guns (10 m).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "weapons/tf_trigger_mode.h"

namespace tf_bot
{
constexpr float kUnitsPerMeter = 39.37f;
constexpr float kCloseBandM = 8.0f, kLongBandM = 30.0f, kBandHysteresisM = 0.5f;				// D4.1
constexpr float kShotgunCloseM = 5.0f, kSmgCloseM = 10.0f, kApproachResumeM = 2.0f, kRushM = 4.0f;		// D4.6
constexpr float kShotgunUsefulM = 15.0f, kSmgUsefulM = 30.0f;							// D4.7
constexpr float kCoverHopU = 512.0f, kCoverHopGainU = 96.0f, kCoverHopPause = 0.4f, kApproachStuckSeconds = 3.0f;
constexpr float kApproachProgressU = 32.0f;									// getting this much nearer counts as progress
constexpr float kModeSwitchRetry = 0.6f, kModeSwitchGiveUp = 1.5f, kModeSwitchCooldown = 3.0f;			// D4.4
constexpr float kModeSwitchQuietS = 1.0f;						// P15ct.1 (R1): no enemy Seen for this long before a fire-mode switch may start
constexpr int kShortBurstMin = 2, kShortBurstMax = 3;
enum class Band : unsigned char { None = 0, Close, Medium, Long };
enum class WeaponKind : unsigned char { Other = 0, Pistol, Shotgun, Smg, Rifle, Marksman, Sniper };
Band BandFor( float distU, Band previous );			// D4.1; NaN or negative -> previous (None -> Close)
WeaponKind KindOf( int weaponClass );				// tf_weapon_registry::WeaponClass as int
const char *BandName( Band b );
const char *KindName( WeaponKind k );
struct ModeWant { int mode; int shortBurst; };			// mode: a tf_trigger::TriggerMode flag, 0 = leave as it is; shortBurst: rounds per short burst (0 = the P15bb.3a limit)
ModeWant WantedMode( WeaponKind k, Band b, int supportedMask, float roll );	// D4.3; roll in [0,1) picks 2 (< 0.5) or 3
int ZoomWant( WeaponKind k, Band b );				// D4.5: 1 / 0 for Sniper and Marksman, -1 for every other kind (and for no band)
float CloseInTargetU( WeaponKind k );				// D4.6: 5 m / 10 m in units, 0 = this kind does not close in
enum class Approach : unsigned char { None = 0, Hold, Cover, Rush };
Approach ApproachFor( WeaponKind k, float distU, bool closing );	// D4.6 with the 2 m resume hysteresis (closing = it was closing in last tick)
bool FireWhileClosing( WeaponKind k, float distU );		// D4.7
// P15cf.5: hard and expert bots crouch to fire at medium and long range, and stand up and take cover when hit from a better position
constexpr float kHighGroundU = 48.0f, kCrouchRetryAfter = 4.0f, kCrouchLosRecheck = 0.5f;
struct CrouchIn { Difficulty d; Band band; WeaponKind kind; Approach approach; bool standingStill, firing, reloading, crouchLosClear; float sinceOutmatched; };
bool CrouchToFire( const CrouchIn &in );			// D5.1 / D5.2
struct OutmatchIn { bool hitByTarget; float targetEyeAboveU; int myPointsSeenByHim; int hisPointsSeenByMe; };
bool Outmatched( const OutmatchIn &in );			// D5.3: hit && ( above >= kHighGroundU || ( hisSeen <= 1 && mySeen >= 2 ))
// P15ct.1 (R1): the fire-mode switch as a pure stepper. The bot never holds the trigger for a switch (holdFire is always false): it fires in the mode the weapon has and
// switches only between contacts (no enemy in sight, none Seen for kModeSwitchQuietS). A target in sight during a switch abandons it.
struct ModeSwitchState { bool active = false; int weaponId = 0, from = 0, presses = 0; float start = 0.0f, lastPress = -100.0f, cooldownUntil = 0.0f; };
struct ModeSwitchIn { int weaponId; int current; int wanted; int supportedMask; tf_trigger::SwitchBlock block; float now; bool targetInSight; float sinceSeen; };
enum class ModeEvent : unsigned char { None = 0, Started, Ok, GaveUp, Abandoned };
struct ModeSwitchOut { bool press; bool holdFire; ModeEvent event; };
ModeSwitchOut StepModeSwitch( ModeSwitchState &s, const ModeSwitchIn &in );
const char *ApproachName( Approach a );				// "hold" "cover" "rush" ("none")
}
