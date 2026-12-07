/*
flashbang.cpp - Tactical Force P15ag: the flashbang grenade weapon context (see flashbang.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/flashbang.h"
#include <utility>

CFlashbangWeaponContext::CFlashbangWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CGrenadeWeaponContext( std::move( layer ), WEAPON_FLASHBANG, FLASHBANG_DEFAULT_CARRY )
{
}

int CFlashbangWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	return FillGrenadeItemInfo( p, CLASSNAME_STR( FLASHBANG_CLASSNAME ), FLASHBANG_WEIGHT );
}

float CFlashbangWeaponContext::FallbackGrenadeAnimLength( tf_weapon_anim::GrenadeRole r ) const
{
	switch( r )
	{
	case tf_weapon_anim::GrenadeRole::PullPin: return FLASHBANG_PULLPIN_TIME;
	case tf_weapon_anim::GrenadeRole::Throw: return FLASHBANG_THROW_TIME;
	case tf_weapon_anim::GrenadeRole::Draw: return FLASHBANG_DRAW_TIME;
	case tf_weapon_anim::GrenadeRole::Holster: return FLASHBANG_HOLSTER_TIME;
	case tf_weapon_anim::GrenadeRole::HolsterPulledPin: return FLASHBANG_HOLSTER_PULLEDPIN_TIME;
	default: return 0.0f;
	}
}
