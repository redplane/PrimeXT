/*
tf_damage_bits.h - Tactical Force P15cd.2 / P15cd.3: the engine DMG_ bits for tf_damage_kind (server only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_damage_kind.h"

inline tf_damage_kind::Masks TF_DamageMasks( void )
{
	return tf_damage_kind::Masks{ DMG_BULLET, DMG_SLASH, DMG_CLUB, DMG_BLAST, DMG_CONCUSSION };
}

inline int TF_DamageBitsFor( tf_damage_kind::Kind k )
{
	switch( k )
	{
	case tf_damage_kind::Kind::Explosion: return DMG_BLAST;
	case tf_damage_kind::Kind::Concussion: return DMG_CONCUSSION;
	case tf_damage_kind::Kind::Bullet: return DMG_BULLET;
	case tf_damage_kind::Kind::Melee: return DMG_SLASH;
	default: return DMG_GENERIC;
	}
}
