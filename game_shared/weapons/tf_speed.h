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
// the base speed (human, 2026-11-29); [RGD] weapons.h KNIFE/USP/DEAGLE_MAX_SPEED = 250
constexpr float kBaseMaxSpeed = 250.0f;
// the walking floor (human, 2026-11-29): cl_forwardspeed 400 x cl_movespeedkey 0.3
constexpr float kMinMaxSpeed = 120.0f;

// clamp( kBaseMaxSpeed - penalty, kMinMaxSpeed, kBaseMaxSpeed ). A NaN or negative penalty counts as 0
// (never faster than the base); +inf or a huge penalty gives the floor.
float SpeedFromPenalty( float penalty );

// dead or observing -> 0 (no clamp: pev->maxspeed 0 means "no limit");
// no active weapon -> SpeedFromPenalty( 0 ); otherwise SpeedFromPenalty( weaponPenalty )
float EffectiveMaxSpeed( bool alive, bool observing, bool hasActiveWeapon, float weaponPenalty );

static_assert( kMinMaxSpeed > 0.0f && kMinMaxSpeed < kBaseMaxSpeed, "the floor is a real, slower speed" );
}
