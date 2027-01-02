/*
aug_a3.cpp - Tactical Force P12r: the AUG weapon context (CS 1.6 AUG handling, one-level scope); P15w: the AUG A3 on the named 11-animation set
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "aug_a3.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_accuracy.h"
#include "weapons/tf_reload.h"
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

namespace auga3
{
// [RGD] wpn_aug.cpp:173-188: moving first, then in the air, then ducking, else standing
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

CAugA3WeaponContext::CAugA3WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CScopedWeaponContext( std::move( layer ), AUGA3_CHAMBER, AUGA3_EJECTS_SHELLS, AUGA3_TRIGGER_MODES )
{
	m_iDefaultAmmo = AUGA3_DEFAULT_GIVE;
	SetRateOfFireRange( AUGA3_MIN_RPM, AUGA3_MAX_RPM );	// P15x
	m_iId = WEAPON_AUGA3;
	SetAccuracy( AUGA3_MAX_ACCURACY, AUGA3_MIN_ACCURACY, AUGA3_ACCURACY_DROP, AUGA3_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
	m_usFireAugA3 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "aug" ));
}

int CAugA3WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( AUGA3_AMMO );

	p->pszName = CLASSNAME_STR( AUGA3_CLASSNAME );
	p->pszAmmo1 = AUGA3_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = AUGA3_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1. [RGD] wpn_aug.cpp:51-52 iSlot 0 (iPosition 14 there; 4 here: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS)
	p->iPosition = 4;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;		// CS ITEM_FLAG_NOFIREUNDERWATER is not implemented by any TF weapon
	p->iId = m_iId;
	p->iWeight = AUGA3_WEIGHT;
	return 1;
}

void CAugA3WeaponContext::WriteNetExtra( WeaponNetExtra &out ) const
{
	CScopedWeaponContext::WriteNetExtra( out );	// iuser3 = the scope resume flag (always 0 for this row)
	out.fuser2 = (float)m_iKickDirection;		// 0.0 / 1.0, exact in the delta encoder
}

void CAugA3WeaponContext::ReadNetExtra( const WeaponNetExtra &in )
{
	CScopedWeaponContext::ReadNetExtra( in );
	m_iKickDirection = in.fuser2 >= 0.5f ? 1 : 0;
}

const char *CAugA3WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( AUGA3_CODE, "dryfire" );	// the CS rifle dry-fire click
}

bool CAugA3WeaponContext::Deploy()
{
	// the CS AUG uses the "carbine" player animation set (P14x). P15w: the draw animation is picked from the named set (draw_initial / draw / draw_empty)
	// and the wait before the weapon can fire is its length (AUGA3_DEPLOY_DELAY, the CS 0.75 s, is the fallback when the model cannot be read)
	if( !DefaultDeploy( TF_WEAPON_MODEL( AUGA3_CODE, "v" ), AUGA3_P_MODEL, tf_weapon_anim::kFromSet, AUGA3_HOLD_EXT ))
		return false;

	ScopedDeploy();	// Holster left the FOV at 0: nothing to resume
	m_iKickDirection = 0;
	return true;
}

void CAugA3WeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press, the zoom stays. [RGD] wpn_aug.cpp:124 next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AUGA3_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	// the CS spread ignores the zoom: the firing mode picks the cone (Semi and Full-Auto have the same one, tf_accuracy kAugA3)
	const bool zoomed = IsZoomed();
	const float flSpread = ConsumeShotSpread();
	ScopedShot();	// no-op on the AUG A3 (P15de.1: ResumesAfterShot is false with either optic): a shot keeps the zoom, OQ-R4, Q3

	SetClip( Clip() - 1 );
	const float shotGap = auga3::ShotCycle( zoomed, RateOfFire());	// P15x: 60 / RPM once picked (zoom does not matter), else the CS cycle
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d mode=%s zoomed=%d rpm=%d next=%.4f t=%.3f\n", Clip(), tf_trigger::ModeName( GetTriggerMode()), zoomed ? 1 : 0, RateOfFire(), shotGap, m_pLayer->GetTime());
#endif

	// P15w: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = NORMAL_GUN_VOLUME;	// [RGD] wpn_aug.cpp:156
	player->m_iWeaponFlash = BRIGHT_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	// distance 8192, one hit (no wall penetration). [RGD] wpn_aug.cpp:152-153
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, AUGA3_DISTANCE, flSpread, BULLET_PLAYER_556NATO_AUG, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireAugA3;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( shotGap );	// [RGD] wpn_aug.cpp:90: 0.0825 s, 0.135 s zoomed
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	// P15w: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 1.9 s [RGD] wpn_aug.cpp:171

	// CS KickBack with the counted shots including this one ([RGD] wpn_aug.cpp:173-188). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( auga3::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CAugA3WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawInitial: case Role::DrawEmpty:
		return AUGA3_DEPLOY_DELAY;
	case Role::Shoot:
		return AUGA3_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return AUGA3_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return AUGA3_RELOAD_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CAugA3WeaponContext::Reload()
{
	// a reload with a full magazine or no reserve does nothing, and the zoom stays
	if( !tf_reload::CanReload( AUGA3_MAX_CLIP, AUGA3_CHAMBER, Clip(), ReserveAmmo()))
		return;

	ScopedReload();	// the reload drops the zoom, [RGD] wpn_aug.cpp:198-205
	// with the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30; P15w: reload / reload_empty, the time is the animation's length
	DefaultReload( AUGA3_MAX_CLIP, tf_weapon_anim::kFromSet, AUGA3_RELOAD_TIME );
}

void CAugA3WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15w: idle, or idle_empty while empty
}
