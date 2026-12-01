/*
tf_npc_melee.h - Tactical Force P14r: the zombie's bare-hand attacks (pure, no engine calls)
Primary 15 HP, reach 48 u, at most every 0.4 s. Secondary 65 HP, reach 32 u, at most every 1.1 s. Flat damage wherever it lands.
The secondary is chosen with a 1-in-3 chance per attack decision when the target is within its reach and it is ready, else the primary.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "nav/tf_nav_types.h"

namespace tf_npc_melee
{
enum class Attack : unsigned char { None, Primary, Secondary };
struct Spec { float damage, reach, interval; };
constexpr Spec kPrimary = { 15.0f, 48.0f, 0.4f }, kSecondary = { 65.0f, 32.0f, 1.1f };
constexpr float kSecondaryChance = 1.0f / 3.0f, kStandDist = 28.0f;

const Spec &SpecOf( Attack a );					// None -> a zero spec
// secondary when d <= 32 && secondaryReady && roll < 1/3; else primary when d <= 48 && primaryReady; else None. NaN d -> None; NaN roll -> no secondary
Attack Choose( float reachDist, bool primaryReady, bool secondaryReady, float roll );
bool Ready( float now, float nextAt );				// now >= nextAt (NaN -> false)
// the distance from the eye to the closest point of the box; 0 inside it
float ReachDistance( const tf_nav::Vec3 &eye, const tf_nav::Vec3 &boxMin, const tf_nav::Vec3 &boxMax );
const char *AttackName( Attack a );				// "none", "primary", "secondary"
}
