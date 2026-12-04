/*
ak47.cpp - Tactical Force P14v: the AK-47 weapon context (CS 1.6 AK-47 handling; Semi and Full-Auto)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "ak47.h"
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

namespace ak47
{
// [RGD] wpn_ak47.cpp:156-171: moving first, then in the air, then ducking, else standing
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

CAK47WeaponContext::CAK47WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), AK47_CHAMBER, AK47_EJECTS_SHELLS, AK47_TRIGGER_MODES ),
	m_iKickDirection( 0 )
{
	m_iDefaultAmmo = AK47_DEFAULT_GIVE;
	m_iId = WEAPON_AK47;
	// sustained-fire accuracy ([human] Q8): 2 % per shot, the default minimum and stable time; the same constants are the tf_accuracy::SustainedFor row
	SetSustainedAccuracy( AK47_MIN_ACCURACY, AK47_ACCURACY_DROP, AK47_ACCURACY_STABLE_TIME );
	m_usFireAK47 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "ak47" ));
}

int CAK47WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( AK47_AMMO );

	p->pszName = CLASSNAME_STR( AK47_CLASSNAME );
	p->pszAmmo1 = AK47_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = AK47_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1
	p->iPosition = 10;	// the lowest free primary position: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG, 5 AR-10, 6 MP7, 7 P90, 8 Dragunov, 9 XM1014
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = AK47_WEIGHT;
	return 1;
}

const char *CAK47WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( AK47_CODE, "dryfire" );
}

bool CAK47WeaponContext::Deploy()
{
	// the CS AK-47 uses the "ak47" player animation set (terror.mdl has ref/crouch_{aim,shoot,reload}_ak47); the Rifle class resolves to this extension.
	// P15u: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	// (AK47_DEPLOY_DELAY, the CS 0.75 s [RGD] weapons.cpp:1509, is the fallback when the model cannot be read)
	return DefaultDeploy( TF_WEAPON_MODEL( AK47_CODE, "v" ), AK47_P_MODEL, tf_weapon_anim::kFromSet, AK47_HOLD_EXT );
}

void CAK47WeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AK47_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d mode=%s\n", m_iClip, tf_trigger::ModeName( GetTriggerMode()));
#endif

	// P15u: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( m_iClip == 0 );	// P12i: also moves the reload block to the end of this animation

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
	// damage 36, range modifier 0.98, distance 8192, one hit (no wall penetration). [RGD] weapons.h:702-703, wpn_ak47.cpp:132
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, AK47_DISTANCE, flSpread, BULLET_PLAYER_762X39_AK47, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireAK47;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// P15u: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 1.9 s [RGD] wpn_ak47.cpp:154
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AK47_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_ak47.cpp:156-171). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( ak47::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CAK47WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawInitial: case Role::DrawEmpty:
		return AK47_DEPLOY_DELAY;
	case Role::Shoot:
		return AK47_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return AK47_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return AK47_RELOAD_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CAK47WeaponContext::Reload()
{
	// With the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30; P15u: reload / reload_empty, the time is the animation's length
	DefaultReload( AK47_MAX_CLIP, tf_weapon_anim::kFromSet, AK47_RELOAD_TIME );
}

void CAK47WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15u: idle, or idle_empty while empty
}
