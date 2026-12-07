/*
tf_player_grenade.h - Tactical Force P15ac: the thrown player grenade (CPlayerGrenade : CGrenade)
Flies at real gravity (386 u/s^2), spins, bounces by tf_grenade::PreClipVelocity + the engine clip, explodes after the type's fuse (counted from the release)
with the type's own radius and damage (linear falloff, walls block, no gib). The held weapon is CM61 (weapons/weapon_m61.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "ggrenade.h"
#include "weapons/tf_grenade.h"

class CBasePlayer;

class CPlayerGrenade : public CGrenade
{
	DECLARE_CLASS( CPlayerGrenade, CGrenade );
public:
	// creates a live grenade of type def at origin with velocity; the fuse (fuseLeft s) starts now. owner may be dead / null.
	static CPlayerGrenade *Throw( CBasePlayer *owner, const tf_grenade::Def &def, const Vector &origin, const Vector &velocity, float fuseLeft, const char *why );

	void Spawn( void ) override;
	void GrenadeTouch( CBaseEntity *pOther );
	void GrenadeThink( void );
	void Explode( TraceResult *pTrace, int bitsDamageType ) override;
	void BounceSound( void ) override;
	DECLARE_DATADESC();

	int m_iWeaponId = 0;
	Vector m_vecReleaseOrigin;
	float m_flNextBounceSound = 0.0f;
	int m_iBounces = 0;
	float m_flFuse = 0.0f;
	bool m_fRestLogged = false;
};

// the held grenade's server side (called from CGrenadeWeaponContext)
void TF_ThrowPlayerGrenade( CBasePlayer *pl, const tf_grenade::Def &def, float fuseLeft, const char *why );	// the throw from the eye along the view
void TF_ReleaseDeadPlayerGrenade( CBasePlayer *pl, const tf_grenade::Def &def, float fuseLeft );		// the pin-out grenade of a dying player falls at the body
void TF_RetireGrenadeWeapon( CBasePlayer *pl, CBasePlayerWeapon *weapon, bool selectPending );		// the last grenade is gone: the weapon leaves the player
bool TF_ReleaseLiveGrenade( CBasePlayer *pl, const char *why );						// the active grenade with the pin out is released live (death)
int TF_LiveGrenadeCount( void );
#ifdef TF_DEV_TESTS
int TF_LastShakeWire( int playerIndex );								// test build: the amplitude (wire value, 4.12 fixed) last sent to that player (1-based); 0 = none since TF_ClearShakeLog
void TF_ClearShakeLog( void );
#endif
#ifdef TF_DEV_TESTS
void TF_RecordFlashSent( int playerIndex, int afterimageByte, int tinnitusByte );				// test build: what TFFlash last carried to that player (1-based); -1 = none since TF_ClearFlashLog
bool TF_LastFlashSent( int playerIndex, int *afterimageByte, int *tinnitusByte );
void TF_ClearFlashLog( void );
#endif
void TF_GrenadeShake( const Vector &center, const tf_grenade::Def &def );				// every live player in range gets its own distance-scaled screen shake										// test build: live CPlayerGrenade entities
