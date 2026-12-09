/*
tf_dev_melee.h - Tactical Force P15as: DEV-ONLY droppable melee weapon (TF_DEV_TESTS builds only, never in the real game)
The knife's models, sounds, numbers and animations with the droppable property SET: it shows G and the death drop of a droppable melee weapon
(the knife itself is never droppable). weapon_devmelee, id 59 (the dev ids are 59-63).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifdef TF_DEV_TESTS

#include "weapons/knife.h"

#define WEAPON_TF_DEVMELEE	59
#define TF_DEVMELEE_CODE	"dev-melee"
#define TF_DEVMELEE_CLASSNAME	weapon_devmelee
#define TF_DEVMELEE_DROPPABLE	true

class CDevMeleeWeaponContext : public CPlayerBaseMelee
{
public:
	CDevMeleeWeaponContext() = delete;
	CDevMeleeWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) : CPlayerBaseMelee( std::move( layer ), WEAPON_TF_DEVMELEE, TF_DEVMELEE_DROPPABLE ) {}
	~CDevMeleeWeaponContext() = default;

	int GetItemInfo( ItemInfo *p ) const override { return FillMeleeItemInfo( p, CLASSNAME_STR( TF_DEVMELEE_CLASSNAME )); }
	const char *PlayerWeaponModel() const override { return KNIFE_P_MODEL; }
	float WeightKg() const override { return KNIFE_WEIGHT_KG; }
	float FallbackMeleeAnimLength( tf_weapon_anim::MeleeRole r ) const override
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
	const char *ViewModel() const override { return KNIFE_V_MODEL; }
	const char *WorldModel() const override { return KNIFE_P_MODEL; }
	const char *HoldExtension() const override { return KNIFE_HOLD_EXT; }
};

template<> struct CBaseWeaponContext::AssignedWeaponID<CDevMeleeWeaponContext> { static constexpr int32_t value = WEAPON_TF_DEVMELEE; };

#endif // TF_DEV_TESTS
