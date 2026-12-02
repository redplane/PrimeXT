/*
glock17.cpp - Tactical Force P14m: the Glock 17 weapon context (CS 1.6 Glock 18, semi-automatic mode only)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "glock17.h"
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

CGlock17WeaponContext::CGlock17WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), GLOCK17_CHAMBER, GLOCK17_EJECTS_SHELLS, GLOCK17_TRIGGER_MODES )
{
	m_iDefaultAmmo = GLOCK17_DEFAULT_GIVE;
	m_iId = WEAPON_GLOCK17;
	m_usFireGlock17 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "glock17" ));
	// sustained-fire accuracy: the defaults (1 %, 70 %, 1.5 s); a pistol is not a sniper, so no SetSustainedAccuracy call
}

int CGlock17WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( GLOCK17_AMMO );

	p->pszName = CLASSNAME_STR( GLOCK17_CLASSNAME );
	p->pszAmmo1 = GLOCK17_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = GLOCK17_MAX_CLIP;
	p->iSlot = 1;		// Secondary slot, key 2 (the USP is position 0, the Colt Python 1)
	p->iPosition = 2;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = GLOCK17_WEIGHT;
	return 1;
}

const char *CGlock17WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( GLOCK17_CODE, "dryfire" );	// the CS pistol dry-fire click, [RGD] weapons.cpp:1650
}

bool CGlock17WeaponContext::Deploy()
{
	if( !DefaultDeploy( TF_WEAPON_MODEL( GLOCK17_CODE, "v" ), GLOCK17_P_MODEL, GLOCK17_DRAW, GLOCK17_HOLD_EXT ))
		return false;

	// CS DefaultDeploy: next attack +0.75 s, idle +1.5 s. [RGD] weapons.cpp:1509-1510
	m_pLayer->SetPlayerNextAttackTime( m_pLayer->GetWeaponTimeBase( UsePredicting()) + GLOCK17_DEPLOY_DELAY );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 1.5f;
	return true;
}

void CGlock17WeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press, next attack +0.2 s ([RGD] wpn_glock18.cpp GlockFire: PlayEmptySound)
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

	// Fire1 is the model's only single-shot sequence; the last round plays Fire_Empty (P14i, the slide stays back)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	int anim = LastShotAnim();	// P14i: the shared rule
	if( !PlaysLastShotAnim())
		anim = GLOCK17_FIRE1;
	SendShootAnim( anim );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread( tf_accuracy::FireMode::Primary );
	// distance 8192, one hit (no wall penetration). [RGD] wpn_glock18.cpp FireBullets3( ..., 8192, 1, ... )
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, GLOCK17_DISTANCE, flSpread, BULLET_PLAYER_9MM_GLOCK17, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( GLOCK17_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireGlock17;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// no view punch: [RGD] wpn_glock18.cpp only makes a dummy KickBack call (design D4)

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 2.0f;
}

float CGlock17WeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	if( iAnim == GLOCK17_FIRE_EMPTY )
		return GLOCK17_SHOOT_EMPTY_ANIM_TIME;
	if( iAnim == GLOCK17_FIRE1 )
		return GLOCK17_SHOOT_ANIM_TIME;
	return 0.0f;
}

void CGlock17WeaponContext::Reload()
{
	// DefaultReload refuses when the magazine is full or there is no reserve
	DefaultReload( GLOCK17_MAX_CLIP, GLOCK17_RELOAD, GLOCK17_RELOAD_TIME );
}

void CGlock17WeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( HoldsLastShotPose())	// P14i: the last-shot pose stays until reload or switch
		return;

	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	if( m_iClip != 0 )
	{
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 60.0f;
		SendWeaponAnim( GLOCK17_IDLE );
	}
}
