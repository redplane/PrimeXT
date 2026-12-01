/*
npc_base.h - Tactical Force P14c: CNpcBase, the common base of every Tactical Force NPC (server)
A team (an integer, -1 = no team; P14d: the team decides who fights whom, see tf_npc_team) and a max-health property. The anti-wallhack never culls
an NPC: this class does not override TF_OcclusionClass (it stays 0, always sent; P14c Q12).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "npc/tf_npc_mission.h"

constexpr int TF_NPC_NO_TEAM = -1;

class CNpcBase : public CBaseMonster
{
	DECLARE_CLASS( CNpcBase, CBaseMonster );
public:
	int Team( void ) const { return m_iTfTeam; }			// -1 = no team
	void SetTeam( int team ) { m_iTfTeam = team < TF_NPC_NO_TEAM ? TF_NPC_NO_TEAM : team; m_bTfTeamSet = 1; }
	bool TeamWasSet( void ) const { return m_bTfTeamSet != 0; }		// a map keyvalue or the spawner chose it (-1 included): the type row default does not replace it
	float MaxHealth( void ) const { return pev->max_health; }
	void SetMaxHealth( float value );				// > 0; the current health never exceeds it
	void KeyValue( KeyValueData *pkvd ) override;			// "team", "max_health"; else CBaseMonster
	int IRelationship( CBaseEntity *pTarget ) override;		// P14d: tf_npc_team::Relationship for players and NPCs, the Half-Life table for the rest
	static int TeamOf( CBaseEntity *pEntity );			// the NPC team of an entity: an NPC's team, -1 for a player (P14d Q15: the one place a later player-team task changes)
	BOOL TF_MonsterAllowed( void ) override;				// the tf_npc server setting, not mp_allowmonsters (TakeHealth is capped at max_health by CBaseMonster)

	// P14f: the mission, a bit mask (tf_npc_mission: Hunt, Patrol, Defend) that decides the goal with no enemy and how far combat may take the NPC.
	// Set by a map keyvalue or the spawner, else the type row default (the TeamWasSet pattern). Unknown bits are kept and ignored by the rules.
	tf_npc_mission::MissionMask Mission( void ) const { return m_iTfMission; }
	void SetMission( tf_npc_mission::MissionMask m ) { m_iTfMission = m; m_bTfMissionSet = 1; }
	bool MissionWasSet( void ) const { return m_bTfMissionSet != 0; }
	float DefendRadius( void ) const { return m_flTfDefendRadius; }		// < 0 until Spawn takes the tf_npc_defend_radius setting
	void SetDefendRadius( float r ) { m_flTfDefendRadius = tf_npc_mission::ClampRadius( r ); }
	float HuntAfter( void ) const { return m_flTfHuntAfter; }			// < 0 until Spawn takes the tf_npc_hunt_after setting
	void SetHuntAfter( float s ) { m_flTfHuntAfter = tf_npc_mission::ClampHuntAfter( s ); }
	const Vector &Anchor( void ) const { return m_vecTfAnchor; }			// the floor point the defend area is centred on (the spawn point by default)
	void SetAnchor( const Vector &floorPoint ) { m_vecTfAnchor = floorPoint; m_bTfAnchorSet = 1; }
	bool AnchorWasSet( void ) const { return m_bTfAnchorSet != 0; }
	void NoteContact( void ) { m_flTfLastContact = gpGlobals->time; }		// an enemy seen, damage taken or dealt
	float SinceContact( void ) const { return gpGlobals->time - m_flTfLastContact; }
	float LastContact( void ) const { return m_flTfLastContact; }

	// P14h: the corpse is removed tf_npc_corpse_time seconds after the death animation ends (tf_npc_corpse)
	void Killed( entvars_t *pevAttacker, int iGib ) override;
	void RunTask( Task_t *pTask ) override;
	void MonsterThink( void ) override;
	Activity GetDeathActivity( void ) override;		// P14o: a test build can force the death sequence (tf_npc_force_death)
	void CorpseThink( void );
	bool CorpseArmed( void ) const { return m_iTfCorpse == 2 && m_flTfCorpseRemoveAt > 0.0f; }

	DECLARE_DATADESC();

protected:
	void ArmCorpseTimer( float animEndTime );
	void SettleCorpse( bool instant, float dt );	// P14o: lower (or raise) a dead body onto the floor under it; instant = the final settle at the end of the death animation
	float BodyRestClearance( void );			// P14o: lowest body point above the floor under its own position (0 = touching)

	int m_iTfTeam = TF_NPC_NO_TEAM;
	int m_bTfTeamSet = 0;

	// P14f mission
	uint32_t m_iTfMission = tf_npc_mission::kPatrol;	// saved as a 32 bit integer
	int m_bTfMissionSet = 0;
	float m_flTfDefendRadius = -1.0f;
	float m_flTfHuntAfter = -1.0f;
	float m_flTfLastContact = 0.0f;
	Vector m_vecTfAnchor;
	int m_bTfAnchorSet = 0;

	// P14h corpse: 0 = alive or gibbed, 1 = dead, waiting for the end of the death animation (failsafe pending), 2 = decided (a removal time, or kept).
	// Plain states, because FIELD_TIME values are shifted on a load and so cannot hold a 0 or -1 marker.
	int m_iTfCorpse = 0;
	int m_bTfSettled = 0;			// P14o: the final settle ran
	float m_flTfFallSpeed = 0.0f;
	float m_flTfLastDeadThink = 0.0f;
	float m_flTfCorpseFailsafeAt = 0.0f;	// FIELD_TIME, valid in state 1
	float m_flTfCorpseStart = 0.0f;	// FIELD_TIME, the end of the death animation (state 2)
	float m_flTfCorpseRemoveAt = 0.0f;	// FIELD_TIME, the removal time (state 2; 0 when the corpse is kept)
};
