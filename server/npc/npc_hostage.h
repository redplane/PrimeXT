/*
npc_hostage.h - Tactical Force P15cm.1: CNpcHostage, the hostage of a hostage rescue round (classname hostage_entity)
P15cm.1 is the shell: the model, 100 HP, damage from every kind (no team check), the death (the shared NPC corpse that settles on the floor), the rescue (a hostage that follows a
leader and enters a rescue zone is removed and counts for the round) and the put-back at every round start (tf_hostage_server). No behaviour yet: the hostage stands still;
P15cm.2 and P15cm.3 give it its characteristic, its voice and its following.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "npc/npc_base.h"
#include "tf_hostage_rules.h"

class CNpcHostage : public CNpcBase
{
	DECLARE_CLASS( CNpcHostage, CNpcBase );
public:
	void Spawn( void ) override;
	void Precache( void ) override;
	void KeyValue( KeyValueData *pkvd ) override;			// "trait" (coward / neutral / brave / random); "skin", "body" and "model" are the engine's own fields
	int Classify( void ) override { return CLASS_NONE; }		// nothing fights it by class
	int IRelationship( CBaseEntity *pTarget ) override { return R_NO; }	// it fights nobody
	BOOL TF_MonsterAllowed( void ) override { return TRUE; }	// a hostage is part of the map, whatever the tf_npc setting says
	void SetYawSpeed( void ) override { pev->yaw_speed = 120; }
	Schedule_t *GetSchedule( void ) override;			// stands still while alive
	void Killed( entvars_t *pevAttacker, int iGib ) override;	// every damage kills it the same; then the mode learns it
	void MonsterThink( void ) override;				// the rescue check every 0.1 s while it follows a leader

	void SetLeader( CBaseEntity *leader );				// P15cm.3 sets it when a player calls the hostage; the test commands set it too
	CBaseEntity *Leader( void ) { return m_hLeader; }
	bool Rescued( void ) const { return m_bRescued != 0; }
	bool Dying( void ) const { return m_bDying != 0; }		// Killed ran: dead for the round count at once (pev->deadflag follows in a later frame)
	tf_hostage_rules::Trait TraitOf( void ) const { return m_trait; }

	DECLARE_DATADESC();

protected:
	bool CanFight( void ) const override { return false; }
	bool CanHitFromHere( void ) override { return false; }
	Schedule_t *CombatSchedule( CBaseEntity *pEnemy ) override;	// never in combat: the idle stand

private:
	void Rescue( void );
	EHANDLE m_hLeader;
	int m_bRescued = 0;
	int m_bDying = 0;
	tf_hostage_rules::Trait m_trait = tf_hostage_rules::Trait::Neutral;
	char m_traitText[12] = {};					// the mapper's "trait" key as written, kept for the round records
	float m_flTfNextRescueCheck = 0.0f;
	const char *m_szModelInUse = "";				// the model Precache chose (not saved: a map load runs Spawn again)
#ifdef TF_DEV_TESTS
public:
	void DevFollow( CBaseEntity *leader ) { m_hLeader = leader; m_bDevFollow = 1; }
private:
	int m_bDevFollow = 0;						// tf_dev_hostage_follow: walk straight at the leader (removed in P15cm.3 when the real following exists)
#endif
};
