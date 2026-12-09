/*
weapon_context.h - part of weapons implementation common for client & server
Copyright (C) 2024 SNMetamorph

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#pragma once
#include "weapons/tf_speed.h"
#include "vector.h"
#include "item_info.h"
#include "cdll_dll.h"
#include "weapon_layer.h"
#include "weapons/tf_accuracy.h"
#include "weapons/tf_reload.h"
#include "weapons/tf_rate_of_fire.h"
#include "weapons/tf_shells.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_reload_gate.h"
#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_loadout.h"
#include <memory>
#include <stdint.h>

// Tactical Force P12q: the weapon-owned part of weapon_data_t (iuser3, fuser2, fuser3). A weapon with state to predict overrides
// WriteNetExtra / ReadNetExtra; the server and the predicting client call them instead of switching on the weapon id.
struct WeaponNetExtra
{
	int iuser3 = 0;
	float fuser2 = 0.0f;
	float fuser3 = 0.0f;
};

class CBasePlayerGun;	// P15au.1

class CBaseWeaponContext
{
public:
	template<class T> 
	struct AssignedWeaponID {
		static constexpr int32_t value = -1;
	};

	template<class T> inline T* As()
	{
		if (m_iId == AssignedWeaponID<T>::value) {
			return static_cast<T*>(this);
		}
		std::terminate();
	}

	CBaseWeaponContext(std::unique_ptr<IWeaponLayer> &&layer, bool canChamberRound = tf_reload::kDefaultCanChamberRound,
		bool ejectsShells = tf_shells::kDefaultEjectsShells, tf_trigger::ModeDef triggerModes = tf_trigger::kLegacyAuto);
	virtual ~CBaseWeaponContext();

	// called by CBasePlayerWeapons ItemPostFrame()
	virtual void PrimaryAttack() {}		// do "+ATTACK"
	virtual void SecondaryAttack() {}	// do "+ATTACK2"
	virtual void Reload() {}			// do "+RELOAD"
	virtual void WeaponIdle() {}		// called when no buttons pressed

	// Tactical Force P11o: called first by ItemPostFrame(); a weapon that must act every frame (the AWP zoom resume) overrides it
	virtual void ItemPostFrameBegin() {}

	void ItemPostFrame();

	virtual bool ShouldWeaponIdle() { return false; };
	virtual bool CanDeploy();
	virtual const char *PlayerWeaponModel() const { return nullptr; }	// P13m: the p_ model Deploy sets and Precache registers; nullptr = none
	virtual bool Deploy() { return true; };		// returns is deploy was successful	 
	virtual bool CanHolster() { return true; };		// can this weapon be put away right nxow?
	// Tactical Force P15ac (D16): a switch requested while the weapon is busy waits for the running animation (a grenade). 0 = not busy (every gun: unchanged).
	virtual float BusyAnimLeft() { return 0.0f; }
	// P15as.2: the client draws the view model at a frame of the current sequence it sets itself (the melee stab's reverse). false = the engine animates it as always.
	// frame = the frame to show (0 .. numFrames - 1), numFrames = the frames of the sequence; the view model is then held at that frame (frame rate 0).
	virtual bool ViewFrameOverride( float &frame, int &numFrames ) { return false; }
	virtual bool IsPinOutPose() const { return false; }	// P15ac: the p_ pose bit "armed" of a grenade (the pin is out)
	// P15as: what this weapon says about being dropped. SlotRule (every gun, grenade, the C4) = the slot's rule decides (tf_loadout::GetSlotRule); a melee weapon
	// answers from its droppable property (the knife: NotDroppable), which wins over the Melee slot's default rule.
	virtual tf_loadout::DropOverride DropOverride() const { return tf_loadout::DropOverride::SlotRule; }
	virtual void SetSwitchDeferred( bool deferred ) {}	// the player's queued switch rides in the weapon that waits (networked in its WeaponNetExtra)
	virtual bool SwitchDeferred() const { return false; }
	virtual void AdvanceTimers( float dt ) {}		// per frame / per command countdowns of the weapon (server UpdateWeaponTimers and client prediction)
	virtual void Holster();
	virtual bool IsAimingScoped() const { return false; }	// P12z: the player is aiming through a scope (CScopedWeaponContext overrides)
	const char *PlayerAnimExtension( const char *deployExt ) const;	// P12z: the third-person animation set, see tf_player_anim.h
	virtual bool IsUseable();
	virtual bool UsePredicting() { return true; }; // always true because weapon prediction enabled regardless of anything
	// Tactical Force P11c: semi-automatic weapons fire once per trigger press (CS m_iShotsFired behaviour). P12i: derived from the firing mode.
	bool IsSemiAuto() const { return m_iTriggerMode == tf_trigger::kSemi; }
	virtual const char *EmptySound() const { return "weapons/357_cock1.wav"; }
	
	virtual int GetItemInfo(ItemInfo *p) const { return 0; };	// returns 0 if struct not filled out
	virtual int	PrimaryAmmoIndex(); 
	virtual int	SecondaryAmmoIndex(); 

	virtual int iItemSlot();
	virtual int	iItemPosition();
	virtual const char *pszAmmo1();
	virtual int iMaxAmmo1();
	virtual const char *pszAmmo2();
	virtual int	iMaxAmmo2();
	virtual const char *pszName();
	virtual int	iMaxClip();
	int DefaultCarry() const;	// P12m: reserve a new weapon brings (tf_carry)
	virtual int	iWeight();
	virtual	int iFlags();

	bool DefaultDeploy( char *szViewModel, char *szWeaponModel, int iAnim, char *szAnimExt, int body = 0 );
	int DefaultReload( int iClipSize, int iAnim, float fDelay, int body = 0 );
	void StartReloadPose( float duration );		// P13g: server only (no-op in the client DLL)
	void RetimeReloadPose( float remaining );
	void EndReloadPose( const char *why );
	void SendWeaponAnim( int iAnim, int body = 0 );  // skiplocal is 1 if client is predicting weapon animations
	float GetNextPrimaryAttackDelay(float delay);
	bool CanAttack(float attack_time);

	// P15au.1: nullptr unless the weapon is a gun (CBasePlayerGun overrides). Generic code asks here instead of switching on the weapon id.
	virtual CBasePlayerGun *AsGun() { return nullptr; }
	virtual const CBasePlayerGun *AsGun() const { return nullptr; }
	bool IsGun() const { return AsGun() != nullptr; }
	// Tactical Force P11f: can this weapon keep one round in the chamber? Fixed per weapon, set by its constructor, read-only.
	// With a chamber, a reload with at least 1 round loaded fills to magazine + 1; from empty it fills to the magazine.
	bool CanChamberRound() const { return m_fCanChamberRound; }
	// Tactical Force P11h: does this weapon eject a shell when it fires? Fixed per weapon, set by its constructor, read-only.
	bool EjectsShells() const { return m_fEjectsShells; }
	// Tactical Force P11p: u/s taken from the base speed (tf_speed::kBaseMaxSpeed) while this weapon is the active item.
	// 0 by default; a negative value counts as 0 and the total is held at the walking floor (tf_speed::SpeedFromPenalty).
	// P14c (human, 2026-12-01): the penalty comes from the weapon's weight (kg, loaded; tf_speed::PenaltyFromWeight) plus an extra
	// (a zoomed sniper scope). A weapon overrides WeightKg() (and ExtraSpeedPenalty()), never GetSpeedPenalty().
	virtual float WeightKg() const { return 0.0f; }
	virtual float ExtraSpeedPenalty() const { return 0.0f; }
	float GetSpeedPenalty() const { return tf_speed::PenaltyFromWeight( WeightKg()) + ExtraSpeedPenalty(); }
	virtual void WriteNetExtra( WeaponNetExtra &out ) const {}	// P12q: default, nothing to network (out stays zero)
	virtual void ReadNetExtra( const WeaponNetExtra &in ) {}
	bool PlayEmptySound();
	// A grenade never plays a dry-fire (empty) sound in any state (pin pulled and held, last one thrown, count 0; human 2026-12-08): the grenade context says no here,
	// so PlayEmptySound is a no-op for every grenade type whoever calls it.
	virtual bool PlaysEmptySound() const { return true; }
#ifdef TF_DEV_TESTS
	static int s_weaponAnimsSent;	// test build: every SendWeaponAnim call (the hold test counts them)
	static int s_emptySoundsPlayed;	// test build: how many empty sounds were decided to be played (the self-tests check it stays 0 for a grenade)
#endif
	void ResetEmptySound();

	// Tactical Force P12i firing modes (A1 to A3). The supported mask and the default are fixed per weapon type (const, set by the
	// constructor); the current mode is per instance and private, so the invariant "exactly one flag, inside the mask" can only be
	// broken by going around these functions.
	const tf_trigger::ModeDef &TriggerModeDef() const { return m_triggerDef; }
	tf_trigger::ModeMask SupportedTriggerModes() const { return m_triggerDef.supported; }
	tf_trigger::TriggerMode DefaultTriggerMode() const { return m_triggerDef.defaultMode; }
	tf_trigger::TriggerMode GetTriggerMode() const { return m_iTriggerMode; }
	bool SetTriggerMode( int requested );				// A2: refused -> unchanged, developer 2 warning; returns accepted
	void ApplyTriggerModeState( int raw, bool warn );		// A2: save / network value; an invalid one becomes the default

	// Tactical Force P12o burst (A-2). Rounds 2..n run from ItemPostFrame on both sides; the weapon fires each one in FireBurstRound().
	int m_iBurstLeft;			// rounds still to fire in the running burst, 0 = none (weapon_data_t.m_iWeaponState bits 4-5)
	float m_flBurstNext;			// countdown to the next burst round (weapon time base); -0.001 = none (weapon_data_t.m_flPumpTime)
	float m_flBurstSpread;			// the 1st round's spread WITHOUT its sustained term, quantised to 0.001; round k adds the term of its own accuracy (P12x) (weapon_data_t.m_fNextAimBonus)
	int m_fSwitchLatched;			// IN_ALT1 was down in the previous command (weapon_data_t.m_iWeaponState bit 3)
	uint16_t m_usTriggerSwitch;		// events/firemode.sc, precached by the constructor (every context)
	bool BurstRunning() const { return m_iBurstLeft > 0; }
	void StartBurst();			// call right after the 1st round in kBurst: rounds-1 left, the gap timer, the spread, the burst cycle
	virtual void FireBurstRound() {}	// a weapon with kBurst fires ONE later round: bullet, shoot animation, fire event; no accuracy update, no kick
	float BurstRoundSpread();		// m_flBurstSpread; counts the round for the crosshair (shot counter, last spread, TFAccuracy message)
	void EndBurst( const char *reason );	// left = 0, timer off; logs when a burst was running
	void TriggerSwitchFrame();		// P12o: once per command, BEFORE the player next-attack gate (switch_fire_mode / IN_ALT1)
	tf_trigger::IdleIn GetIdleIn();
	bool ReloadAnimOver() { return ShootAnimOver() && !BurstRunning(); }	// the reload gate input: no reload before the burst and its animation end

	// Tactical Force P12i shoot-animation reload rule (A6 to A12): a reload starts only after the last shoot animation has played to its last frame
	float m_flShootAnimEnd;			// countdown to the end of the last shoot animation (weapon time base); -0.001 = none (weapon_data_t.m_flNextReload)
	int m_fReloadQueued;			// 1 = R was pressed during the shoot animation; the reload starts when it ends (weapon_data_t.m_fInZoom)
	bool ShootAnimOver();			// tf_reload_gate::Due( m_flShootAnimEnd )
	void SendShootAnim( int iAnim, int body = 0 );	// SendWeaponAnim + the end of the animation; real shots only (a dry click blocks nothing)
	float ShootAnimLength( int iAnim, bool *fromModel = nullptr );	// the model's length of the sequence, else FallbackShootAnimLength
	virtual float FallbackShootAnimLength( int iAnim ) const { return 0.0f; }	// a weapon with no shoot animation blocks nothing
	// P14i: the last-shot rule. The registry row names the v_ model's last-shot sequence (-1 = none: the normal shoot animation plays)
	int LastShotAnim() const;		// the registry row of m_iId, else -1
	bool PlaysLastShotAnim() const { return m_iClip == 0 && LastShotAnim() >= 0; }	// call after the round was taken from the magazine
	bool HoldsLastShotPose() const { return !UsesNamedAnims() && m_iClip == 0 && LastShotAnim() >= 0; }	// WeaponIdle returns: the last frame stays until reload or switch (P15p: not for a named weapon, idle_empty replaces it)
	void CancelQueuedReload( const char *reason );	// clears the queue (logs "cancel" when one was set)
	const char *WeaponLogName() const;		// the registry code for the id, else "id<N>"
	void ReloadQLog( const char *what, const char *detail = "" );	// a TFRELOADQ line (developer 2)
	int m_fEmptyHoldLogged = 0;			// P15k: TFEMPTY hold was logged for this empty spell (not saved, not networked)

	// Tactical Force P15p: the named 11-animation set (tf_weapon_anim.h). A weapon whose registry row has namedAnims finds its view-model
	// animations by name and plays the _empty variants; every other weapon keeps its index lists and its instant switch-away.
	int m_fDrawnBefore = 0;				// the weapon was drawn since a player got it (saved; weapon_data_t.m_iWeaponState bit 6; cleared by CBasePlayerWeapon::AddToPlayer)
	bool UsesNamedAnims() const;			// the registry row of m_iId has namedAnims, or shotgunAnims (the shotgun set shares the 9 gun roles)
	// P15ai: the 14-animation shotgun set: the gun set without reload / reload_empty + start_reload[_empty], insert, end_reload[_empty]
	bool UsesShotgunAnims() const;			// the registry row of m_iId has shotgunAnims
	const tf_weapon_anim::ShotgunAnimSet &ShotgunAnims();	// resolved from the current view model, cached by its header
	int ShotgunAnim( tf_weapon_anim::ShotgunRole r );	// PickShotgun on ShotgunAnims()
	float ShotgunAnimLength( tf_weapon_anim::ShotgunRole r, int *seqOut = nullptr, bool *fromModel = nullptr );	// the model length, else FallbackShotgunAnimLength( r )
	virtual float FallbackShotgunAnimLength( tf_weapon_anim::ShotgunRole r ) const { return 0.0f; }
	virtual void OnHolsterStart() {}		// StartHolster (gun path) is about to send holster / holster_empty
	// P15ac, P15af: the 6-animation grenade set (idle, pullpin, throw, draw, holster, holster_pulledpin), found by name
	bool UsesGrenadeAnims() const;			// the registry row of m_iId has grenadeAnims
	const tf_weapon_anim::GrenadeAnimSet &GrenadeAnims();	// resolved from the current view model, cached by its header
	int GrenadeAnim( tf_weapon_anim::GrenadeRole r );	// the role's sequence, -1 when the model has none
	float GrenadeAnimLength( tf_weapon_anim::GrenadeRole r, int *seqOut = nullptr, bool *fromModel = nullptr );	// the model length, else FallbackGrenadeAnimLength( r )
	virtual float FallbackGrenadeAnimLength( tf_weapon_anim::GrenadeRole r ) const { return 0.0f; }
	// P15af: the grenade holster plays one of two sequences: holster (pin in) or holster_pulledpin (the pin is out); HolsterLength and StartHolster ask here once
	virtual tf_weapon_anim::GrenadeRole GrenadeHolsterRole() const { return tf_weapon_anim::GrenadeRole::Holster; }
	virtual void OnGrenadeHolsterStart() {}		// StartHolster sent the grenade holster sequence (a grenade with the pin out starts putting it back)
	// P15as: the 6-animation melee set (idle, slash, draw, stab_start, stab_release, holster), found by name, no fallbacks
	bool UsesMeleeAnims() const;			// the registry row of m_iId has meleeAnims
	const tf_weapon_anim::MeleeAnimSet &MeleeAnims();	// resolved from the current view model, cached by its header
	int MeleeAnim( tf_weapon_anim::MeleeRole r );		// the role's sequence, -1 when the model has none
	float MeleeAnimLength( tf_weapon_anim::MeleeRole r, int *seqOut = nullptr, bool *fromModel = nullptr );	// the model length, else FallbackMeleeAnimLength( r )
	virtual float FallbackMeleeAnimLength( tf_weapon_anim::MeleeRole r ) const { return 0.0f; }
	virtual void OnMeleeHolsterStart() {}		// StartHolster sent the melee holster sequence
	bool IsAnimEmpty() const;			// a magazine weapon with m_iClip <= 0 (reserve ammo does not matter; the USP chambered round is inside m_iClip)
	const tf_weapon_anim::AnimSet &NamedAnims();	// resolved from the current view model, cached by its header
	int NamedAnim( tf_weapon_anim::Role r );	// Pick on NamedAnims(): the role, else its fallback, else -1
	float NamedAnimLength( tf_weapon_anim::Role r, int *seqOut = nullptr, bool *fromModel = nullptr );	// the model length of the picked sequence, else FallbackAnimLength( r )
	virtual float FallbackAnimLength( tf_weapon_anim::Role r ) const { return 0.0f; }	// used when the model cannot be read
	int SendNamedShootAnim( bool lastRound );	// returns the sequence sent	// the shoot (or shoot_empty) animation + the P12i reload block; the idle is due when it ends
	void NamedWeaponIdle();				// idle / idle_empty when the idle is due (a Hold keeps the last-shot frame)
	float HolsterLength();				// 0 = instant switch (not a named weapon, or the model has no holster animation)
	bool StartHolster();				// plays holster / holster_empty, ends a burst, cancels a reload; false = no holster (switch at once)
	void NamedLog( const char *line );		// a TFWANIM line with side= (and p= on the server)

	// Tactical Force P10a: accuracy model (shared by client prediction and server)
	const tf_accuracy::Profile *AccuracyProfile() const;
	float ConsumeShotSpread( tf_accuracy::FireMode mode );	// spread for the shot about to fire; updates m_accuracy
	void NoteShotResult( const Vector &dir );	// after FireBullets: completes the tf_spread_log line
	void ResetAccuracy( const char *reason, bool notify = true );
	tf_accuracy::Movement GetAccuracyMovement();

	static ItemInfo ItemInfoArray[ MAX_WEAPONS ];
	static AmmoInfo AmmoInfoArray[ MAX_AMMO_SLOTS ];

	int	m_iId;							// WEAPON_???
	int m_iPlayEmptySound;
	int m_fFireOnEmpty;					// True when the gun is empty and the player is still holding down the attack key(s)
	int m_fTriggerLatched;				// P11c: semi-auto only. 1 after a shot or a dry click until IN_ATTACK is released (weapon_data_t.iuser2)
	float m_flPumpTime;
	int	m_fInSpecialReload;				// Are we in the middle of a reload for the shotguns
	float m_flNextPrimaryAttack;		// soonest time ItemPostFrame will call PrimaryAttack
	float m_flNextSecondaryAttack;		// soonest time ItemPostFrame will call SecondaryAttack
	float m_flPrevPrimaryAttack;		// required for calculating floating point error correction for primary fire timing
	float m_flLastFireTime;				// 
	float m_flTimeWeaponIdle;			// soonest time ItemPostFrame will call WeaponIdle
	int	m_iPrimaryAmmoType;				// "primary" ammo index into players m_rgAmmo[]
	int	m_iSecondaryAmmoType;			// "secondary" ammo index into players m_rgAmmo[]
	int	m_iClip;						// number of shots left in the primary weapon clip, -1 it not used
	int	m_iClientClip;					// the last version of m_iClip sent to hud dll
	int	m_iClientWeaponState;			// the last version of the weapon state sent to hud dll (is current weapon, is on target)
	int	m_fInReload;					// Are we in the middle of a reload;
	int	m_iDefaultAmmo;					// how much ammo you get when you pick up this weapon as placed by a level designer.
	// P12u sustained-fire accuracy: per-weapon properties (percent / percentage points per shot / seconds). The defaults apply to every weapon; a weapon
	// overrides them in its constructor with SetSustainedAccuracy. A sniper or marksman rifle never keeps its accuracy under sustained fire.
	float m_flMinAccuracy = tf_accuracy::kDefaultMinAccuracy;		// 0 to 100: the floor the accuracy never drops below
	float m_flAccuracyDrop = tf_accuracy::kDefaultAccuracyDrop;		// percentage points lost per shot
	float m_flAccuracyBurstDrop = tf_accuracy::kDefaultAccuracyDrop;	// P12y: per round fired in Burst trigger mode (SetSustainedAccuracy: -1 = the same as m_flAccuracyDrop)
	float m_flAccuracyStableTime = tf_accuracy::kDefaultAccuracyStableTime;	// s standing still to recover min -> 100 (crouching: x0.8)
	void SetSustainedAccuracy( float minAccuracy, float drop, float stableTime, float burstDrop = -1.0f );	// clamps min to [0,100], drop to [0,100], stable to >= 0
	tf_accuracy::Sustained GetSustained() const;
	// P15x rate of fire (RPM). The range is fixed per weapon type (set by the constructor through SetRateOfFireRange; 0 / 0 = undefined: the weapon keeps its own
	// cycle time). The picked value is per instance, chosen once by the server when a player first gets the instance (CBasePlayerWeapon::TF_EnsureRateOfFire)
	// and networked in weapon_data_t.iuser4. The client never picks.
	int m_iMinRateOfFire = tf_rate_of_fire::kUndefined;
	int m_iMaxRateOfFire = tf_rate_of_fire::kUndefined;
	int m_iRateOfFire = tf_rate_of_fire::kUndefined;	// 0 = undefined / not picked yet: the weapon's own cycle time
	void SetRateOfFireRange( int minRpm, int maxRpm );	// tf_rate_of_fire::MakeRange; constructor only
	tf_rate_of_fire::Range RateOfFireRange() const { return { m_iMinRateOfFire, m_iMaxRateOfFire }; }
	int RateOfFire() const { return m_iRateOfFire; }
	bool HasRateOfFire() const { return m_iRateOfFire > 0; }
	bool PickRateOfFire( int roll, const char *why, bool forced );	// NeedsPick -> m_iRateOfFire = Pick( roll ), logs TFROF pick; returns true when it picked
	void ApplyRateOfFireState( int raw );	// tf_rate_of_fire::FromState (client net read, save restore); logs TFROF net on the client when it changes
	float ShotInterval( float fallbackCycle ) const { return tf_rate_of_fire::ShotInterval( m_iRateOfFire, fallbackCycle ); }
	tf_accuracy::Sustained GetSustainedActive() const;	// GetSustained with drop = the burst drop while the trigger mode is Burst (the drop of the shot about to fire)
	tf_accuracy::State m_accuracy;		// P10a: networked via weapon_data_t (fuser1, iuser1, fuser4); not saved
	float m_flLastShotSpread;			// P10a: spread of the last counted shot (readout, local only)
	unsigned m_uShotCounter;			// P10b: counted local shots (shots with ShouldRunFuncs), for the crosshair shot detection
	tf_accuracy::FireMode m_lastShotMode;
	struct {
		bool pending;
		tf_accuracy::State before;
		tf_accuracy::Movement mv;
	} m_shotLog;						// P10a: data for the tf_spread_log line, completed by NoteShotResult
	std::unique_ptr<IWeaponLayer> m_pLayer;

protected:
	static bool SpreadLogOn();			// P12g: tf_spread_log (server) / tf_spread_debug (client)
	static void SpreadLogLine( const char *line );
	// P11h: every fire event goes through this. It writes the shell flag into params.bparam2, then plays the event
	// (only when m_pLayer->ShouldRunFuncs()).
	void PlaybackFireEvent( WeaponEventParams &params );

	const tf_trigger::ModeDef m_triggerDef;	// P12i: set once by the constructor
	const bool m_fEjectsShells;		// P11h: set once by the constructor, never written afterwards (const)
	const bool m_fCanChamberRound;	// P11f: set once by the constructor, never written afterwards (const)
	void FinishShootAnim( int iAnim, float len, bool fromModel );	// m_flShootAnimEnd, the TFANIM line, the queued reload moves

private:
	tf_weapon_anim::MeleeAnimSet m_meleeSet;	// P15as: cache of MeleeAnims()
	const studiohdr_t *m_meleeSetHdr = nullptr;
	bool m_meleeSetValid = false;
	tf_weapon_anim::GrenadeAnimSet m_grenadeSet;	// P15ac: cache of GrenadeAnims()
	const studiohdr_t *m_grenadeSetHdr = nullptr;
	bool m_grenadeSetValid = false;
	tf_weapon_anim::ShotgunAnimSet m_shotgunSet;	// P15ai: cache of ShotgunAnims()
	const studiohdr_t *m_shotgunSetHdr = nullptr;
	bool m_shotgunSetValid = false;
	tf_weapon_anim::AnimSet m_animSet;		// P15p: cache of NamedAnims()
	const studiohdr_t *m_animSetHdr = nullptr;	// the header m_animSet was resolved from
	bool m_animSetValid = false;
	float m_flPendingBurstSpread = 0.0f;	// P12o: the spread ConsumeShotSpread returned last, taken by StartBurst
	tf_trigger::TriggerMode m_iTriggerMode;	// P12i: always exactly one flag inside m_triggerDef.supported (the default after construction, A3)
};
