/*
tf_knockback.h - Tactical Force P15cd.3: how hard a hit pushes a player (pure, no engine calls)
Compiled into both DLLs. In real life a bullet passes through the body, so the push is small: at most 0.25 m/s for bullets and melee, at most 1.5 m/s for an
explosion, none for concussion; everything else keeps the Half-Life force. Real units: 1 u = 1 inch (39.37 u/m). Decided by the human 2026-12-22.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_damage_kind.h"

namespace tf_knockback
{
constexpr float kInchesPerMeter = 39.37f;
constexpr float kHitMaxMps = 0.25f;		// bullets and melee: at most 0.25 m/s (9.84 u/s)
constexpr float kBlastMaxMps = 1.5f;		// explosions: at most 1.5 m/s (59.06 u/s)
constexpr float kFullPushDamage = 100.0f;	// the damage that reaches the cap; linear below
constexpr bool kDeathToss = false;		// Q3.2: the stock Half-Life 0..300 u/s upward toss of a killed player's body (removed)
float MaxPush( tf_damage_kind::Kind k );	// u/s: Bullet / Melee 9.84, Explosion 59.06, Concussion 0, Other -1 (= the legacy force)
float PushSpeed( tf_damage_kind::Kind k, float damage, float legacyForce );	// u/s >= 0; Other -> max( legacyForce, 0 )

// ---- P15ci.8: a human's hit shoves a zombie back (human 2026-12-25; stronger by P15cp.4, 2026-12-28, option A) ----
constexpr float kZombieHitMaxMps = 4.5f, kZombieHitFullDamage = 30.0f;		// bullets and melee: 4.5 m/s (177.2 u/s) at 30 damage, linear below
constexpr float kZombieBlastMaxMps = 6.0f, kZombieBlastFullDamage = 100.0f;	// explosion: 6.0 m/s (236.2 u/s) at 100 damage, linear below
constexpr float kZombieMinShare = 0.25f;					// the linear share never goes below a quarter
constexpr float kZombieShoveInterval = 0.75f;					// at most one shove per zombie per 0.75 s, whoever shoots
constexpr float kZombieStaggerSeconds = 0.25f, kZombieStaggerFactor = 0.2f;	// after a shove his run is a fifth of his speed for 0.25 s
float ZombieShoveSpeed( tf_damage_kind::Kind k, float damage );	// u/s; 0 for concussion, other, damage <= 0 and NaN
float ZombieShoveMax( tf_damage_kind::Kind k );			// u/s cap along the push direction; 0 for kinds that never shove
// away need not be unit; lastShoveAt < 0 = never. P15cs.1: strength scales the push and its cap after the linear share and the quarter floor (a nemesis 0.5; a NaN or non-positive strength shoves nothing);
// stagger false leaves staggerUntil 0 (a nemesis is never staggered). The defaults keep every older aggregate as it was.
struct ShoveIn { tf_damage_kind::Kind kind; float damage; float vx, vy; float awayX, awayY; float now; float lastShoveAt; float strength = 1.0f; bool stagger = true; };
struct ShoveOut { bool shoved; float vx, vy; float push; float staggerUntil; };	// vz is never part of it: the caller keeps it
ShoveOut ZombieShove( const ShoveIn &in );	// shoved false (velocity unchanged) inside the interval, for a zero direction or a 0 push

// ---- P15cp.3: no shove while a zombie climbs (human 2026-12-28, Q3.1 = b) ----
constexpr float kClimbAirRiseU = 16.0f, kClimbAirWindowS = 1.0f;	// in the air with his feet risen this far above the take-off within this long: a jump up, not a fall
constexpr float kNarrowLedgeU = 16.0f, kLedgeDropU = 32.0f;		// on the ground with less floor than this beside him on one side and a drop of at least this there
bool InAirOnClimb( bool onGround, float riseSinceTakeoffU, float sinceTakeoffS );	// !onGround && rise >= kClimbAirRiseU && since <= kClimbAirWindowS; NaN false
bool OnNarrowLedge( bool onGround, float floorBesideU, float dropBesideU );		// onGround && floorBeside < kNarrowLedgeU && drop >= kLedgeDropU; NaN false
bool ShoveAllowedClimbing( bool inAirOnClimb, bool onClimbLedge );			// false when either is true
}
