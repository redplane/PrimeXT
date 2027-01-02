/*
glock18.cpp - Tactical Force P14m: the Glock 18 weapon context (CS 1.6 Glock 18, semi-automatic mode only)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "glock18.h"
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

CGlock18WeaponContext::CGlock18WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerGun( std::move( layer ), GLOCK18_CHAMBER, GLOCK18_EJECTS_SHELLS, GLOCK18_TRIGGER_MODES )
{
	m_iDefaultAmmo = GLOCK18_DEFAULT_GIVE;
	m_iId = WEAPON_GLOCK18;
	SetAccuracy( GLOCK18_MAX_ACCURACY, GLOCK18_MIN_ACCURACY, GLOCK18_ACCURACY_DROP, GLOCK18_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
	m_usFireGlock18 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "glock18" ));
}

int CGlock18WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( GLOCK18_AMMO );

	p->pszName = CLASSNAME_STR( GLOCK18_CLASSNAME );
	p->pszAmmo1 = GLOCK18_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = GLOCK18_MAX_CLIP;
	p->iSlot = 1;		// Secondary slot, key 2 (the USP is position 0, the Colt Python 1)
	p->iPosition = 2;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = GLOCK18_WEIGHT;
	return 1;
}

const char *CGlock18WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( GLOCK18_CODE, "dryfire" );	// the CS pistol dry-fire click, [RGD] weapons.cpp:1650
}

bool CGlock18WeaponContext::Deploy()
{
	// P15q: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	// (GLOCK18_DEPLOY_DELAY, the CS 0.75 s [RGD] weapons.cpp:1509, is the fallback when the model cannot be read)
	return DefaultDeploy( TF_WEAPON_MODEL( GLOCK18_CODE, "v" ), GLOCK18_P_MODEL, tf_weapon_anim::kFromSet, GLOCK18_HOLD_EXT );
}

void CGlock18WeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press, next attack +0.2 s ([RGD] wpn_glock18.cpp GlockFire: PlayEmptySound)
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( GLOCK18_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
	SetClip( Clip() - 1 );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d\n", Clip() );
#endif

	// P15q: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread();
	// distance 8192, one hit (no wall penetration). [RGD] wpn_glock18.cpp FireBullets3( ..., 8192, 1, ... )
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, GLOCK18_DISTANCE, flSpread, BULLET_PLAYER_9MM_GLOCK18, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( GLOCK18_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireGlock18;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// no view punch: [RGD] wpn_glock18.cpp only makes a dummy KickBack call (design D4)
	// P15q: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 2.0 s
}

float CGlock18WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawInitial: case Role::DrawEmpty:
		return GLOCK18_DEPLOY_DELAY;
	case Role::Shoot:
		return GLOCK18_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return GLOCK18_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return GLOCK18_RELOAD_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CGlock18WeaponContext::Reload()
{
	// DefaultReload refuses when the magazine is full or there is no reserve
	DefaultReload( GLOCK18_MAX_CLIP, tf_weapon_anim::kFromSet, GLOCK18_RELOAD_TIME );	// P15q: reload / reload_empty, the time is the animation's length
}

void CGlock18WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15q: idle, or idle_empty while empty
}
