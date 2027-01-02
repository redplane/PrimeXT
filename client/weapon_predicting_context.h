/*
weapon_predicting_context.h - part of client-side weapons predicting implementation
Copyright (C) 2025 SNMetamorph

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
#include "vector.h"
#include "mathlib.h"
#include "usercmd.h"
#include "entity_state.h"
#include "weapon_context.h"
#include <stdint.h>
#include <memory>
#include <unordered_map>

// Tactical Force P10a: client accuracy sample for the tester readout and the P10b crosshair.
struct LocalAccuracySample
{
	bool valid;			// false: no weapon / dead / no data yet
	int weaponId;
	const tf_accuracy::WeaponAccuracy *acc;	// P15dg.2: the weapon's table row; nullptr for non-bullet weapons (P10b: movement-only crosshair)
	tf_accuracy::Optic optic;		// the mounted optic's bonus (applies while accZoomed)
	bool accZoomed;			// the gun has a scope and the FOV is zoomed: the optic's bonus applies
	tf_accuracy::AccuracyState accState;	// as of sampleTime
	tf_accuracy::Movement movement;
	bool secondaryHeld;		// IN_ATTACK2 in the last command -> show the secondary mode
	bool zoomed;			// P11o: the scope is shown (the crosshair is hidden)
	bool predicted;			// true = cl_lw prediction, false = TFAccuracy message fallback
	double sampleTime;		// gEngfuncs.GetClientTime() of the last runfuncs command (or message)
	float lastShotSpread;		// spread of the last counted local shot (0 = none yet)
	int triggerMode;		// P12o-B: the firing mode flag (tf_trigger) of the weapon; 0 = unknown
	unsigned shotCounter;		// counted local shots of this weapon (predicted samples only; P10b shot detection)
};

void TF_NoteServerPendingSwitch( int id );	// P15p: from HUD_TxferLocalOverrides (clientdata vuser3.x)
int TF_PendingWeaponSwitch( void );	// P15p: the weapon id the player is switching to during a holster (0 = none), for the HUD slot keys
bool GetLocalAccuracySample( LocalAccuracySample &out );
float LocalNextSpread( const LocalAccuracySample &s, double now );	// ages the state by (now - sampleTime), then NextSpread
void TF_NoteViewMovement( const float *simvel, int onground );	// from V_CalcRefdef, used by the cl_lw 0 fallback
bool TF_GetViewVelocity( Vector &out );	// P11o: the last view velocity noted by TF_NoteViewMovement (false = none yet)
bool TF_GetViewMovement( tf_accuracy::Movement &out );	// P11o: this frame movement for the scope blur, independent of cl_lw (false = no fresh sample)
int TF_MsgFunc_TFAccuracy( const char *pszName, int iSize, void *pbuf );
bool TF_GetPredictedTriggerMode( int weaponId, int &mode, int &mask );	// P12o: the predicted firing mode of the active weapon (false = none fresh, use the TFTrigger message)

class CWeaponPredictingContext
{
public:
	struct PlayerState
	{
		int32_t buttons;
		int32_t buttonsPressed;
		int32_t buttonsReleased;
		int32_t flags;
		int32_t deadflag;
		int32_t waterlevel;
		int32_t weaponanim;
		int32_t activeWeaponanim;
		int32_t viewmodel;
		int32_t pendingSwitch;		// P15p: the weapon id being switched to during a holster, 0 = none (clientdata_t.vuser3.x)
		Vector punchAngle;
		Vector viewAngles;
		Vector viewOffset;
		Vector origin;
		Vector velocity;
		float maxSpeed;
		float fov;
		float nextAttack;
		std::unordered_map<uint32_t, int32_t> ammo;
		tf_empty_weapon::Policy emptyPolicy = tf_empty_weapon::kPlayerPolicy;	// P15k: never set by the prediction code, the local player is a human

		// state unrelated to player, but required anyway
		double time;
		bool runfuncs;
		uint32_t randomSeed;

		// variables that are used for tracking of changes between frames
		struct {
			float health;
			int32_t buttons;
		} cached;
	};

	CWeaponPredictingContext();
	void PostThink(local_state_t *from, local_state_t *to, usercmd_t *cmd, bool runfuncs, double time, uint32_t randomSeed);

private:
	void ReadPlayerState(const local_state_t *from, const local_state_t *to, usercmd_t *cmd);
	void WritePlayerState(local_state_t *to);
	void UpdatePlayerTimers(const usercmd_t *cmd);
	void UpdateWeaponTimers(CBaseWeaponContext *weapon, const usercmd_t *cmd);
	void ReadWeaponsState(const local_state_t *from);
	void WriteWeaponsState(local_state_t *to, const usercmd_t *cmd);
	void ReadWeaponSpecificData(CBaseWeaponContext *weapon, const local_state_t *from);
	void WriteWeaponSpecificData(CBaseWeaponContext *weapon, local_state_t *to);
	void HandlePlayerSpawnDeath(local_state_t *to, CBaseWeaponContext *weapon);
	void HandleWeaponSwitch(const local_state_t *from, local_state_t *to, const usercmd_t *cmd, CBaseWeaponContext *weapon);
	bool CompletePendingSwitch(const local_state_t *from, local_state_t *to, CBaseWeaponContext *&weapon);	// P15p: the holster wait is over (as CBasePlayer::TF_CompletePendingSwitch)
	void CaptureAccuracySample(const local_state_t *to, const usercmd_t *cmd, bool playerAlive);
	CBaseWeaponContext* GetWeaponContext(uint32_t weaponID);

	PlayerState m_playerState;
	std::unordered_map<uint32_t, std::unique_ptr<CBaseWeaponContext>> m_weaponsState;
};
