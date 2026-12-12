/*
tf_shield_weapon.h - Tactical Force P15az.5: CBasePlayerShield, the base of every shield (shared by the server weapon and the predicting client weapon)
A shield is carried in the Primary slot, held in front of the player or carried on his back, and takes damage off the hits it stops (the protection itself is P15az.6).
It is not a gun: no magazine, no ammo, no chamber, no accuracy, no rate of fire, a single trigger mode (AsGun() is nullptr). Like CBasePlayerGun, CPlayerBaseMelee and
CGrenadeWeaponContext it is a weapon CONTEXT deriving from CBaseWeaponContext: the behaviour and the prediction live here, the server entity only spawns and precaches.
Two properties, set once by the constructor and read-only: the damage reduction (whole damage points) and "bashable". Attack, attack 2 and reload do nothing for a shield that
cannot bash (no animation, no sound, no dry-fire click); a bashable shield calls Bash() on attack (the bash itself is a later shield's task).
The shield animation set (tf_weapon_anim.h): idle, draw, holster and, for a bashable shield, bash, found by name.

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

class CBasePlayerShield : public CBaseWeaponContext
{
public:
	CBasePlayerShield() = delete;
	CBasePlayerShield( std::unique_ptr<IWeaponLayer> &&layer, int damageReduction, bool bashable );
	~CBasePlayerShield() override = default;

	CBasePlayerShield *AsShield() override { return this; }
	const CBasePlayerShield *AsShield() const override { return this; }

	static constexpr int kMaxDamageReduction = 1000;	// the clamp of the constructor argument

	int DamageReduction() const { return m_iDamageReduction; }	// whole damage points taken off a hit the shield stops (0 .. kMaxDamageReduction, clamped by the constructor)
	bool IsBashable() const { return m_fBashable; }

	int iItemSlot() override { return 1; }				// server item-list index = HUD slot + 1 (Primary); the HUD slot is ItemInfo::iSlot = 0 (key 1)
	void PrimaryAttack() override;					// bashable -> Bash(); otherwise nothing at all
	void SecondaryAttack() override {}
	void Reload() override {}
	virtual void Bash() {}						// a bashable shield plays `bash` and does its damage here (a later task)
	bool PlaysEmptySound() const override { return false; }	// a shield has no trigger: never a dry click
	bool IsUseable() override { return true; }			// no ammo, never empty
	bool CanHolster() override { return true; }
	void WeaponIdle() override;					// `idle` when the idle is due
	tf_loadout::DropOverride DropOverride() const override { return tf_loadout::DropOverride::SlotRule; }	// the Primary slot's rule: droppable

	// the model and hold extension: set by the type
	virtual const char *ViewModel() const = 0;
	virtual const char *WorldModel() const = 0;			// the p_ model (also the world model)
	virtual const char *HoldExtension() const = 0;			// third-person extension ("shielded")
	virtual const char *HitSound() const { return "weapons/ric1.wav"; }	// P15az.6: the metal ricochet of a hit the shield stops (a type overrides it with its own, precached by its entity)

protected:
	bool ShieldDeploy();						// DefaultDeploy( ..., kFromShieldSet, HoldExtension() ); no magazine
	int FillShieldItemInfo( ItemInfo *p, const char *classname, int position, int weight ) const;	// pszAmmo1 NULL, NOCLIP, iSlot 0 (Primary), SELECTONEMPTY | NOAUTORELOAD | NOAUTOSWITCHEMPTY

private:
	void SendIdle();
	const int m_iDamageReduction;
	const bool m_fBashable;
};
