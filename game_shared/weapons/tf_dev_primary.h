/*
tf_dev_primary.h - Tactical Force P11d: a DEV-ONLY dummy primary weapon (TF_DEV_TESTS builds only, never in a release build)
It behaves like the HK USP but sits in the Primary slot (iSlot 0, key 1) with id 30 and the same .45 ACP ammo. It exists
only so the slot rule and the two-weapon multiplayer death drop can be tested before a real primary weapon exists.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifdef TF_DEV_TESTS

#include "weapons/hk_usp.h"

#define WEAPON_TF_DEVPRIMARY	30

// P11p: inherits the USP penalty 0 (top speed 250)
class CTFDevPrimaryWeaponContext : public CHKUSPWeaponContext
{
public:
	CTFDevPrimaryWeaponContext() = delete;
	CTFDevPrimaryWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	int GetItemInfo( ItemInfo *p ) const override;
	int iItemSlot() override { return 0; }	// server item-list index; the HUD slot is ItemInfo::iSlot = 0
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CTFDevPrimaryWeaponContext> {
	static constexpr int32_t value = WEAPON_TF_DEVPRIMARY;
};

#endif // TF_DEV_TESTS
