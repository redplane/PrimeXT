/*
deagle.cpp - Tactical Force P15ay.1: the Desert Eagle weapon context (CS 1.6 Desert Eagle handling, semi-automatic only)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "deagle.h"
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

CDeagleWeaponContext::CDeagleWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerGun( std::move( layer ), DEAGLE_CHAMBER, DEAGLE_EJECTS_SHELLS, DEAGLE_TRIGGER_MODES )
{
	m_iDefaultAmmo = DEAGLE_DEFAULT_GIVE;
	m_iId = WEAPON_DEAGLE;
	SetAccuracy( DEAGLE_MAX_ACCURACY, DEAGLE_MIN_ACCURACY, DEAGLE_ACCURACY_DROP, DEAGLE_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
	m_usFireDeagle = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "deagle" ));
}

int CDeagleWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( DEAGLE_AMMO );

	p->pszName = CLASSNAME_STR( DEAGLE_CLASSNAME );
	p->pszAmmo1 = DEAGLE_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = DEAGLE_MAX_CLIP;
	p->iSlot = 1;		// Secondary slot, key 2 (the USP is position 0, the Colt Python 1, the Glock 18 2)
	p->iPosition = 3;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = DEAGLE_WEIGHT;
	return 1;
}

const char *CDeagleWeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( DEAGLE_CODE, "dryfire" );	// the CS pistol dry-fire click, [RGD] weapons.cpp PlayEmptySound
}

bool CDeagleWeaponContext::Deploy()
{
	// the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	// (the DEAGLE_*_ANIM_TIME constants are the fallback when the model cannot be read)
	return DefaultDeploy( TF_WEAPON_MODEL( DEAGLE_CODE, "v" ), DEAGLE_P_MODEL, tf_weapon_anim::kFromSet, DEAGLE_HOLD_EXT );
}

void CDeagleWeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press, next attack +0.2 s ([RGD] wpn_deagle.cpp DEAGLEFire: PlayEmptySound)
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( DEAGLE_DRY_DELAY );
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

	// one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;
	player->m_iWeaponFlash = NORMAL_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread();
	// distance 4096, one hit (no wall penetration). [RGD] wpn_deagle.cpp FireBullets3( ..., 4096, 2, ... )
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, DEAGLE_DISTANCE, flSpread, BULLET_PLAYER_50AE_DEAGLE, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( DEAGLE_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireDeagle;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_pLayer->AddPlayerPunchangle( DEAGLE_PUNCH_X, 0.0f, 0.0f );	// [RGD] punchangle.x -= 2 (shared by the server and the client prediction)

	// the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim)
}

float CDeagleWeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return DEAGLE_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return DEAGLE_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot: case Role::ShootEmpty:
		return DEAGLE_SHOOT_ANIM_TIME;
	case Role::Reload:
		return DEAGLE_RELOAD_ANIM_TIME;
	case Role::ReloadEmpty:
		return DEAGLE_RELOAD_EMPTY_ANIM_TIME;
	case Role::Holster: case Role::HolsterEmpty:
		return DEAGLE_HOLSTER_ANIM_TIME;
	default:
		return 0.0f;	// idle: none
	}
}

void CDeagleWeaponContext::Reload()
{
	// DefaultReload refuses when the magazine is full or there is no reserve
	DefaultReload( DEAGLE_MAX_CLIP, tf_weapon_anim::kFromSet, DEAGLE_RELOAD_TIME );	// reload / reload_empty, the time is the animation's length
}

void CDeagleWeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// idle, or idle_empty while empty
}
