/*
npc_human.h - Tactical Force P14c / P14d / P14q: CNpcHuman, a human NPC that fights with its gun (server); the walking, missions and hearing are CNpcBase's (P14q)
An ability bit mask (walk, run, jump, swim, ...) decides what it may traverse: every path it plans or follows passes that mask, nothing
else decides. It holds one weapon (shown with that weapon's p_ model) and drops it in a weaponbox when it dies. It never uses the Half-Life
node graph: BuildRoute and FRefreshRoute feed the standard monster movement from the P14b path.
P14d: it sees and hears enemies (players and NPCs of another team), chases along waypoints, stops to fire its one weapon with the weapon's
own damage and accuracy model (the shared one-percentage accuracy model of the weapon table, P15dg.3, on top of its own aim error), reloads from a reserve and searches for a
lost target. A grenade attack is an extension point (CheckRangeAttack2 returns FALSE).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "npc/npc_base.h"
#include "schedule.h"
#include "nav/tf_nav_world.h"
#include "npc/tf_npc_types.h"
#include "npc/tf_npc_anim_rate.h"
#include "npc/tf_npc_loadout.h"
#include "npc/tf_npc_weapon.h"
#include "weapons/tf_accuracy.h"
#include "npc/tf_npc_break.h"
#include "npc/tf_npc_break_server.h"

class CNpcHuman : public CNpcBase
{
	DECLARE_CLASS( CNpcHuman, CNpcBase );
public:
	float SmgChance( void ) const { return m_flTfSmgChance; }
	void SetSmgChance( float percent ) { m_flTfSmgChance = tf_npc::ClampChance( percent ); }
	int TfWeaponId( void ) const { return m_iTfWeaponId; }
	void ForceWeapon( const tf_weapon_registry::WeaponEntry *entry ) { m_pForcedWeapon = entry; }	// before Spawn only

	// P14d Q7 / Q8: the aim error range (percent, 100 = straight at the target, 0 = up to 45 degrees off) and the reserve ammunition (-1 = unlimited).
	float MinAccuracy( void ) const { return m_flTfMinAccuracy; }
	float MaxAccuracy( void ) const { return m_flTfMaxAccuracy; }
	void SetAccuracyRange( float minPercent, float maxPercent );
	int ReserveAmmo( void ) const { return m_iTfReserve; }
	void SetReserveAmmo( int rounds ) { m_iTfReserve = rounds < tf_npc_weapon::kUnlimitedReserve ? 0 : rounds; }
	int Clip( void ) const { return m_iTfClip; }
	float CurrentAccuracy( void ) const;				// percent now (the aim-in time applied)

	void KeyValue( KeyValueData *pkvd ) override;			// "weapon" (code), "smg_chance", "min_accuracy", "max_accuracy", "reserve_ammo"; else CNpcBase
	void Spawn( void ) override;
	void Precache( void ) override;
	int Classify( void ) override { return CLASS_HUMAN_MILITARY; }
	void SetYawSpeed( void ) override { pev->yaw_speed = 150; }
	int IRelationship( CBaseEntity *pTarget ) override;		// no attack when out of ammunition or tf_npc_attack 0 (test build): the hostile ones become R_NO
	void Killed( entvars_t *pevAttacker, int iGib ) override;
	void MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval ) override;
	void SetActivity( Activity NewActivity ) override;		// the speed-matching playback rate on top of the base
	Schedule_t *GetScheduleOfType( int Type ) override;
	void StartTask( Task_t *pTask ) override;
	void RunTask( Task_t *pTask ) override;
	void HandleAnimEvent( MonsterEvent_t *pEvent ) override;	// ignores the Half-Life grunt shoot events 4 / 5 / 6 and the muzzle flash 5001
	BOOL CheckRangeAttack1( float flDot, float flDist ) override;
	BOOL CheckRangeAttack2( float flDot, float flDist ) override;	// FALSE: the grenade extension point (a later task)
	void CheckAmmo( void ) override;				// bits_COND_NO_AMMO_LOADED when the magazine is empty
	Vector GetGunPosition( void ) override;				// attachment 0 of the model

	void TfLegsForCurrentSequence( void );					// P14n test aid (tf_npc_anim): the legs layer for the sequence the NPC plays now (standing aim or reload -> legs, else none)

	DECLARE_DATADESC();
	CUSTOM_SCHEDULES;

protected:
	virtual const tf_npc::NpcType &Type( void ) const = 0;
	void TF_DropNpcWeapon( void );

	// P14q hooks of CNpcBase: the gun side of the shared behaviour (today's code of CNpcHuman, moved here unchanged)
	bool CanFight( void ) const override;				// a weapon with rounds left, and the tf_npc_attack setting
	bool CanHitFromHere( void ) override;				// bits_COND_CAN_RANGE_ATTACK1
	tf_nav::AbilityMask DefaultAbilities( void ) const override;	// the type row
	Schedule_t *CombatSchedule( CBaseEntity *pEnemy ) override;	// reload, engage, chase, search (guard: turn to it)
	Schedule_t *IdleTopUpSchedule( void ) override;		// no enemy for 3 s and the magazine below half: reload
	float WantedSpeed( bool run ) const override;
	float BreakDps( void ) const override { return WeaponDps(); }
	void BreakFacePose( void ) override;
	void BreakAttackStep( CBaseEntity *target, float now ) override;	// shoots the obstacle: magazine, reload, TF_FireAt
	void TypeThinkEarly( float dt ) override;			// the aim pitch and the legs layer
	void TypeThink( float dt ) override;				// muzzle flash, accuracy recovery, aim-in time, reaction delay
	void InfoGun( const char *&weapon, int &clip, int &reserve ) const override;

	float WeaponDps( void ) const;						// damage per second of the current weapon on a still target
	void TF_FireAt( const Vector &target, float accuracyOverride );	// one round at a point (accuracyOverride < 0 = CurrentAccuracy)
	float RateFor( bool run ) const;		// P14n: tf_npc::LocomotionRate on the type row (run floor, walk cap)

	// P14d combat
	const tf_npc_weapon::Spec *Spec( void ) const { return tf_npc_weapon::SpecFor( m_iTfWeaponId ); }
	const tf_npc_weapon::CombatStyle &Style( void ) const;
	tf_npc::WeaponPose Pose( void ) const;
	bool HasAmmoLeft( void ) const;					// a round in the magazine or in the reserve
	bool NeedsReload( void ) const;					// empty magazine with rounds in the reserve
	bool Crouched( void ) const { return m_bTfCrouched != 0; }
	void PlayPose( tf_npc::AnimAction action, Activity act, bool hold );	// the model sequence by name; hold = frozen on its first frame (the aiming pose)
	void UpdateAimPitch( void );					// P14n: the pitch blend and the head controller toward the enemy while aiming, firing or reloading (else centred)
	void ApplyFireLegs( tf_npc::AnimAction action );	// P14n: gaitsequence = the row's straight legs for a standing aim, fire or reload; 0 for every other action
	void TF_FireOnce( CBaseEntity *pEnemy );
	tf_accuracy::Movement TF_Movement( void ) const;
	tf_accuracy::AccuracyState LoadAccuracy( void ) const;
	void StoreAccuracy( const tf_accuracy::AccuracyState &s );
	void FinishReload( void );
	float EnemyDot( CBaseEntity *pEnemy ) const;

	int m_iTfWeaponId = 0;
	int m_iTfClip = -1;			// rounds in the magazine; -1 = a full magazine (resolved when the weapon is known)
	int m_iTfHead = 0;
	float m_flTfSmgChance = 50.0f;
	const tf_weapon_registry::WeaponEntry *m_pForcedWeapon = nullptr;	// not saved

	// P14d combat state (the accuracy state split into saved scalars; P15dg.3: the player gun's AccuracyState, no optic)
	float m_flTfDeficit = 0.0f;		// points below the gun's cap (tf_accuracy::AccuracyState::deficit)
	float m_flTfCrouchIdle = 0.0f;	// s crouched, still and not firing
	int m_iTfShots = 0;			// informative: an NPC has no recoil kick
	float m_flTfAge = tf_accuracy::kAgeCap;
	float m_flTfMinAccuracy = -1.0f;	// < 0 until Spawn takes the type row default
	float m_flTfMaxAccuracy = -1.0f;
	int m_iTfReserve = -2;			// -1 unlimited; -2 until Spawn takes the type row default
	float m_flTfAimTime = 0.0f;		// Q16: seconds the enemy has been in view while the NPC stood still
	float m_flTfNextShot = 0.0f;
	float m_flTfReactionUntil = 0.0f;
	float m_flTfReloadDone = 0.0f;
	float m_flTfLastShotTime = -100.0f;
	int m_iTfBurstLeft = 0;
	int m_bTfCrouched = 0;
	float m_flTfLastPitchLog = 0.0f;					// P14n: debug only
	EHANDLE m_hTfAimEnemy;
};
