/*
tf_armour.cpp - Tactical Force P15bv.3: see tf_armour.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_armour.h"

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

Result Absorb( float damage, float armour, int hitgroup, ArmorKind kind, bool noArmourDamage, float penetration )
{
	if( !( damage > 0.0f ))
		damage = 0.0f;				// negative or NaN
	if( !( armour > 0.0f ))
		armour = 0.0f;
	Result r = { damage, armour, kind };
	if( armour <= 0.0f || damage <= 0.0f || noArmourDamage || !Protects( hitgroup, kind ))
		return r;
	if( !( penetration > 0.0f ))
		penetration = 1.0f;
	float ratio = kRatio * penetration;
	if( ratio > 1.0f )
		ratio = 1.0f;				// health never takes more than the whole damage
	float health = damage * ratio;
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
	(void)weaponId;
	return 1.0f;
}
}
