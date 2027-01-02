/*
tf_gun_weapon.h - Tactical Force P15au.1 / P15az.4: CBasePlayerGun, the base of every gun (shared by the server weapon and the predicting client weapon)
A gun is a weapon that fires rounds from a magazine, cylinder or tube. A knife, a grenade, the C4 or a shield is not a gun. Like CPlayerBaseMelee and
CGrenadeWeaponContext it is a weapon CONTEXT deriving from CBaseWeaponContext (the weapon-behaviour base), not from the server entity CBasePlayerWeapon:
the entity holds a context, and every weapon's behaviour lives in the context layer (so the client can predict a gun).
P15az.4: the gun-only state lives here (the chamber and shell flags, the sustained accuracy properties, the rate of fire, the burst, the accuracy state,
the shoot-animation reload gate, the recoil kick direction) together with the magazine ("gun clip") and reserve ("gun backpack ammo") properties.
Generic code reaches them only through CBaseWeaponContext::AsGun().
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
#include "weapons/tf_accuracy.h"
#include "weapons/tf_reload.h"
#include "weapons/tf_rate_of_fire.h"
#include "weapons/tf_weapon_attach.h"
#include "weapons/tf_shells.h"
#include "weapons/tf_reload_gate.h"
#include <memory>

namespace tf_scope { struct ScopeDef; }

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

	// ---- P15az.4: the magazine ("gun clip"). The storage is the generic item field CBaseWeaponContext::m_iClip (the HUD, the weapon box and the network read it) ----
	int Clip() const { return m_iClip; }			// rounds loaded, the chambered round included
	void SetClip( int rounds );				// clamped to 0..FullLoad()
	int MagazineSize() const;				// iMaxClip(): the magazine without the chamber round
	int FullLoad() const;					// MagazineSize() + 1 when the gun chambers a round, else MagazineSize()
	bool IsClipEmpty() const { return m_iClip <= 0; }
	// ---- P15az.4: the reserve ("gun backpack ammo"): the player's rounds of this gun's ammo type (shared by every gun of the type) ----
	int ReserveAmmo() const;				// the player's rounds of the ammo type; 0 when the type is unknown (< 0)
	void SetReserveAmmo( int rounds );			// clamped to 0..MaxReserveAmmo(); a no-op when the type is unknown
	int MaxReserveAmmo() const;				// iMaxAmmo1(): the carry limit of the ammo type
	const char *AmmoTypeName() const;			// pszAmmo1()
	bool HasReserveAmmo() const { return ReserveAmmo() > 0; }
	int RoundsToReload() const;				// rounds a reload would move from the reserve to the magazine now (tf_reload::RoundsToLoad, the P11f chamber rule)

	// ---- Tactical Force P11f / P11h: the chamber and the shells. Fixed per weapon, set by its constructor, read-only ----
	// With a chamber, a reload with at least 1 round loaded fills to magazine + 1; from empty it fills to the magazine.
	bool CanChamberRound() const { return m_fCanChamberRound; }
	bool EjectsShells() const { return m_fEjectsShells; }
	// The reload: a reload starts only if it adds at least 1 round and there is reserve (the chamber adds 1 to a non-empty magazine)
	int DefaultReload( int iClipSize, int iAnim, float fDelay, int body = 0 );
	void CompleteReload();			// ItemPostFrame: the reload time is over; moves RoundsToReload() rounds from the reserve to the magazine

	// ---- P15dg.2: one accuracy percentage per gun (the weapon's row of the human's table: max, min, drop per shot, restore time; task 112). A weapon sets it in its
	// constructor with SetAccuracy( <W>_MAX_ACCURACY, <W>_MIN_ACCURACY, <W>_ACCURACY_DROP, <W>_ACCURACY_RESTORE_TIME ) and is checked against tf_accuracy::AccuracyFor by a self-test. ----
	tf_accuracy::WeaponAccuracy m_weaponAccuracy = tf_accuracy::MakeWeaponAccuracy( 100.0f, 100.0f, 0.0f );
	bool m_fHasAccuracy = false;			// false = a gun with no row (fires with spread 0, has no state)
	void SetAccuracy( float maxAccuracy, float minAccuracy, float drop, float restoreTime, float burstDrop = -1.0f );	// constructor only; clamps
	bool HasAccuracy() const { return m_fHasAccuracy; }

	// ---- P15x rate of fire (RPM). The range is fixed per weapon type (set by the constructor through SetRateOfFireRange; 0 / 0 = undefined: the weapon keeps its own
	// cycle time). The picked value is per instance, chosen once by the server when a player first gets the instance (CBasePlayerWeapon::TF_EnsureRateOfFire)
	// and networked in weapon_data_t.iuser4. The client never picks. ----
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

	// ---- P15db.1 attachments: the items mounted on this gun INSTANCE (the ACOG). Per instance like the rate of fire: it travels with the entity into a weaponbox and to whoever
	// picks the gun up, and is saved in a single-player save. Not networked yet (task 96 adds the carriers). Callers check SupportsById first. ----
	tf_weapon_attach::Mounted m_attach;
	const tf_weapon_attach::Mounted &Attachments() const { return m_attach; }
	void SetAttachments( const tf_weapon_attach::Mounted &m ) { m_attach = m; }
	tf_weapon_attach::ItemId ScopeItem() const { return m_attach.item[(int)tf_weapon_attach::SlotKind::Scope]; }

	// ---- P15db.5 (V9, V10) / P15de.1: a mounted optic (the ACOG, the 8x) zooms by its own tf_scope item row, and its weight slows the gun while it is in hand ----
	const tf_scope::ScopeDef *MountedScope() const;	// the scope row of the mounted item (P15de.1: the ACOG's or the 8x's own row); nullptr for a plain gun and for a gun with a scope of its own (the AR-10, the Dragunov: they take no item)
	bool CanZoomNow() const;			// P15dd.3: the gun has a scope row of its own or a mounted scope (a Default AWP has neither): what a bot asks before it waits for a zoom
	bool IsMountZoomed() const;			// MountedScope() && the player's FOV is a zoomed one
	bool MountedScopeSecondary();			// the six guns' SecondaryAttack: one zoom level toggle (AC1); false = nothing (AC2, a plain gun)
	void DropMountZoom( const char *why );	// FOV 0 when zoomed through a mount (TFSCOPE "zoom=0 (<why>)"); nothing otherwise
	void PrecacheMountZoom();			// constructors of the guns that take an item: the scopezoom event
	float AttachmentWeightKg() const override;
	bool SlowsAsZoomed() const override { return IsMountZoomed(); }	// P15dd.2: the ACOG zoomed follows the shared zoomed speed rule
	bool IsAimingScoped() const override { return IsMountZoomed(); }
	void OnHolsterStart() override;
	void Holster() override;
	uint16_t m_usMountZoom = 0;			// events/scopezoom.sc

	// ---- Tactical Force P12o burst (A-2). Rounds 2..n run from ItemPostFrame on both sides; the weapon fires each one in FireBurstRound(). ----
	int m_iBurstLeft = 0;			// rounds still to fire in the running burst, 0 = none (weapon_data_t.m_iWeaponState bits 4-5)
	float m_flBurstNext = -0.001f;		// countdown to the next burst round (weapon time base); -0.001 = none (weapon_data_t.m_flPumpTime)
	bool BurstRunning() const { return m_iBurstLeft > 0; }
	void StartBurst();			// call right after the 1st round in kBurst: rounds-1 left, the gap timer, the burst cycle
	virtual void FireBurstRound() {}	// a weapon with kBurst fires ONE later round: bullet, shoot animation, fire event; no accuracy update, no kick
	float BurstRoundSpread();		// P15dg.2: a later round of a burst is a shot like any other: ConsumeShotSpread() (each round fires with the accuracy the previous one left)
	void EndBurst( const char *reason );	// left = 0, timer off; logs when a burst was running
	void StepBurst();			// ItemPostFrame, first: fires the next burst round when it is due, ends the burst on an empty magazine

	// ---- Tactical Force P10a / P15dg.2: accuracy model (shared by client prediction and server) ----
	bool ZoomedForAccuracy() const;			// the gun has a scope (own row or a mounted optic) and the player's FOV is zoomed: the same test on both sides
	tf_accuracy::Optic ActiveOptic() const;		// tf_scope::OpticFor( m_iId, ScopeItem())
	float ConsumeShotSpread();			// the spread of the shot about to fire (no argument: the mode is in the model); the drop, the log, the cl_lw 0 message
	void NoteShotResult( const Vector &dir );	// after FireBullets: completes the tf_spread_log line
	void AdvanceAccuracy( float dt );		// after this step's m_flNextPrimaryAttack countdown, both sides: the restore (R4)
	void RefreshAccuracy( const char *reason, bool notify = true );	// deploy / holster / reload: NO state change (R6: the deficit survives); logs and refreshes the cl_lw 0 message
	float CurrentAccuracyPercent() const;			// the accuracy the next shot stands at before the movement penalty (the readout)
	float AccuracyRecoveredPercent() const;		// tf_accuracy::RecoveredPercent with the live zoom and movement (the bots)
	matrix3x3 AimWithError( const matrix3x3 &aim, float spread, uint32_t seed );	// P15dg.2 R7: the shotguns' aim error turns the whole pellet pattern
	void SendAccuracyMessage( float lastSpread );	// server, cl_lw 0 (TFAccuracy)
	tf_accuracy::Movement GetAccuracyMovement() const;
	tf_accuracy::AccuracyState m_accuracy;		// networked via weapon_data_t (m_fReloadTime = deficit, fuser1 = crouchIdle, iuser1 = shots, fuser4 = age); not saved
	float m_flLastShotSpread = 0.0f;		// P10a: spread of the last counted shot (readout, local only)
	unsigned m_uShotCounter = 0;			// P10b: counted local shots (shots with ShouldRunFuncs), for the crosshair shot detection
	struct {
		bool pending = false;
		tf_accuracy::AccuracyState before;
		tf_accuracy::Movement mv;
		float shotPercent = 0.0f;		// the accuracy the shot was fired at (after the movement penalty)
		float currentPercent = 0.0f;		// before the penalty
		float capPercent = 0.0f;
		float penalty = 0.0f;
		bool zoomed = false;
		bool burst = false;
		tf_accuracy::Optic optic = tf_accuracy::kNoOptic;
	} m_shotLog;						// data for the tf_spread_log line, completed by NoteShotResult

	// ---- Tactical Force P12i shoot-animation reload rule (A6 to A12): a reload starts only after the last shoot animation has played to its last frame ----
	float m_flShootAnimEnd = -0.001f;	// countdown to the end of the last shoot animation (weapon time base); -0.001 = none (weapon_data_t.m_flNextReload)
	int m_fReloadQueued = 0;		// 1 = R was pressed during the shoot animation; the reload starts when it ends (weapon_data_t.m_fInZoom)
	bool ShootAnimOver();			// tf_reload_gate::Due( m_flShootAnimEnd )
	bool ReloadAnimOver() { return ShootAnimOver() && !BurstRunning(); }	// the reload gate input: no reload before the burst and its animation end
	void SendShootAnim( int iAnim, int body = 0 );	// SendWeaponAnim + the end of the animation; real shots only (a dry click blocks nothing)
	float ShootAnimLength( int iAnim, bool *fromModel = nullptr );	// the model's length of the sequence, else FallbackShootAnimLength
	virtual float FallbackShootAnimLength( int iAnim ) const { return 0.0f; }	// a weapon with no shoot animation blocks nothing
	// P14i: the last-shot rule. The registry row names the v_ model's last-shot sequence (-1 = none: the normal shoot animation plays)
	int LastShotAnim() const;		// the registry row of m_iId, else -1
	bool PlaysLastShotAnim() const { return m_iClip == 0 && LastShotAnim() >= 0; }	// call after the round was taken from the magazine
	bool HoldsLastShotPose() const { return !UsesNamedAnims() && m_iClip == 0 && LastShotAnim() >= 0; }	// WeaponIdle returns: the last frame stays until reload or switch (P15p: not for a named weapon, idle_empty replaces it)
	void CancelQueuedReload( const char *reason );	// clears the queue (logs "cancel" when one was set)
	void ReloadQLog( const char *what, const char *detail = "" );	// a TFRELOADQ line (developer 2)
	int SendNamedShootAnim( bool lastRound );	// returns the sequence sent	// the shoot (or shoot_empty) animation + the P12i reload block; the idle is due when it ends
	void NamedWeaponIdle();				// idle / idle_empty when the idle is due (a Hold keeps the last-shot frame)

	// ItemPostFrame, the reload keys (the shoot-animation gate): R pressed in the frame of a shot is queued, and the queue starts the reload when the animation ends
	void QueueReloadAfterShot();			// right after PrimaryAttack when R is held: queues the reload while the shot animation plays
	// A deploy, a holster or a holster animation: the burst, the queued reload, the shoot-animation block and the accuracy state are gone
	void OnDeployed();
	void OnHolstered();

	// ---- P14c recoil: CS m_iDirection (0/1), networked in each gun's WeaponNetExtra (iuser3; the AUG A3 keeps fuser2) ----
	int m_iKickDirection = 0;

protected:
	static bool SpreadLogOn();			// P12g: tf_spread_log (server) / tf_spread_debug (client)
	static void SpreadLogLine( const char *line );
	void FinishShootAnim( int iAnim, float len, bool fromModel );	// m_flShootAnimEnd, the TFANIM line, the queued reload moves

	const bool m_fEjectsShells;		// P11h: set once by the constructor, never written afterwards (const)
	const bool m_fCanChamberRound;	// P11f: set once by the constructor, never written afterwards (const)

};
