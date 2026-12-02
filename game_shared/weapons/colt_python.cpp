/*
colt_python.cpp - Tactical Force P11i: the Colt Python weapon context (CS 1.6 Desert Eagle handling, six rounds)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "colt_python.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_semiauto.h"
#include <utility>

#ifdef CLIENT_DLL
#else
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#endif

CColtPythonWeaponContext::CColtPythonWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), COLTPYTHON_CHAMBER, COLTPYTHON_EJECTS_SHELLS, COLTPYTHON_TRIGGER_MODES )
{
	m_iDefaultAmmo = COLTPYTHON_DEFAULT_GIVE;
	m_iId = WEAPON_COLTPYTHON;
	m_usFireColtPython = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "coltpython" ));
}

int CColtPythonWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( COLTPYTHON_AMMO );

	p->pszName = CLASSNAME_STR( COLTPYTHON_CLASSNAME );
	p->pszAmmo1 = COLTPYTHON_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = COLTPYTHON_MAX_CLIP;
	p->iSlot = 1;		// Secondary slot, key 2. [RGD] wpn_deagle.cpp iSlot 1; iPosition 1 here (the USP is 0). The P11d slot rule allows only one of the two
	p->iPosition = 1;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = COLTPYTHON_WEIGHT;
	return 1;
}

const char *CColtPythonWeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( COLTPYTHON_CODE, "dryfire" );	// the CS pistol dry-fire click, [RGD] weapons.cpp:1650
}

bool CColtPythonWeaponContext::Deploy()
{
	if( !DefaultDeploy( TF_WEAPON_MODEL( COLTPYTHON_CODE, "v" ), COLTPYTHON_P_MODEL, COLTPYTHON_DRAW, COLTPYTHON_HOLD_EXT ))
		return false;

	// CS DefaultDeploy: next attack +0.75 s, idle +1.5 s. [RGD] weapons.cpp:1509-1510 (HL's base uses 0.5 and 1.0)
	m_pLayer->SetPlayerNextAttackTime( m_pLayer->GetWeaponTimeBase( UsePredicting()) + COLTPYTHON_DEPLOY_DELAY );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 1.5f;
	return true;
}

void CColtPythonWeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press. [RGD] wpn_deagle.cpp DeagleFire: PlayEmptySound(), next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( 0.2f );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d\n", m_iClip );
#endif

	// shoot1 or shoot2 at random, the last round plays its own animation (the CS client event, [CSC] event_deagle.cpp)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	int anim = LastShotAnim();	// P14i: the shared rule, the last round plays the model's last-shot sequence
	if( !PlaysLastShotAnim())
		anim = COLTPYTHON_SHOOT1 + m_pLayer->GetRandomInt( seed, 0, 1 );
	SendShootAnim( anim );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_deagle.cpp DeagleFire
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread( tf_accuracy::FireMode::Primary );	// Pistol profile: 0.00873 at rest, widens per shot, recovers in 1 s (P11m)
	// distance 4096, one hit (no wall penetration). [RGD] wpn_deagle.cpp DeagleFire FireBullets3( ..., 4096, 1, ... )
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, 4096, flSpread, BULLET_PLAYER_357MAG, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( COLTPYTHON_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireColtPython;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_pLayer->AddPlayerPunchangle( COLTPYTHON_PUNCH_X, 0.0f, 0.0f );	// HL weapon_357: punchangle.x -= 10 (shared by the server and the client prediction)

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 2.0f;	// [RGD] wpn_deagle.cpp
}

float CColtPythonWeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	if( iAnim == COLTPYTHON_SHOOT_EMPTY )
		return COLTPYTHON_SHOOT_EMPTY_ANIM_TIME;
	if( iAnim == COLTPYTHON_SHOOT1 || iAnim == COLTPYTHON_SHOOT2 )
		return COLTPYTHON_SHOOT_ANIM_TIME;
	return 0.0f;
}

void CColtPythonWeaponContext::Reload()
{
	// DefaultReload refuses when the magazine is full or there is no reserve. [RGD] wpn_deagle.cpp Reload
	DefaultReload( COLTPYTHON_MAX_CLIP, COLTPYTHON_RELOAD, COLTPYTHON_RELOAD_TIME );
}

void CColtPythonWeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( HoldsLastShotPose())	// P14i: the last-shot pose stays until reload or switch
		return;

	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	if( m_iClip != 0 )
	{
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 60.0f;	// [RGD] wpn_deagle.cpp WeaponIdle
		SendWeaponAnim( COLTPYTHON_IDLE1 );
	}
}
