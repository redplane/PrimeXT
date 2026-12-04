/*
npc_zombie.h - Tactical Force P14r: CBaseNpcPlayerZombie, the zombie (classname npc_zombie)
A player-model NPC (zombie.mdl) that fights with bare hands: a primary attack (15 HP, reach 48 u, every 0.4 s) and a secondary attack (65 HP, reach 32 u, every 1.1 s),
flat damage, no weapon ever. It runs and walks at the player speeds (tf_speed: 118 / 55 u/s, real life since 2026-12-05; was 250 / 120), finds players along the waypoints and attacks every living player and every non-zombie NPC that is not
on its team. Zombies never attack zombies, whatever their team. Missions: idle, hunt (the default) and patrol (the Defend mission around its spawn).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "npc/npc_player.h"
#include "npc/tf_npc_melee.h"

enum
{
	SCHED_TF_MELEE = LAST_TF_NPC_SCHEDULE,		// stop and face the enemy in reach; the strikes come from the think
	LAST_TF_ZOMBIE_SCHEDULE
};

enum
{
	TASK_TF_MELEE_HOLD = LAST_TF_NPC_TASK,		// turn to the enemy; ends when it leaves 40 u, is occluded or dies, or after 1 s
	LAST_TF_ZOMBIE_TASK
};

class CBaseNpcPlayerZombie : public CBaseNpcPlayer
{
	DECLARE_CLASS( CBaseNpcPlayerZombie, CBaseNpcPlayer );
public:
	void Precache( void ) override;
	void KeyValue( KeyValueData *pkvd ) override;			// "patrol_radius"; else CBaseNpcPlayer
	int Classify( void ) override { return CLASS_ALIEN_MONSTER; }
	BOOL CheckMeleeAttack1( float flDot, float flDist ) override;	// within kStandDist and in front: bits_COND_CAN_MELEE_ATTACK1 (the chase ends)
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType ) override;
	void PainSound( void ) override;
	void DeathSound( void ) override;
	void IdleSound( void ) override;
	void AlertSound( void ) override;
	Schedule_t *GetScheduleOfType( int Type ) override;
	void StartTask( Task_t *pTask ) override;
	void RunTask( Task_t *pTask ) override;
	void Move( float flInterval ) override;
	BOOL BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget ) override;	// no waypoint route but the seen target is in a clear straight line: walk straight at it				// close in on a seen target near by straight (the route ends inside its body and the stock walk refuses it)

	bool TryStrike( void );						// the melee decision; true when it struck
	float NextPrimary( void ) const { return m_flTfNextPrimary; }

	DECLARE_DATADESC();
	CUSTOM_SCHEDULES;

protected:
	bool CanFight( void ) const override;
	bool CanHitFromHere( void ) override;
	Schedule_t *CombatSchedule( CBaseEntity *pEnemy ) override;
	Schedule_t *FlinchSchedule( void ) override { return nullptr; }	// the model's flinch sequences have no activity (D12)
	bool FacesUnreachable( void ) const override { return true; }
	float BreakDps( void ) const override { return tf_npc_melee::kPrimary.damage / tf_npc_melee::kPrimary.interval; }
	float BreakReach( void ) const override { return 40.0f; }
	void BreakAttackStep( CBaseEntity *target, float now ) override;
	void ChaseRefresh( void ) override;
	const tf_npc_mission::NameTable &MissionNames( void ) const override { return tf_npc_mission::ZombieNames(); }
	void TypeThink( float dt ) override;				// the base think, the reaction time, the alert sound, then TryStrike

	void SpawnExtras( void ) override { m_afCapability |= bits_CAP_MELEE_ATTACK1; }
	float EnemyReach( CBaseEntity *pEnemy );			// eye to the enemy's box
	void Strike( CBaseEntity *target, tf_npc_melee::Attack a, bool wall );
	bool CloseInTarget( Vector &feet );				// the seen enemy is near, level and nothing solid between: its feet
	bool FreeSlotAround( const Vector &enemyFeet, Vector &out );
	bool LivingBodyAt( const Vector &spot );	// the nearest free spot beside the target (12 around it) when another body blocks the straight walk

	float m_flTfNextPrimary = 0.0f;
	float m_flTfNextSecondary = 0.0f;
	float m_flTfReactUntil = 0.0f;
	// not saved
	float m_flTfMeleeUntil = 0.0f;
	float m_flTfChaseRefreshAt = 0.0f;
	float m_flTfBreakStepAt = 0.0f;
	EHANDLE m_hTfAlertEnemy;
	Vector m_vecTfSlot;
	float m_flTfSlotAt = 0.0f;
	int m_bTfHasSlot = 0;
	int m_bTfDirect = 0;					// walking straight at the target (no waypoint route)
	float m_flTfDirectCheckAt = 0.0f;
	Vector m_vecTfDirectFrom;
	bool StraightLineTo( const Vector &feet, float maxDist );		// level (40 u), within maxDist, a clear crouched-hull line
};
