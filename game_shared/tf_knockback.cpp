/*
tf_knockback.cpp - Tactical Force P15cd.3 (see tf_knockback.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_knockback.h"

namespace tf_knockback
{
float MaxPush( tf_damage_kind::Kind k )
{
	switch( k )
	{
	case tf_damage_kind::Kind::Bullet:
	case tf_damage_kind::Kind::Melee: return kHitMaxMps * kInchesPerMeter;
	case tf_damage_kind::Kind::Explosion: return kBlastMaxMps * kInchesPerMeter;
	case tf_damage_kind::Kind::Concussion: return 0.0f;
	default: return -1.0f;
	}
}

float PushSpeed( tf_damage_kind::Kind k, float damage, float legacyForce )
{
	if( k == tf_damage_kind::Kind::Other )
		return legacyForce > 0.0f ? legacyForce : 0.0f;	// also false for NaN
	const float cap = MaxPush( k );
	if( !( damage > 0.0f ) || !( cap > 0.0f ))	// negative, zero and NaN damage, and concussion
		return 0.0f;
	const float share = damage >= kFullPushDamage ? 1.0f : damage / kFullPushDamage;
	return cap * share;
}
}
