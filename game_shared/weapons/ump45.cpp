/*
ump45.cpp - Tactical Force P15bf.1: the UMP-45 weapon context (CS 1.6 UMP45 handling; Semi and Full-Auto)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file (wpn_ump45.cpp, weapons.h, weapontype.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "ump45.h"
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

namespace ump45
{
// [RGD] wpn_ump45.cpp:150-165: in the air first, then moving, then ducking, else standing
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

CUMP45WeaponContext::CUMP45WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerGun( std::move( layer ), UMP45_CHAMBER, UMP45_EJECTS_SHELLS, UMP45_TRIGGER_MODES )
{
	m_iDefaultAmmo = UMP45_DEFAULT_GIVE;
	m_iId = WEAPON_UMP45;
	// sustained-fire accuracy: the defaults (drop 1 %, min 70 %, stable 1.5 s), no override named by the human: no SetSustainedAccuracy, no SustainedFor row
	m_usFireUMP45 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "ump45" ));
}

int CUMP45WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( UMP45_AMMO );

	p->pszName = CLASSNAME_STR( UMP45_CLASSNAME );
	p->pszAmmo1 = UMP45_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = UMP45_MAX_CLIP;	// 25; the chambered round makes it 26 after a reload with a round left
	p->iSlot = 0;		// Primary slot, key 1 ([RGD] wpn_ump45.cpp:53 iSlot 0)
	p->iPosition = 20;	// primary positions 0-19 are taken (18 Galil, 19 shield) (MAX_WEAPON_POSITIONS is 32)
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = UMP45_WEIGHT;
	return 1;
}

const char *CUMP45WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( UMP45_CODE, "dryfire" );
}

bool CUMP45WeaponContext::Deploy()
{
	// the UMP-45 uses the "mp5" player animation set (the human, 2026-12-15; CS used "carbine"); the draw animation is picked from the named set
	// (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	return DefaultDeploy( TF_WEAPON_MODEL( UMP45_CODE, "v" ), UMP45_P_MODEL, tf_weapon_anim::kFromSet, UMP45_HOLD_EXT );
}

void CUMP45WeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press. [RGD] wpn_ump45.cpp: PlayEmptySound(), next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( UMP45_DRY_DELAY );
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

	// one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;	// not suppressed
	player->m_iWeaponVolume = NORMAL_GUN_VOLUME;	// [RGD] wpn_ump45.cpp
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread( tf_accuracy::ModeForTrigger( *AccuracyProfile(), GetTriggerMode()));
	// damage 30, range modifier 0.82, distance 8192, one hit (no wall penetration). [RGD] weapons.h UMP45_DAMAGE / UMP45_RANGE_MODIFER, wpn_ump45.cpp FireBullets3
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, UMP45_DISTANCE, flSpread, BULLET_PLAYER_45ACP_UMP45, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireUMP45;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 2.0 s [RGD] wpn_ump45.cpp
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( UMP45_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_ump45.cpp). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( ump45::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CUMP45WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return UMP45_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return UMP45_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot: case Role::ShootEmpty:
		return UMP45_SHOOT_ANIM_TIME;
	case Role::Reload:
		return UMP45_RELOAD_ANIM_TIME;
	case Role::ReloadEmpty:
		return UMP45_RELOAD_EMPTY_ANIM_TIME;
	case Role::Holster: case Role::HolsterEmpty:
		return UMP45_HOLSTER_ANIM_TIME;
	default:
		return 0.0f;	// idle: none
	}
}

void CUMP45WeaponContext::Reload()
{
	// Chambered round (P11f): a reload with a round left gives 25 + 1, from empty 25; reload / reload_empty, the time is the animation's length
	DefaultReload( UMP45_MAX_CLIP, tf_weapon_anim::kFromSet, UMP45_RELOAD_TIME );
}

void CUMP45WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// idle, or idle_empty while empty
}
