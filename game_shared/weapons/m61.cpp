/*
m61.cpp - Tactical Force P15ac: the M61 grenade weapon context (see m61.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/m61.h"
#include <utility>

CM61WeaponContext::CM61WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CGrenadeWeaponContext( std::move( layer ), WEAPON_M61, M61_DEFAULT_CARRY )
{
}

int CM61WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	return FillGrenadeItemInfo( p, CLASSNAME_STR( M61_CLASSNAME ), M61_WEIGHT );
}

float CM61WeaponContext::FallbackGrenadeAnimLength( tf_weapon_anim::GrenadeRole r ) const
{
	switch( r )
	{
	case tf_weapon_anim::GrenadeRole::PullPin: return M61_PULLPIN_TIME;
	case tf_weapon_anim::GrenadeRole::Throw: return M61_THROW_TIME;
	case tf_weapon_anim::GrenadeRole::Draw: return M61_DRAW_TIME;
	case tf_weapon_anim::GrenadeRole::Holster: return M61_HOLSTER_TIME;
	case tf_weapon_anim::GrenadeRole::HolsterPulledPin: return M61_HOLSTER_PULLEDPIN_TIME;
	default: return 0.0f;
	}
}
