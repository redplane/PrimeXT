/*
ballistic_shield.cpp - Tactical Force P15az.5: the ballistic shield weapon context (see ballistic_shield.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/ballistic_shield.h"
#include <utility>

CBallisticShieldWeaponContext::CBallisticShieldWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerShield( std::move( layer ), BALLISTICSHIELD_DAMAGE_REDUCTION, BALLISTICSHIELD_BASHABLE )
{
	m_iId = WEAPON_BALLISTICSHIELD;
}

int CBallisticShieldWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	return FillShieldItemInfo( p, CLASSNAME_STR( BALLISTICSHIELD_CLASSNAME ), BALLISTICSHIELD_POSITION, BALLISTICSHIELD_WEIGHT );
}

bool CBallisticShieldWeaponContext::Deploy()
{
	return ShieldDeploy();
}

float CBallisticShieldWeaponContext::FallbackShieldAnimLength( tf_weapon_anim::ShieldRole r ) const
{
	switch( r )
	{
	case tf_weapon_anim::ShieldRole::Idle: return BALLISTICSHIELD_IDLE_ANIM_TIME;
	case tf_weapon_anim::ShieldRole::Draw: return BALLISTICSHIELD_DRAW_ANIM_TIME;
	case tf_weapon_anim::ShieldRole::Holster: return BALLISTICSHIELD_HOLSTER_ANIM_TIME;
	case tf_weapon_anim::ShieldRole::Bash: return BALLISTICSHIELD_BASH_ANIM_TIME;
	default: return 0.0f;
	}
}
