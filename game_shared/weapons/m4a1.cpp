/*
m4a1.cpp - Tactical Force P15ao: the M4A1 weapon context (CS 1.6 M4A1 handling, unsilenced, no silencer; Semi and Full-Auto)
Every CS value is cited as [RGD] = ReGameDLL_CS wpn_m4a1.cpp / weapons.h / weapontype.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "m4a1.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_accuracy.h"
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

namespace m4a1
{
// [RGD] wpn_m4a1.cpp M4A1Fire: moving first, then in the air, then ducking, else standing
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D )
{
	if( speed2D > 0.0f )
		return kKickMove;
	if( !onGround )
		return kKickAir;
	if( ducking )
		return kKickDuck;
	return kKickStand;
}
}

CM4A1WeaponContext::CM4A1WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerGun( std::move( layer ), M4A1_CHAMBER, M4A1_EJECTS_SHELLS, M4A1_TRIGGER_MODES )
{
	m_iDefaultAmmo = M4A1_DEFAULT_GIVE;
	m_iId = WEAPON_M4A1;
	PrecacheMountZoom();	// P15db.5: the ACOG's zoom click event
	// sustained-fire accuracy: the defaults (1 %, 70 %, 1.5 s), no override named, so no SetSustainedAccuracy call
	m_usFireM4A1 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "m4a1" ));
}

int CM4A1WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( M4A1_AMMO );

	p->pszName = CLASSNAME_STR( M4A1_CLASSNAME );
	p->pszAmmo1 = M4A1_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = M4A1_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1
	p->iPosition = 14;	// the lowest primary position free in both builds (SG 552 12, the test-build METER 13)
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = M4A1_WEIGHT;
	return 1;
}

const char *CM4A1WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( M4A1_CODE, "dryfire" );
}

bool CM4A1WeaponContext::Deploy()
{
	// P15p: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	return DefaultDeploy( TF_WEAPON_MODEL( M4A1_CODE, "v" ), M4A1_P_MODEL, tf_weapon_anim::kFromSet, M4A1_HOLD_EXT );
}

void CM4A1WeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( M4A1_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	SetClip( Clip() - 1 );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d mode=%s\n", Clip(), tf_trigger::ModeName( GetTriggerMode()));
#endif

	// P15p: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;	// not suppressed
	player->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	player->m_iWeaponFlash = BRIGHT_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread( tf_accuracy::ModeForTrigger( *AccuracyProfile(), GetTriggerMode()));
	// damage 32, range modifier 0.97, distance 8192, one hit (no wall penetration). [RGD] weapons.h, wpn_m4a1.cpp
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, M4A1_DISTANCE, flSpread, BULLET_PLAYER_556_M4A1, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireM4A1;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// P15p: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim)
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( M4A1_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_m4a1.cpp). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( m4a1::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CM4A1WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawInitial: case Role::DrawEmpty:
		return M4A1_DEPLOY_DELAY;
	case Role::Shoot:
		return M4A1_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return M4A1_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return M4A1_RELOAD_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CM4A1WeaponContext::Reload()
{
	// With the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30; reload / reload_empty, the time is the animation's length
	DefaultReload( M4A1_MAX_CLIP, tf_weapon_anim::kFromSet, M4A1_RELOAD_TIME );
}

void CM4A1WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15p: idle, or idle_empty while empty
}
