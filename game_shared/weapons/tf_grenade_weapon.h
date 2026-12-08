/*
tf_grenade_weapon.h - Tactical Force P15ac: the held grenade (shared by the server weapon and the predicting client weapon)
A grenade type is a thin subclass (m61.h): its Def row (tf_grenade.h), models and fallback animation lengths. The throw logic is here: Fire pulls the pin
(pullpin), releasing Fire throws (throw), the next grenade is drawn (draw); a switch asked while the grenade is busy (pullpin, throw, draw) waits (BusyAnimLeft, D16).
P15af: a switch with the pin out plays holster_pulledpin at once (state PinReturning: the pin seats at <W>_PIN_SEAT_FRAME, the grenade is kept, count unchanged).
The count carried is player ammo of the type's ammo name; the last throw retires the weapon.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapon_layer.h"
#include "weapons/tf_grenade.h"
#include <memory>

class CGrenadeWeaponContext : public CBaseWeaponContext
{
public:
	CGrenadeWeaponContext() = delete;
	CGrenadeWeaponContext( std::unique_ptr<IWeaponLayer> &&layer, int weaponId, int defaultAmmo );
	~CGrenadeWeaponContext() = default;

	const tf_grenade::Def *Def() const { return tf_grenade::DefFor( m_iId ); }
	tf_grenade::State GrenadeState() const { return m_state; }
	float PhaseLeft() const { return m_flPhaseLeft; }
	int Count();						// player ammo of the type

	int iItemSlot() override { return 4; }			// server item-list index; the HUD slot is ItemInfo::iSlot = 3 (key 4)
	void ItemPostFrameBegin() override;			// runs tf_grenade::Step every frame
	void PrimaryAttack() override {}			// the throw state machine reads IN_ATTACK itself (a held key keeps the pin out)
	void SecondaryAttack() override {}			// unused now; reserved for the future Fire2 cooking (design section 0)
	void Reload() override {}
	bool PlaysEmptySound() const override { return false; }	// a grenade never plays a dry-fire sound, in any state
	void WeaponIdle() override;
	bool Deploy() override;
	bool CanHolster() override { return true; }		// never refuses: a busy grenade defers the switch instead (D16)
	void Holster() override;				// an instant switch with the pin out makes the grenade safe
	bool IsUseable() override { return Count() > 0; }
	float BusyAnimLeft() override { return tf_grenade::BusyLeft( m_state, m_flPhaseLeft ); }
	void SetSwitchDeferred( bool deferred ) override { m_fSwitchDeferred = deferred; }
	bool SwitchDeferred() const override { return m_fSwitchDeferred; }
	void AdvanceTimers( float dt ) override;
	void WriteNetExtra( WeaponNetExtra &out ) const override;	// iuser3: state | deferred bit, fuser2: phase left
	void ReadNetExtra( const WeaponNetExtra &in ) override;
	bool IsPinOut() const { return tf_grenade::PinOut( m_state, m_flPhaseLeft ); }
	bool IsPinOutPose() const override { return IsPinOut(); }
	bool ThrowInProgress() const { return m_state == tf_grenade::State::PinPulling || m_state == tf_grenade::State::Throwing || IsPinOut(); }	// G (drop) is refused while true
	bool ReleaseForDeath();					// server: the pin is out -> the grenade leaves the hand live (TFGREN deathdrop), count - 1; else false

	// the model, hold extension: set by the type
	virtual const char *ViewModel() const = 0;
	virtual const char *WorldModel() const = 0;
	virtual const char *HoldExtension() const = 0;
	virtual int PinSeatFrame() const = 0;			// P15af: the frame of holster_pulledpin where the pin seats (the model plays pinpull.wav there)
	virtual float FallbackPinSeatTime() const = 0;		// s, used when the model cannot be read

	// P15af: holster_pulledpin when the pin is out (Armed) or still coming back (PinReturning), else the plain holster
	tf_weapon_anim::GrenadeRole GrenadeHolsterRole() const override;
	void OnGrenadeHolsterStart() override;			// Armed -> PinReturning, the phase is the time until the pin seats
	float PinSeatTime();					// PinSeatFrame() / the sequence fps of the model (clamped to its length), else FallbackPinSeatTime()

protected:
	int FillGrenadeItemInfo( ItemInfo *p, const char *classname, int weight ) const;

private:
	void Log( const char *what, const char *extra = "" );
	void PlayPhase( tf_weapon_anim::GrenadeRole role, tf_grenade::State next, const char *what );
	void DoRelease();					// throw animation, count - 1; the server spawns the projectile
	void ServerRetire( bool selectPending );		// server: the last grenade is gone: the weapon leaves the player
	tf_grenade::State m_state = tf_grenade::State::Idle;
	float m_flPhaseLeft = 0.0f;				// countdown of the running phase (pullpin / throw / draw), advanced by AdvanceTimers
	bool m_fSwitchDeferred = false;
};
