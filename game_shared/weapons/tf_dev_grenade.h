/*
tf_dev_grenade.h - Tactical Force P15ac: DEV-ONLY dummy grenades (TF_DEV_TESTS builds only, never in the real game)
Three grenade types on the M61 models, one per grenade slot (1, 2, 3), so the 3-slot carry, the key-4 cycle and the one-type-per-slot
rules are tested now. Max carry 2, fuse 4 s, blast 5 m, damage 50. Ammo ids 31 / 30 / 29 (tf_ammo test rows).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifdef TF_DEV_TESTS

#include "weapons/m61.h"

#define WEAPON_TF_DEVGRENADE1	61
#define WEAPON_TF_DEVGRENADE2	62
#define WEAPON_TF_DEVGRENADE3	63
#define TF_DEVGRENADE1_CODE	"dev-grenade-1"
#define TF_DEVGRENADE2_CODE	"dev-grenade-2"
#define TF_DEVGRENADE3_CODE	"dev-grenade-3"
#define TF_DEVGRENADE1_AMMO	"devgren1"
#define TF_DEVGRENADE2_AMMO	"devgren2"
#define TF_DEVGRENADE3_AMMO	"devgren3"

// the dev grenades use the M61 models, sounds and animation lengths; the weapon id picks the Def row
template<int ID>
class CDevGrenadeWeaponContext : public CM61WeaponContext
{
public:
	CDevGrenadeWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) : CM61WeaponContext( std::move( layer )) { m_iId = ID; }
	int GetItemInfo( ItemInfo *p ) const override
	{
		const int r = FillGrenadeItemInfo( p, ClassnameFor(), M61_WEIGHT );
		p->iId = ID;
		return r;
	}
	static const char *ClassnameFor() { return ID == WEAPON_TF_DEVGRENADE1 ? "weapon_devgrenade1" : ID == WEAPON_TF_DEVGRENADE2 ? "weapon_devgrenade2" : "weapon_devgrenade3"; }
};
using CDevGrenade1WeaponContext = CDevGrenadeWeaponContext<WEAPON_TF_DEVGRENADE1>;
using CDevGrenade2WeaponContext = CDevGrenadeWeaponContext<WEAPON_TF_DEVGRENADE2>;
using CDevGrenade3WeaponContext = CDevGrenadeWeaponContext<WEAPON_TF_DEVGRENADE3>;

template<> struct CBaseWeaponContext::AssignedWeaponID<CDevGrenade1WeaponContext> { static constexpr int32_t value = WEAPON_TF_DEVGRENADE1; };
template<> struct CBaseWeaponContext::AssignedWeaponID<CDevGrenade2WeaponContext> { static constexpr int32_t value = WEAPON_TF_DEVGRENADE2; };
template<> struct CBaseWeaponContext::AssignedWeaponID<CDevGrenade3WeaponContext> { static constexpr int32_t value = WEAPON_TF_DEVGRENADE3; };

#endif // TF_DEV_TESTS
