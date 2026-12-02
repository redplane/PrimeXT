/*
hk_usp.cpp - Tactical Force P11c: the HK USP weapon context (CS 1.6 unsilenced USP behaviour)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hk_usp.h"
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

CHKUSPWeaponContext::CHKUSPWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), HKUSP_CHAMBER, HKUSP_EJECTS_SHELLS, HKUSP_TRIGGER_MODES )
{
	m_iDefaultAmmo = HKUSP_DEFAULT_GIVE;
	m_iId = WEAPON_HKUSP;
	m_usFireHKUSP = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "hkusp" ));
}

int CHKUSPWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( HKUSP_AMMO );

	p->pszName = CLASSNAME_STR( HKUSP_CLASSNAME );
	p->pszAmmo1 = HKUSP_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = HKUSP_MAX_CLIP;
	p->iSlot = 1;		// Secondary slot, key 2. [RGD] wpn_usp.cpp iSlot 1 (iPosition is 4 there; 0 here, the only weapon of the slot)
	p->iPosition = 0;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = HKUSP_WEIGHT;
	return 1;
}

const char *CHKUSPWeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( HKUSP_CODE, "dryfire" );	// the CS pistol dry-fire click, [RGD] weapons.cpp:1650
}

bool CHKUSPWeaponContext::Deploy()
{
	if( !DefaultDeploy( TF_WEAPON_MODEL( HKUSP_CODE, "v" ), HKUSP_P_MODEL, HKUSP_DRAW, HKUSP_HOLD_EXT ))
		return false;

	// CS DefaultDeploy: next attack +0.75 s, idle +1.5 s. [RGD] weapons.cpp:1509-1510 (HL's base uses 0.5 and 1.0)
	m_pLayer->SetPlayerNextAttackTime( m_pLayer->GetWeaponTimeBase( UsePredicting()) + HKUSP_DEPLOY_DELAY );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 1.5f;
	return true;
}

void CHKUSPWeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press. [RGD] wpn_usp.cpp USPFire: PlayEmptySound(), next attack +0.2 s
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

	// shoot1..3 at random, the last round plays its own animation (the CS client event, [CSC] event_usp.cpp)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	int anim = LastShotAnim();	// P14i: the shared rule, the last round plays the model's last-shot sequence
	if( !PlaysLastShotAnim())
		anim = HKUSP_SHOOT1 + m_pLayer->GetRandomInt( seed, 0, 2 );
	SendShootAnim( anim );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_usp.cpp USPFire
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread( tf_accuracy::FireMode::Primary );
	// distance 4096, one hit (no wall penetration). [RGD] wpn_usp.cpp USPFire FireBullets3( ..., 4096, 1, ... )
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, 4096, flSpread, BULLET_PLAYER_45ACP, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( HKUSP_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireHKUSP;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_pLayer->AddPlayerPunchangle( -2.0f, 0.0f, 0.0f );	// [RGD] wpn_usp.cpp: punchangle.x -= 2

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 2.0f;	// [RGD] wpn_usp.cpp
}

float CHKUSPWeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	if( iAnim == HKUSP_SHOOT_EMPTY )
		return HKUSP_SHOOT_EMPTY_ANIM_TIME;
	if( iAnim >= HKUSP_SHOOT1 && iAnim <= HKUSP_SHOOT3 )
		return HKUSP_SHOOT_ANIM_TIME;
	return 0.0f;
}

void CHKUSPWeaponContext::Reload()
{
	// DefaultReload refuses when the magazine is full or there is no reserve. [RGD] wpn_usp.cpp Reload
	DefaultReload( HKUSP_MAX_CLIP, HKUSP_RELOAD, HKUSP_RELOAD_TIME );
}

void CHKUSPWeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( HoldsLastShotPose())	// P14i: the last-shot pose stays until reload or switch
		return;

	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	if( m_iClip != 0 )
	{
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 60.0f;	// [RGD] wpn_usp.cpp WeaponIdle
		SendWeaponAnim( HKUSP_IDLE );
	}
}
