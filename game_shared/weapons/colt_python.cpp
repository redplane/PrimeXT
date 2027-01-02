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
	CBasePlayerGun( std::move( layer ), COLTPYTHON_CHAMBER, COLTPYTHON_EJECTS_SHELLS, COLTPYTHON_TRIGGER_MODES )
{
	m_iDefaultAmmo = COLTPYTHON_DEFAULT_GIVE;
	m_iId = WEAPON_COLTPYTHON;
	SetAccuracy( COLTPYTHON_MAX_ACCURACY, COLTPYTHON_MIN_ACCURACY, COLTPYTHON_ACCURACY_DROP, COLTPYTHON_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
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
	// P15av: draw_initial / draw / draw_empty from the named set; the wait before the weapon can fire is the animation's length
	return DefaultDeploy( TF_WEAPON_MODEL( COLTPYTHON_CODE, "v" ), COLTPYTHON_P_MODEL, tf_weapon_anim::kFromSet, COLTPYTHON_HOLD_EXT );
}

void CColtPythonWeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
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
	SetClip( Clip() - 1 );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d\n", Clip() );
#endif

	// P15av: one shoot animation; the round that empties the cylinder plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_deagle.cpp DeagleFire
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread();	// Pistol profile: 0.00873 at rest, widens per shot, recovers in 1 s (P11m)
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
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_pLayer->AddPlayerPunchangle( COLTPYTHON_PUNCH_X, 0.0f, 0.0f );	// HL weapon_357: punchangle.x -= 10 (shared by the server and the client prediction)

	// P15av: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim)
}

float CColtPythonWeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return COLTPYTHON_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return COLTPYTHON_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot:
		return COLTPYTHON_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return COLTPYTHON_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return COLTPYTHON_RELOAD_ANIM_TIME;
	case Role::Holster: case Role::HolsterEmpty:
		return COLTPYTHON_HOLSTER_ANIM_TIME;
	default:
		return 0.0f;	// idle: none
	}
}

void CColtPythonWeaponContext::Reload()
{
	// DefaultReload refuses when the cylinder is full or there is no reserve; no chambered round: 6, never 7. [RGD] wpn_deagle.cpp Reload
	DefaultReload( COLTPYTHON_MAX_CLIP, tf_weapon_anim::kFromSet, COLTPYTHON_RELOAD_TIME );	// P15av: reload / reload_empty, the time is the animation's length
}

void CColtPythonWeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15av: idle, or idle_empty while empty (replaces P14i's held last frame)
}
