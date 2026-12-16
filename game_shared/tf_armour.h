/*
tf_armour.h - Tactical Force P15bv.3: the Counter-Strike armour model (pure, no engine calls)
Compiled into both DLLs. CS 1.6 / CS:S CBasePlayer::TakeDamage: ARMOR_RATIO 0.5 (health takes half of the damage), ARMOR_BONUS 0.5 (each armour point is worth
two health points), no armour for fall and drowning, no armour for the legs, the head only with a helmet. The Half-Life numbers (ratio 0.2, the multiplayer blast x2) are gone.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_choice.h"

namespace tf_armour
{
constexpr float kRatio = 0.5f;	// CS ARMOR_RATIO
constexpr float kBonus = 0.5f;	// CS ARMOR_BONUS

// hit groups as in the engine / CS: 0 generic, 1 head, 2 chest, 3 stomach, 4 left arm, 5 right arm, 6 left leg, 7 right leg, 8 shield (tf_ballistics::kHitShield).
// Generic (no location: a blast, a trigger, a slash) is protected; an out-of-range group counts as generic.
bool Protects( int hitgroup, tf_loadout_choice::ArmorKind kind );

struct Result { float healthDamage; float armourLeft; tf_loadout_choice::ArmorKind kindLeft; };
// damage >= 0 after the hit-group multiplier; armour >= 0; noArmourDamage = fall or drowning; penetration > 0 (1.0 = the CS default share).
// Armour with kind None (the Half-Life battery) protects like Kevlar (body only): the caller passes None, Absorb treats it so. When the armour runs out the kind is None (the helmet is gone).
Result Absorb( float damage, float armour, int hitgroup, tf_loadout_choice::ArmorKind kind, bool noArmourDamage, float penetration );
float PenetrationFor( int weaponId );	// Q-PEN (human 2026-12-16): 1.0 for every weapon; the hook stays
}
