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
// the base speed: 250 (human, 2026-11-29; [RGD] weapons.h KNIFE/USP/DEAGLE_MAX_SPEED), 225 since P14c (human, 2026-12-01: "the player moves a bit fast")
constexpr float kBaseMaxSpeed = 225.0f;
// the walking floor (human, 2026-11-29): cl_forwardspeed 400 x cl_movespeedkey 0.3
constexpr float kMinMaxSpeed = 120.0f;

// P14c (human, 2026-12-01): a weapon's speed penalty comes from its weight. Calibrated on the AWP: its unscoped penalty (40, as before)
// at its weight (7.0 kg) gives the penalty per kilogram; every other weapon's penalty is its weight times that.
constexpr float kAwpCalibrationPenalty = 40.0f;
constexpr float kAwpCalibrationWeightKg = 7.0f;
constexpr float kPenaltyPerKg = kAwpCalibrationPenalty / kAwpCalibrationWeightKg;	// 5.714 u/s per kg
// the extra penalty a scoped (zoomed) sniper rifle adds on top of its weight penalty (the old 100 minus the old 40)
constexpr float kScopeZoomExtraPenalty = 60.0f;
// weight (kg) -> penalty (u/s); a NaN, zero or negative weight gives 0
float PenaltyFromWeight( float kg );

// clamp( kBaseMaxSpeed - penalty, kMinMaxSpeed, kBaseMaxSpeed ). A NaN or negative penalty counts as 0
// (never faster than the base); +inf or a huge penalty gives the floor.
float SpeedFromPenalty( float penalty );

// dead or observing -> 0 (no clamp: pev->maxspeed 0 means "no limit");
// no active weapon -> SpeedFromPenalty( 0 ); otherwise SpeedFromPenalty( weaponPenalty )
float EffectiveMaxSpeed( bool alive, bool observing, bool hasActiveWeapon, float weaponPenalty, bool frozen = false );

// P15e (CS SET_CLIENT_MAXSPEED( 1 )): while a player plants or defuses the bomb the top speed is 1 u/s. The server sets it; the client prediction reads it back
// from the server's value (a maxspeed in (0, kFrozenReadLimit] is a freeze), so both agree one command later.
constexpr float kFrozenSpeed = 1.0f;
constexpr float kFrozenReadLimit = 1.5f;
bool IsFrozenSpeed( float serverMaxSpeed );	// 0 < v <= kFrozenReadLimit

static_assert( kMinMaxSpeed > 0.0f && kMinMaxSpeed < kBaseMaxSpeed, "the floor is a real, slower speed" );
}
