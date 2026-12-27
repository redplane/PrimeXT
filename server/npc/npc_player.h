/*
npc_player.h - Tactical Force P14r: CBaseNpcPlayer, the base of the NPCs that use a player model (server)
It derives from CNpcBase (not CNpcHuman) and is not a bot or a client: no player slot, no scoreboard entry, no frag. It is drawn and animated like a player:
the origin is the CENTRE of the player hull (-16 -16 -36 .. 16 16 36; crouched -18 .. 18), the upper body plays the player's aim / shoot / reload sequences of the
weapon class it holds (the "knife" set with none), the legs play the gait picked from the measured speed, and the aim pitch is the first blend. It walks the P14b
waypoints at player speeds; jump links and drops are flown by velocity, water is swum, a crouch link is walked ducked (the duck hull). It carries at most one weapon in
its hand (the weapon's p_ model, the server's model index) and never a back weapon. The zombie (npc_zombie) is the first type; the test build adds npc_dev_player.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "npc/npc_base.h"
#include "npc/tf_npc_player.h"
#include "npc/tf_npc_move.h"
#include "weapons/tf_player_anim.h"

class CBaseNpcPlayer : public CNpcBase
{
	DECLARE_CLASS( CBaseNpcPlayer, CNpcBase );
public:
	void Spawn( void ) override;
	void Precache( void ) override;
	void KeyValue( KeyValueData *pkvd ) override;			// "model", "health"; else CNpcBase
	void SetActivity( Activity act ) override;			// every activity but a death one only records itself: the animation step picks the sequences
	void Killed( entvars_t *pevAttacker, int iGib ) override;
	void MonsterThink( void ) override;				// the animation step runs after the Half-Life think (which may reset the sequence)
	void Move( float flInterval ) override;				// the ground speed of the current stance first
	void HandleAnimEvent( MonsterEvent_t *pEvent ) override;	// ignores 5001 / 5011 (the muzzle flash is drawn by the client)
	void SetYawSpeed( void ) override { pev->yaw_speed = 240; }

	bool GiveHandWeapon( const tf_weapon_registry::WeaponEntry *e );	// before or after Spawn; false when the row does not hold weapons
	int HandWeaponId( void ) const { return m_iTfHandWeaponId; }
	bool Ducked( void ) const { return m_bTfDucked != 0; }
	void PlayUpper( tf_npc_player::UpperAction a, float rate = 1.0f );	// the upper body plays aim / shoot / reload of the weapon class; the legs never stop
	bool SetDucked( bool duck );					// a test aid and crouch links; standing up only when the standing hull fits (false = it did not)
	void ForceDuck( bool on ) { m_bTfForceDuck = on ? 1 : 0; }	// test aid: stay ducked whatever the path says
	const char *ModelPath( void ) const { return FStringNull( m_iszTfModelUse ) ? "" : STRING( m_iszTfModelUse ); }

	DECLARE_DATADESC();

protected:
	const tf_npc_player::PlayerNpcType &Row( void ) const;
	tf_nav::AbilityMask DefaultAbilities( void ) const override;
	float WantedSpeed( bool run ) const override;
	bool ExecuteStyle( const tf_nav::Steer &s, float interval ) override;
	void TypeThink( float dt ) override;
	int Faction( void ) const override;
	void InfoGun( const char *&weapon, int &clip, int &reserve ) const override;
	virtual void ChooseModel( void );				// resolves the model keyvalue against the row model (once)
	virtual void SpawnExtras( void ) {}				// after the common spawn, before MonsterInit
	float MoveSpeed( void ) const;					// the speed of the current stance (run / walk / crouch / swim), divided by the playback rate (MoveExecute multiplies it)
	void AdvanceGaitFrame( float moved, float dt );		// pev->fuser1, the legs cycle (tf_player_anim::NextGaitFrame)
	void AnimateStep( void );					// gait, upper body, aim pitch
	const char *Ext( void ) const;					// the animation extension of the hand weapon
	int UpperSeq( tf_npc_player::UpperAction a, bool *missing = nullptr );
	void Launch( const tf_nav::Steer &s );			// a jump or a drop: the velocity, FL_ONGROUND cleared
	void WalkToward( const Vector &target, float interval );	// a waypoint walk that slides along a wall
	void AirSteer( const Vector &target );			// airborne: the horizontal velocity toward the target
	tf_npc_move::Agent MoveAgent( void );				// P15cm.3b: what tf_npc_move needs of this type
	static bool DuckThunk( CNpcBase *npc, bool duck );
	void UpdateAutoDuck( void );					// tf_npc_player::AutoDuckStep toward the current route point (hull traces 32 u ahead)
	void UpdateAutoDuckToward( const Vector &target );		// the same toward any point (the zombie closing in on its target)

	string_t m_iszTfModel = iStringNull;			// the model keyvalue
	string_t m_iszTfModelUse = iStringNull;			// the model in use
	int m_iTfHandWeaponId = 0;
	int m_bTfDucked = 0;
	int m_bTfForceDuck = 0;
	int m_bTfAutoDuck = 0;					// ducked by UpdateAutoDuck (not a crouch link)
	float m_flTfNextPain = 0.0f;
	float m_flTfNextAlert = 0.0f;
	// not saved
	tf_player_anim::Gait m_tfLastGait = tf_player_anim::Gait::Idle;
	int m_bTfAir = 0;
	int m_bTfUpperPlaying = 0;
	float m_flTfUpperEnd = 0.0f;
	Vector m_vecTfAnimLast;
	int m_bTfAnimInit = 0;
	float m_flTfAnimLastTime = 0.0f;	// the time of the last AnimateStep (a gait without linear movement advances by fps * this dt)
	int m_iTfLaunchNode = -1;
	int m_iTfLaunches = 0;
	float m_flTfLastLaunch = 0.0f;
	float m_flTfMoveFailLog = 0.0f;
	int m_bTfMissingLogged = 0;
	int m_bTfAbilityKv = 0;
	float m_flTfPanimLog = 0.0f;
	float m_flTfNoInterpAt = 0.0f;
};
