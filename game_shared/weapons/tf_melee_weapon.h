/*
tf_melee_weapon.h - Tactical Force P15as: CPlayerBaseMelee, the base of every melee weapon (shared by the server weapon and the predicting client weapon)
Almost every melee weapon behaves the same way and inherits from this class (the human's constraint); the knife is CPlayerMeleeKnife (knife.h). It is a weapon CONTEXT, like
CGrenadeWeaponContext: the behaviour and the prediction live here, the server entity (CKnife) only spawns and precaches.
It carries the droppable property (a constructor argument, read-only): the knife is not droppable. The slash (primary attack) is here; the stab (secondary attack) is P15as.2.
A switch asked during a slash is queued until the slash animation ends (BusyAnimLeft, the grenade's D16 deferred switch; tf_melee::kSlashSwitchLock, human to confirm).
A melee weapon never runs out, never reloads and never dry-fires; it is exempt from the sustained-accuracy, rate-of-fire and chamber rules.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapon_layer.h"
#include "weapons/tf_melee.h"
#include <memory>

class CPlayerBaseMelee : public CBaseWeaponContext
{
public:
	CPlayerBaseMelee() = delete;
	CPlayerBaseMelee( std::unique_ptr<IWeaponLayer> &&layer, int weaponId, bool droppable );
	~CPlayerBaseMelee() = default;

	// the droppable property (fixed by the human): set once by the constructor, read-only
	bool IsDroppable() const { return m_fDroppable; }
	tf_loadout::DropOverride DropOverride() const override { return m_fDroppable ? tf_loadout::DropOverride::Droppable : tf_loadout::DropOverride::NotDroppable; }

	const tf_melee::Def *Def() const { return tf_melee::DefFor( m_iId ); }
	tf_melee::State MeleeState() const { return m_state; }
	float PhaseLeft() const { return m_flPhaseLeft; }
	float SlashAnimLeft() const { return m_flSlashAnimLeft; }

	int iItemSlot() override { return 3; }				// server item-list index; the HUD slot is ItemInfo::iSlot = 2 (key 3)
	void ItemPostFrameBegin() override;				// runs tf_melee::Step every command (reads IN_ATTACK / IN_ATTACK2 itself)
	void PrimaryAttack() override {}				// the Step does the attacks
	void SecondaryAttack() override {}
	void Reload() override {}
	bool PlaysEmptySound() const override { return false; }	// a melee weapon never dry-fires
	bool IsUseable() override { return true; }			// no ammo, never empty
	bool CanHolster() override { return true; }			// never refuses: a busy weapon defers the switch
	float BusyAnimLeft() override;					// tf_melee::BusyLeft( ... kSlashSwitchLock )
	void SetSwitchDeferred( bool deferred ) override { m_fSwitchDeferred = deferred; }
	bool SwitchDeferred() const override { return m_fSwitchDeferred; }
	void AdvanceTimers( float dt ) override;			// m_flPhaseLeft, m_flSlashAnimLeft count down (floor -0.001)
	void WriteNetExtra( WeaponNetExtra &out ) const override;	// iuser3 PackNet, fuser2 phase left, fuser3 slash animation left
	void ReadNetExtra( const WeaponNetExtra &in ) override;
	bool Deploy() override;						// DefaultDeploy( kFromMeleeSet ), state Idle, deploy sound (server)
	void Holster() override;					// state Idle, timers 0, deferred off (P15as.2: a stab in progress is cancelled, no damage)
	void WeaponIdle() override;					// Idle and due: plays idle, next due at its end

	// the model, hold extension: set by the type
	virtual const char *ViewModel() const = 0;
	virtual const char *WorldModel() const = 0;			// the p_ model (also the world model)
	virtual const char *HoldExtension() const = 0;			// third-person extension ("knife")

protected:
	int FillMeleeItemInfo( ItemInfo *p, const char *classname ) const;	// pszAmmo1 NULL, iMaxAmmo1 -1, NOCLIP, iSlot 2, iPosition 0,
								// iFlags SELECTONEMPTY | NOAUTORELOAD | NOAUTOSWITCHEMPTY, iWeight tf_melee::kAutoSelectWeight

private:
	void DoSlash();							// slash animation, timers, the server swing
	void Log( const char *what, const char *extra = "" );		// a TFMELEE line through NamedLog (side= and p=)
	const bool m_fDroppable;
	tf_melee::State m_state = tf_melee::State::Idle;
	float m_flPhaseLeft = 0.0f;					// P15as.2: the running stab stage
	float m_flSlashAnimLeft = 0.0f;					// the slash animation still playing (the O1 lock)
	bool m_fSwitchDeferred = false;
	bool m_fAttack2Latched = false;					// P15as.2
};
