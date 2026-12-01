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

	DECLARE_DATADESC();

protected:
	int m_iTfTeam = TF_NPC_NO_TEAM;
	int m_bTfTeamSet = 0;
};
