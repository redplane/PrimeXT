/*
tf_armour.cpp - Tactical Force P15bv.3: see tf_armour.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_armour.h"
#include "weapons/tf_armour_penetration.h"

namespace tf_armour
{
using tf_loadout_choice::ArmorKind;

bool Protects( int hitgroup, ArmorKind kind )
{
	switch( hitgroup )
	{
	case 1: return kind == ArmorKind::KevlarHelmet;	// head
	case 6: case 7: return false;			// legs
	case 8: return false;				// shield: it already stopped the bullet
	default: return true;				// generic, chest, stomach, arms (and an out-of-range group)
	}
}

float HealthShare( tf_damage_kind::Kind k, float penetration )
{
	if( k == tf_damage_kind::Kind::Explosion )
		return kExplosionHealthShare;
	if( k == tf_damage_kind::Kind::Concussion )
		return 1.0f;
	if( k == tf_damage_kind::Kind::Melee )
		return kMeleeHealthShare;	// P15ce.6
	if( !( penetration > 0.0f ))
		penetration = 1.0f;
	const float ratio = kRatio * penetration;
	return ratio > 1.0f ? 1.0f : ratio;		// health never takes more than the whole damage
}

bool Wears( tf_damage_kind::Kind k )
{
	return k != tf_damage_kind::Kind::Concussion;
}

Result Absorb( float damage, float armour, int hitgroup, ArmorKind kind, bool noArmourDamage, float penetration, tf_damage_kind::Kind damageKind )
{
	if( !( damage > 0.0f ))
		damage = 0.0f;				// negative or NaN
	if( !( armour > 0.0f ))
		armour = 0.0f;
	Result r = { damage, armour, kind };
	if( armour <= 0.0f || damage <= 0.0f || noArmourDamage || !Wears( damageKind ) || !Protects( hitgroup, kind ))
		return r;
	float health = damage * HealthShare( damageKind, penetration );
	float soaked = ( damage - health ) * kBonus;
	if( soaked > armour )				// the armour runs out
	{
		health = damage - armour / kBonus;
		r.armourLeft = 0.0f;
		r.kindLeft = ArmorKind::None;		// the helmet is gone too
	}
	else
		r.armourLeft = armour - soaked;
	r.healthDamage = health;
	return r;
}

float PenetrationFor( int weaponId )
{
	return tf_armour_penetration::RatioFor( weaponId );	// P15ct.2 (H92)
}

int HitsToKill( float damagePerHit, float health, float armour, ArmorKind kind, int hitgroup, float penetration, tf_damage_kind::Kind damageKind, int cap )
{
	if( !( damagePerHit > 0.0f ))
		return cap;
	for( int hits = 1; hits <= cap; hits++ )
	{
		const Result r = Absorb( damagePerHit, armour, hitgroup, kind, false, penetration, damageKind );
		health -= (float)(int)r.healthDamage;	// the game takes whole health points (TakeDamage truncates, as CS does)
		armour = r.armourLeft;
		kind = r.kindLeft;
		if( health <= 0.0f )
			return hits;
	}
	return cap;
}
}
