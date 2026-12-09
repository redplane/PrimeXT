/*
tf_gun_weapon.h - Tactical Force P15au.1: CBasePlayerGun, the base of every gun (shared by the server weapon and the predicting client weapon)
A gun is a weapon that fires rounds from a magazine, cylinder or tube. A knife, a grenade, the C4 or a shield is not a gun. Like CPlayerBaseMelee and
CGrenadeWeaponContext it is a weapon CONTEXT deriving from CBaseWeaponContext (the weapon-behaviour base), not from the server entity CBasePlayerWeapon:
the entity holds a context, and every weapon's behaviour lives in the context layer.
Gun-only properties are read here. Step 1 (P15au.1): the properties are read-only views and the data still lives in CBaseWeaponContext.
Step 2 (P15au.3): the gun data moves here.
A gun states its chamber flag, its shell flag and its fire-mode table explicitly (no defaults).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapon_layer.h"
#include "weapons/tf_trigger_mode.h"
#include <memory>

class CBasePlayerGun : public CBaseWeaponContext
{
public:
	CBasePlayerGun() = delete;
	CBasePlayerGun( std::unique_ptr<IWeaponLayer> &&layer, bool canChamberRound, bool ejectsShells, tf_trigger::ModeDef triggerModes );
	~CBasePlayerGun() override = default;

	CBasePlayerGun *AsGun() override { return this; }
	const CBasePlayerGun *AsGun() const override { return this; }

	// The rounds one pull fires in Burst mode, fixed per weapon type (its mode table; tf_trigger::MakeBurst defaults to 3); 0 = the gun has no Burst mode.
	int BurstRounds() const { return tf_trigger::BurstRoundsOf( TriggerModeDef()); }
	bool SupportsBurst() const { return BurstRounds() > 0; }
};
