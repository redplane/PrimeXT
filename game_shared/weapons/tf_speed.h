/*
tf_speed.h - Tactical Force P11p: Counter-Strike movement speed as a pure function
A living player's top speed is the base speed minus the speed penalty of the held weapon, never below a walking
floor and never above the base. Shared by the server (pev->maxspeed) and the client prediction (maxspeed in
the predicted state), so both agree.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_speed
{
// Real-life speeds (human, 2026-12-05: "use the speed of a normal man normally runs"). The world scale is 1 u = 1 inch (39.37 u/m, METERS_PER_INCH):
// a normal run is about 3.0 m/s (11 km/h) = 118 u/s, a normal walk about 1.4 m/s (5 km/h) = 55 u/s. Raised by 25 % (human, 2026-12-05): run 147.5 u/s (3.75 m/s), walk 68.75 u/s (1.75 m/s).
// History: 250 (human, 2026-11-29; [RGD] weapons.h KNIFE/USP/DEAGLE_MAX_SPEED), 225 (P14c, 2026-12-01), 118 (2026-12-05), 147.5 since the 25 % raise (2026-12-05).
constexpr float kBaseMaxSpeed = 147.5f;
// the walking floor and the walk key: cl_forwardspeed 400 x cl_movespeedkey 0.171875 = 68.75 (1.75 m/s)
constexpr float kMinMaxSpeed = 68.75f;
// every speed tuned for the P14c base 225 (penalties, the sniper move blends, ladder) is scaled by kBaseMaxSpeed / 225,
// so a weapon or a threshold keeps the same share of the top speed it had
constexpr float kP14cBaseMaxSpeed = 225.0f;
constexpr float kRealScale = kBaseMaxSpeed / kP14cBaseMaxSpeed;	// 0.6556
// P15cf.11 (human, 2026-12-23: "I want to use speed 250 for ghost, so it can move faster"): a ghost's (a Rebel of a Ghost match) full run with the knife is 250 u/s. This is the one human-named
// exception to "a speed is set in real units, never a CS number". The run factor kGhostSpeedFactor = 250 / 147.5 (1.6949) multiplies the weapon / shield speed (the shield ghost runs 199.15 u/s).
// History: +10 % (162.25 u/s) in P15cf.8. Visibility fades by this speed (tf_ghost_rules).
constexpr float kGhostRunSpeed = 250.0f;
constexpr float kGhostSpeedFactor = kGhostRunSpeed / kBaseMaxSpeed;
// P15cf.11 (D28): the ghost's crouch keeps P15cf.8's +10 % (the run factor would crouch at 83 u/s, heard): a crouched ghost moves at kMinCrouchSpeed x 1.1 under every load, silent
constexpr float kGhostCrouchFactor = 1.1f;
// P15cf.8: the physics info key both sides read: the server sets it to "1" for a living ghost and "0" otherwise; the client prediction and PM_Duck read it (pmove->physinfo)
constexpr const char *kGhostPhysKey = "tfgh";
// P15ci.2 (human, 2026-12-24: "Classic zombie will have the movement speed to 250 (while running) and can be increased to 275 while using skill"): the second human-named exception to "never a CS number".
// A Classic zombie (a Zombie match) runs at 250 u/s (factor 250 / 147.5 on the knife, which has no weight penalty) and 275 u/s while his skill runs (P15ci.4); his crouch is the ghost's +10 % (kGhostCrouchFactor, 54.03 u/s, silent).
constexpr float kZombieClassicRunSpeed = 250.0f;
constexpr float kZombieClassicSkillSpeed = 275.0f;
// the physics info key both sides read (the ghost's way): the server sets it for a living zombie: "" or "0" plain, "1" a Classic zombie, "1s" a Classic zombie with his skill running (P15ci.4); the prediction, PM_Duck and the knife's hand model read it
constexpr const char *kZombiePhysKey = "tfzm";
// P15ci.8: the stagger key: the server sets "1" for tf_knockback::kZombieStaggerSeconds (0.3125 s since P15cw.1) after a human's hit shoved a zombie, "0" otherwise; the run and crouch factors of a zombie are then times kZombieStaggerFactor (a fifth). Honoured only with a zombie key.
constexpr const char *kZombieStaggerPhysKey = "tfzk";

// the two factors of a player: run (the top speed after the weapon penalty) and crouch (the crouch floor). A Special Force player and every non-Ghost player is kPlainFactors.
struct SpeedFactors { float run; float crouch; };
constexpr SpeedFactors kPlainFactors = { 1.0f, 1.0f };
constexpr SpeedFactors kGhostFactors = { kGhostSpeedFactor, kGhostCrouchFactor };
// "1" -> kGhostFactors; nullptr, "", "0" or anything else -> kPlainFactors
SpeedFactors FactorsFromKey( const char *value );
// "1" -> kGhostSpeedFactor; nullptr, "", "0" or anything else -> 1 (FactorsFromKey( value ).run)
float GhostFactorFromKey( const char *value );
// P15ci.2: the factors of a player from his two physics keys: a ghost key "1" -> the ghost's; else a zombie key ("1", "1s") -> the class's { runSpeed / kBaseMaxSpeed (275 / kBaseMaxSpeed in skill), crouchFactor }; else plain.
// A player is never both a ghost and a zombie (the two matches never run together): the ghost key wins.
SpeedFactors FactorsFromKeys( const char *ghostValue, const char *zombieValue );
// P15ci.8: the same with the stagger key: "1" multiplies a zombie's run and crouch by 0.2 (tf_knockback::kZombieStaggerFactor); any other value, a ghost and a plain player: unchanged
SpeedFactors FactorsFromKeys( const char *ghostValue, const char *zombieValue, const char *staggerValue );
constexpr float kZombieStaggerRunFactor = 0.2f;	// = tf_knockback::kZombieStaggerFactor (pinned by the self-test)

// P14c (human, 2026-12-01): a weapon's speed penalty comes from its weight. Calibrated on the AWP: its unscoped penalty (40 at the base 225,
// scaled to the real base: 26.2) at its weight (7.0 kg) gives the penalty per kilogram; every other weapon's penalty is its weight times that.
constexpr float kAwpCalibrationPenalty = 40.0f * kRealScale;
constexpr float kAwpCalibrationWeightKg = 7.0f;	// P15dd.3: the calibration of the per-kg penalty (the scoped AWP of P14c), no longer the AWP's own weight (6.5 kg)
constexpr float kPenaltyPerKg = kAwpCalibrationPenalty / kAwpCalibrationWeightKg;	// 3.746 u/s per kg (5.714 at the base 225)
// P15dd.2 (human, 2027-01-02, D4 / Q2): every zoomed weapon (a built-in scope or the ACOG) runs at 0.85 x its unzoomed top speed (its weight penalty applied first),
// never below the walk speed kMinMaxSpeed. This replaces the snipers' fixed zoom extra (39.3 u/s).
constexpr float kZoomSpeedFactor = 0.85f;
// splits the walk (68.75) from the slowest run (the zoomed 7.0 kg AWP, 103.1; P15df.1: the slowest real gun is the AWP with the 16x, 7.1 kg, 102.8): footsteps are loud above it (and only above it in multiplayer),
// and the legs play the run gait above it
constexpr float kRunThreshold = 75.0f;
// weight (kg) -> penalty (u/s); a NaN, zero or negative weight gives 0
float PenaltyFromWeight( float kg );

// clamp( kBaseMaxSpeed - penalty, kMinMaxSpeed, kBaseMaxSpeed ). A NaN or negative penalty counts as 0
// (never faster than the base); +inf or a huge penalty gives the floor.
float SpeedFromPenalty( float penalty );

// P15dd.2: the zoomed top speed of a weapon whose unzoomed top speed is unzoomedTop: max( unzoomedTop x kZoomSpeedFactor, kMinMaxSpeed ); a NaN gives kMinMaxSpeed
constexpr float ZoomedSpeed( float unzoomedTop )
{
	return ( unzoomedTop * kZoomSpeedFactor > kMinMaxSpeed ) ? unzoomedTop * kZoomSpeedFactor : kMinMaxSpeed;
}
// P15dd.2: the same rule as a penalty on top of weightPenalty: SpeedFromPenalty( wp ) - ZoomedSpeed( SpeedFromPenalty( wp )), never negative
float ZoomPenalty( float weightPenalty );

// dead or observing -> 0 (no clamp: pev->maxspeed 0 means "no limit");
// no active weapon -> SpeedFromPenalty( 0 ); otherwise SpeedFromPenalty( weaponPenalty ).
// P15cf.8 / P15cf.11: a living, unfrozen player's speed is multiplied by speedFactor (kGhostSpeedFactor for a ghost, after the weapon penalty; 1 for everybody else); a frozen, dead or observing one is never multiplied
float EffectiveMaxSpeed( bool alive, bool observing, bool hasActiveWeapon, float weaponPenalty, bool frozen = false, float speedFactor = 1.0f );

// P15e (CS SET_CLIENT_MAXSPEED( 1 )): while a player plants or defuses the bomb the top speed is 1 u/s. The server sets it; the client prediction reads it back
// from the server's value (a maxspeed in (0, kFrozenReadLimit] is a freeze), so both agree one command later.
constexpr float kFrozenSpeed = 1.0f;
constexpr float kFrozenReadLimit = 1.5f;
bool IsFrozenSpeed( float serverMaxSpeed );	// 0 < v <= kFrozenReadLimit

// P15az.11 (human, 2026-12-12): a crouched player's command is scaled by kCrouchFactor (the HL PLAYER_DUCKING_MULTIPLIER, PM_Duck), so a heavy weapon crouched crawled
// (the ballistic shield, 117.5 u/s, gave 39 u/s). The crouched top speed has a floor, the empty-handed crouch run: kBaseMaxSpeed x kCrouchFactor = 49.1 u/s (1.25 m/s).
constexpr float kCrouchFactor = 0.333f;
constexpr float kMinCrouchSpeed = kBaseMaxSpeed * kCrouchFactor;
constexpr float kGhostCrouchSpeed = kMinCrouchSpeed * kGhostCrouchFactor;	// P15cf.11: 54.03 u/s under every load
// The factor PM_Duck applies to the (already maxspeed-clipped) command of a crouched player: max( kCrouchFactor, kMinCrouchSpeed / maxspeed ), never above 1 (never faster than maxspeed).
// The walk key scales by the same factor, so it stays proportional. A frozen speed (the plant / defuse freeze), a maxspeed of 0 (no limit), a negative or NaN one keep the plain kCrouchFactor.
// P15cf.11: the crouched top speed is the crouched top speed of the same load without the run factor, times the crouch factor:
// max( kCrouchFactor x crouch / run, kMinCrouchSpeed x crouch / maxspeed ), never above 1 (a ghost crouches at 54.03 u/s under every load, below the run threshold). A NaN, zero, negative or +inf factor counts as 1.
float CrouchMoveScale( float maxspeed, SpeedFactors f = kPlainFactors );

// P15az.12 (human, 2026-12-13: "Crouch-walking: Fix it, player cannot walk while crouching"): the walk key has no effect while crouched. The walk key shrinks the command to a
// wish speed of 23 to 29 u/s, below what friction allows (sv_stopspeed 100 x sv_friction 4, sv_accelerate 10: anything under about 40 u/s stalls at 2 to 3 u/s), so a crouched player
// that held walk could not move. A crouched player now always moves at the crouch top speed (maxspeed x CrouchMoveScale, 49.1 u/s), walk key or not.
// The pmove command is already shrunk by the client's walk key (cl_forwardspeed 400 x cl_movespeedkey 0.171875 = 68.75, kMinMaxSpeed), so PM_Duck rescales the horizontal
// (forward / side) input by magnitude: an input of at least kCrouchFullInput x the walk (the walk key, a run, a bot's full command) gives the crouch top speed; a smaller
// (partial) input gives the same share of it (proportional), keeping the direction. A frozen speed, a maxspeed of 0 (no limit), a negative, NaN or infinite one, and a zero
// or NaN input keep the plain CrouchMoveScale (nothing to normalise). Returns the factor for forwardmove and sidemove.
constexpr float kCrouchFullInput = 0.95f;
float CrouchCommandScale( float maxspeed, float inputMagnitude, SpeedFactors f = kPlainFactors );	// P15cf.11: the crouch top speed is maxspeed x CrouchMoveScale( maxspeed, f )

// P15ce.7 (human, 2026-12-22): a diagonal walk is as slow as a straight walk. The walk key scales each axis of the command separately (cl_movespeedkey), so forward + side gave
// sqrt( 2 ) x 68.75 = 97.2 u/s, above kRunThreshold: heard as a run and 41 % faster than the walk. The client input caps the horizontal command at the straight walk, keeping its direction:
// walkTop / inputMagnitude when the input is longer than walkTop, else 1 (no input, NaN, infinite or non-positive values: 1). Returns the factor for forwardmove and sidemove.
float WalkCommandScale( float inputMagnitude, float walkTop );

// P15ce.7 (human, Q7.1): a player's footstep is heard on a ladder or above the walk / run split, in single-player and multiplayer alike (walking is silent in both). NaN: false.
bool FootstepHeard( bool onLadder, float speed2d );

static_assert( kMinMaxSpeed > 0.0f && kMinMaxSpeed < kBaseMaxSpeed, "the floor is a real, slower speed" );
static_assert( kMinCrouchSpeed < kMinMaxSpeed, "the crouch floor is slower than the walking floor" );
static_assert( kGhostRunSpeed > kRunThreshold && kGhostCrouchSpeed < kRunThreshold && kMinMaxSpeed < kRunThreshold, "a ghost run is heard; his crouch and walk are not" );
static_assert( kZombieClassicRunSpeed > kRunThreshold && kZombieClassicSkillSpeed > kZombieClassicRunSpeed, "a Classic zombie run is heard; his skill is faster" );
static_assert( kGhostCrouchSpeed > kMinCrouchSpeed && kGhostRunSpeed > kBaseMaxSpeed, "a ghost is faster than the Special Force" );
static_assert( kRunThreshold > kMinMaxSpeed && kRunThreshold < ZoomedSpeed( kBaseMaxSpeed - kAwpCalibrationPenalty ), "walk < run threshold < slowest run (the zoomed AWP)" );
}
