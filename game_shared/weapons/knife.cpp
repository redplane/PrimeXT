/*
knife.cpp - Tactical Force P15as: the knife weapon context (see knife.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/knife.h"
#include <utility>

CPlayerMeleeKnife::CPlayerMeleeKnife( std::unique_ptr<IWeaponLayer> &&layer ) :
	CPlayerBaseMelee( std::move( layer ), WEAPON_KNIFE, KNIFE_DROPPABLE )
{
}

int CPlayerMeleeKnife::GetItemInfo( ItemInfo *p ) const
{
	return FillMeleeItemInfo( p, CLASSNAME_STR( KNIFE_CLASSNAME ));
}

float CPlayerMeleeKnife::FallbackMeleeAnimLength( tf_weapon_anim::MeleeRole r ) const
{
	switch( r )
	{
	case tf_weapon_anim::MeleeRole::Slash: return KNIFE_SLASH_TIME;
	case tf_weapon_anim::MeleeRole::Draw: return KNIFE_DRAW_TIME;
	case tf_weapon_anim::MeleeRole::StabStart: return KNIFE_STAB_START_TIME;
	case tf_weapon_anim::MeleeRole::StabRelease: return KNIFE_STAB_RELEASE_TIME;
	case tf_weapon_anim::MeleeRole::Holster: return KNIFE_HOLSTER_TIME;
	default: return 0.0f;
	}
}
