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
	CBasePlayerGun( std::move( layer ), HKUSP_CHAMBER, HKUSP_EJECTS_SHELLS, HKUSP_TRIGGER_MODES )
{
	m_iDefaultAmmo = HKUSP_DEFAULT_GIVE;
	m_iId = WEAPON_HKUSP;
	SetAccuracy( HKUSP_MAX_ACCURACY, HKUSP_MIN_ACCURACY, HKUSP_ACCURACY_DROP, HKUSP_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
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
	// P15p: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	// (HKUSP_DEPLOY_DELAY, the CS 0.75 s [RGD] weapons.cpp:1509, is the fallback when the model cannot be read)
	return DefaultDeploy( TF_WEAPON_MODEL( HKUSP_CODE, "v" ), HKUSP_P_MODEL, tf_weapon_anim::kFromSet, HKUSP_HOLD_EXT );
}

void CHKUSPWeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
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
	SetClip( Clip() - 1 );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d\n", Clip() );
#endif

	// P15p: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_usp.cpp USPFire
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread();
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
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_pLayer->AddPlayerPunchangle( -2.0f, 0.0f, 0.0f );	// [RGD] wpn_usp.cpp: punchangle.x -= 2

	// P15p: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 2.0 s [RGD] wpn_usp.cpp
}

float CHKUSPWeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawInitial: case Role::DrawEmpty:
		return HKUSP_DEPLOY_DELAY;
	case Role::Shoot:
		return HKUSP_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return HKUSP_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return HKUSP_RELOAD_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CHKUSPWeaponContext::Reload()
{
	// DefaultReload refuses when the magazine is full or there is no reserve. [RGD] wpn_usp.cpp Reload
	DefaultReload( HKUSP_MAX_CLIP, tf_weapon_anim::kFromSet, HKUSP_RELOAD_TIME );	// P15p: reload / reload_empty, the time is the animation's length
}

void CHKUSPWeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15p: idle, or idle_empty while empty (replaces P14i's held last frame)
}
