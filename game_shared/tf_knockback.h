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
}
