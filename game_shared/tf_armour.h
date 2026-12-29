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
#include "tf_damage_kind.h"

namespace tf_armour
{
constexpr float kRatio = 0.5f;	// CS ARMOR_RATIO
constexpr float kBonus = 0.5f;	// CS ARMOR_BONUS
constexpr float kMeleeHealthShare = 0.90f;	// [human] 2026-12-22 (P15ce.6): armour absorbs 10 % of melee damage (the knife slash and stab, the zombie's knife)
constexpr float kExplosionHealthShare = 0.98f;	// [human] 2026-12-22 (P15cd.2): armour absorbs about 2 % of explosion damage; concussion (the flashbang) is not absorbed at all

// hit groups as in the engine / CS: 0 generic, 1 head, 2 chest, 3 stomach, 4 left arm, 5 right arm, 6 left leg, 7 right leg, 8 shield (tf_ballistics::kHitShield).
// Generic (no location: a blast, a trigger, a slash) is protected; an out-of-range group counts as generic.
bool Protects( int hitgroup, tf_loadout_choice::ArmorKind kind );

struct Result { float healthDamage; float armourLeft; tf_loadout_choice::ArmorKind kindLeft; };
// damage >= 0 after the hit-group multiplier; armour >= 0; noArmourDamage = fall or drowning; penetration > 0 (1.0 = the CS default share).
// Armour with kind None (the Half-Life battery) protects like Kevlar (body only): the caller passes None, Absorb treats it so. When the armour runs out the kind is None (the helmet is gone).
// damageKind (P15cd.2): Explosion -> health takes kExplosionHealthShare; Concussion -> nothing absorbed and no wear; Melee (P15ce.6) -> health takes kMeleeHealthShare; Bullet, Other -> the CS ratio (the default keeps every existing call as it was).
Result Absorb( float damage, float armour, int hitgroup, tf_loadout_choice::ArmorKind kind, bool noArmourDamage, float penetration,
	tf_damage_kind::Kind damageKind = tf_damage_kind::Kind::Other );
// the share of the damage health takes: Explosion 0.98, Concussion 1.0, Melee 0.90 (whatever the penetration), else min( kRatio * penetration, 1 ) (penetration <= 0 counts as 1.0)
float HealthShare( tf_damage_kind::Kind k, float penetration );
// false for Concussion: the armour is not touched (like fall and drowning)
bool Wears( tf_damage_kind::Kind k );
float PenetrationFor( int weaponId );	// P15ct.2 (H92): the CS armour ratio of the weapon (its nearest CS twin for a TF-only gun), 1.0 without a row (tf_armour_penetration)
// P15ct.2: the number of identical hits that bring `health` to 0 or less (the armour wear and its running out included); `cap` when never (no damage)
int HitsToKill( float damagePerHit, float health, float armour, tf_loadout_choice::ArmorKind kind, int hitgroup, float penetration,
	tf_damage_kind::Kind damageKind = tf_damage_kind::Kind::Bullet, int cap = 100 );
}
