/*
mp7.cpp - Tactical Force P13b: the HK MP7 weapon context (CS 1.6 MP5 Navy handling; Semi and Full-Auto)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "mp7.h"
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

namespace mp7
{
// [RGD] wpn_mp5navy.cpp:149-162: in the air first, then moving, then ducking, else standing
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D )
{
	if( !onGround )
		return kKickAir;
	if( speed2D > 0.0f )
		return kKickMove;
	if( ducking )
		return kKickDuck;
	return kKickStand;
}
}

CMP7WeaponContext::CMP7WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerGun( std::move( layer ), MP7_CHAMBER, MP7_EJECTS_SHELLS, MP7_TRIGGER_MODES )
{
	m_iDefaultAmmo = MP7_DEFAULT_GIVE;
	m_iId = WEAPON_MP7;
	SetAccuracy( MP7_MAX_ACCURACY, MP7_MIN_ACCURACY, MP7_ACCURACY_DROP, MP7_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
	PrecacheMountZoom();	// P15db.5: the ACOG's zoom click event
	m_usFireMP7 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "mp7" ));
}

int CMP7WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( MP7_AMMO );

	p->pszName = CLASSNAME_STR( MP7_CLASSNAME );
	p->pszAmmo1 = MP7_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = MP7_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1 ([human] 2026-11-30: "it is primary weapon")
	p->iPosition = 6;	// the lowest free primary position: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG, 5 AR-10
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = MP7_WEIGHT;
	return 1;
}

const char *CMP7WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( MP7_CODE, "dryfire" );
}

bool CMP7WeaponContext::Deploy()
{
	// the CS MP5 Navy uses the "mp5" player animation set (terror.mdl has ref/crouch_{aim,shoot,reload}_mp5); the SubmachineGun class resolves to this extension.
	// P15ah: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	return DefaultDeploy( TF_WEAPON_MODEL( MP7_CODE, "v" ), MP7_P_MODEL, tf_weapon_anim::kFromSet, MP7_HOLD_EXT );
}

void CMP7WeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( MP7_DRY_DELAY );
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

	// P15ah: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	// suppressed (OQ-M6): no EF_MUZZLEFLASH light, a dim flash and a quiet report
	player->m_iWeaponVolume = QUIET_GUN_VOLUME;
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread();
	// damage 26, range modifier 0.84, distance 8192, one hit (no wall penetration). [RGD] weapons.h:596-597, wpn_mp5navy.cpp:123
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, MP7_DISTANCE, flSpread, BULLET_PLAYER_46X30_MP7, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireMP7;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// P15ah: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim)
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( MP7_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_mp5navy.cpp:149-162). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( mp7::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CMP7WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return MP7_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return MP7_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot: case Role::ShootEmpty:
		return MP7_SHOOT_ANIM_TIME;
	case Role::Reload:
		return MP7_RELOAD_ANIM_TIME;
	case Role::ReloadEmpty:
		return MP7_RELOAD_EMPTY_ANIM_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CMP7WeaponContext::Reload()
{
	// With the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30; P15ah: reload / reload_empty, the time is the animation's length
	DefaultReload( MP7_MAX_CLIP, tf_weapon_anim::kFromSet, MP7_RELOAD_TIME );
}

void CMP7WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15ah: idle, or idle_empty while empty
}
