/*
npc_human.h - Tactical Force P14c: CNpcHuman, a human NPC that walks the map along tf_nav waypoint paths (server)
An ability bit mask (walk, run, jump, swim, ...) decides what it may traverse: every path it plans or follows passes that mask, nothing
else decides. It holds one weapon (shown with that weapon's p_ model) and drops it in a weaponbox when it dies. It never uses the Half-Life
node graph: BuildRoute and FRefreshRoute feed the standard monster movement from the P14b path.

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
#include "npc/tf_npc_loadout.h"

enum
{
	SCHED_TF_PATROL = LAST_COMMON_SCHEDULE + 1,
	LAST_TF_NPC_SCHEDULE
};

enum
{
	TASK_TF_PICK_PATROL_GOAL = LAST_COMMON_TASK + 1,
	TASK_TF_BUILD_PATH,
	LAST_TF_NPC_TASK
};

class CNpcHuman : public CNpcBase
{
	DECLARE_CLASS( CNpcHuman, CNpcBase );
public:
	float SmgChance( void ) const { return m_flTfSmgChance; }
	void SetSmgChance( float percent ) { m_flTfSmgChance = tf_npc::ClampChance( percent ); }
	tf_nav::AbilityMask Ability( void ) const { return m_ability; }
	bool HasAbility( tf_nav::Ability a ) const { return ( m_ability & (tf_nav::AbilityMask)a ) != 0; }
	void SetAbility( tf_nav::AbilityMask m ) { m_ability = m; }
	int TfWeaponId( void ) const { return m_iTfWeaponId; }
	void ForceWeapon( const tf_weapon_registry::WeaponEntry *entry ) { m_pForcedWeapon = entry; }	// before Spawn only
	bool IsPatrolling( void ) const { return m_navFollower.Active(); }

	void KeyValue( KeyValueData *pkvd ) override;			// "ability", "weapon" (code), "smg_chance"; else CNpcBase
	void Spawn( void ) override;
	void Precache( void ) override;
	int Classify( void ) override { return CLASS_HUMAN_MILITARY; }
	void SetYawSpeed( void ) override { pev->yaw_speed = 150; }
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType ) override;
	void Killed( entvars_t *pevAttacker, int iGib ) override;
	BOOL BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget ) override;
	BOOL FRefreshRoute( void ) override;
	void Move( float flInterval ) override;
	void MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval ) override;
	void SetActivity( Activity NewActivity ) override;		// the speed-matching playback rate on top of the base
	Schedule_t *GetSchedule( void ) override;
	Schedule_t *GetScheduleOfType( int Type ) override;
	void StartTask( Task_t *pTask ) override;
	void HandleAnimEvent( MonsterEvent_t *pEvent ) override;	// ignores the Half-Life grunt shoot events 4 / 5 / 6 and the muzzle flash 5001

	void LogInfo( void );						// one tf_npc_info line

	DECLARE_DATADESC();
	CUSTOM_SCHEDULES;

protected:
	virtual const tf_npc::NpcType &Type( void ) const = 0;
	void TF_DropNpcWeapon( void );
	BOOL FillRouteFromFollower( int flags );
	void HandleStuck( const tf_nav::Steer &steer );
	float WantedSpeed( bool run ) const;

	tf_nav::AbilityMask m_ability = tf_nav::kAbilityFootOnly;
	int m_iTfWeaponId = 0;
	int m_iTfClip = -1;			// rounds in the magazine; -1 = a full magazine (read from the weapon when it drops)
	int m_iTfHead = 0;
	float m_flTfSmgChance = 50.0f;
	float m_flNextFlinch = 0.0f;
	const tf_weapon_registry::WeaponEntry *m_pForcedWeapon = nullptr;	// not saved
	tf_nav::PathFollower m_navFollower;		// not saved
	tf_nav::EdgeBlacklist m_navBlacklist;		// not saved
};
