/*
tf_planted_c4.h - Tactical Force P15e: the planted bomb (design 3.3 and 3.4)
Beeps faster and faster, blinks, explodes at the blow time unless a Special Force player defuses it (Use held for 10 s). Position-carrying output (the entity,
TFBombSnd, the blink) obeys the team visibility rule of design 3.9 (server/tf_bomb_vis.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "tf_bomb_rules.h"
#include "tf_occlusion.h"

class CPlantedC4 : public CBaseEntity
{
	DECLARE_CLASS( CPlantedC4, CBaseEntity );
	DECLARE_DATADESC();
public:
	enum State { Armed = 0, Defused = 1, Exploded = 2 };

	// plants a bomb at `origin` (the planter's feet), yaw = planter yaw - 90; planter may be null (the dev command); site may be null. Returns null when the entity cannot be created.
	static CPlantedC4 *Plant( CBasePlayer *planter, CBaseEntity *site, const Vector &origin, float planterYaw );

	void Spawn( void ) override;
	void Precache( void ) override;
	void C4Think( void );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value ) override;
	int ObjectCaps( void ) override { return ( CBaseEntity::ObjectCaps() & ~FCAP_ACROSS_TRANSITION ) | FCAP_CONTINUOUS_USE; }
	int TF_OcclusionClass( void ) override { return TF_OCCLUSION_ITEM; }	// P13q: culled by line of sight, after the 3.9 team rule
	int TF_BombKind( void ) override { return 2; }

	bool IsArmed( void ) const { return m_state == Armed; }
	int GetState( void ) const { return m_state; }
	bool DefuseActive( void ) const { return m_defuse.active; }
	int DefuserIndex( void ) const { return m_defuse.active ? m_defuse.defuser : 0; }
	float SecondsLeft( void ) const;
	int TimerSeconds( void ) const { return m_iTimer; }
	float PlantTime( void ) const { return m_flPlantTime; }
	void ForceDetonateNow( void );	// test build: blow now
	void DevDefuseNow( void ) { FinishDefuse(); }	// P15cl.1 (test build): the real defuse end (the rules event, the mission result) with no defuser

private:
	void ReleaseDefuser( const char *why );
	void Explode( void );
	void BlastDamage( const Vector &center, entvars_t *pevAttacker );
	void FinishDefuse( void );
	void Blink( void );
	CBasePlayer *Defuser( void );

	int m_state;
	int m_iTimer;			// seconds, as read from mp_c4timer at the plant
	float m_flPlantTime;
	float m_flC4Blow;
	float m_flNextBeep;
	float m_flNextBlink;
	float m_flRemoveAt;
	float m_flBombDamage;		// the map's bombradius key (500 default): the damage at the centre
	Vector m_vecPlantOrigin;
	EHANDLE m_hPlanter;
	EHANDLE m_hSite;
	tf_bomb_rules::DefuseState m_defuse;	// not saved: bomb defuse is multiplayer only
};
