/*
dragunov.cpp - Tactical Force P13d: the Dragunov weapon context (CS 1.6 G3SG1 handling, one-level scope)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "dragunov.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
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

CDragunovWeaponContext::CDragunovWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CScopedWeaponContext( std::move( layer ), DRAGUNOV_CHAMBER, DRAGUNOV_EJECTS_SHELLS, DRAGUNOV_TRIGGER_MODES )
{
	m_iDefaultAmmo = DRAGUNOV_DEFAULT_GIVE;
	m_iId = WEAPON_DRAGUNOV;
	SetSustainedAccuracy( DRAGUNOV_MIN_ACCURACY, DRAGUNOV_ACCURACY_DROP, DRAGUNOV_ACCURACY_STABLE_TIME );	// P12u: 5 % per shot, the CS-style rifle never keeps its accuracy
	m_usFireDragunov = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "dragunov" ));
}

int CDragunovWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( DRAGUNOV_AMMO );

	p->pszName = CLASSNAME_STR( DRAGUNOV_CLASSNAME );
	p->pszAmmo1 = DRAGUNOV_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = DRAGUNOV_MAX_CLIP;	// 10; the chambered round makes it 11 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1. [RGD] wpn_g3sg1.cpp iSlot 0 (a different position here: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG, 5 AR-10, 6 MP7, 7 P90)
	p->iPosition = 8;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;		// CS ITEM_FLAG_NOFIREUNDERWATER is not implemented by any TF weapon
	p->iId = m_iId;
	p->iWeight = DRAGUNOV_WEIGHT;
	return 1;
}

const char *CDragunovWeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( DRAGUNOV_CODE, "dryfire" );	// the CS rifle dry-fire click
}

bool CDragunovWeaponContext::Deploy()
{
	// the SniperRifle class maps to the "ak47" / "rifle" player animation sets (tf_player_anim); "ak47" is the deploy extension
	if( !DefaultDeploy( TF_WEAPON_MODEL( DRAGUNOV_CODE, "v" ), DRAGUNOV_P_MODEL, tf_weapon_anim::kFromSet, DRAGUNOV_HOLD_EXT ))
		return false;

	ScopedDeploy();	// Holster left the FOV at 0: nothing to resume
	// P15ar: the draw sequence's length sets the next attack and the idle (DefaultDeploy); CS waited 0.75 s
	return true;
}

void CDragunovWeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press, the zoom stays. [RGD] the CS sniper dry-fire delay, next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( DRAGUNOV_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );

	// the spread mode is taken BEFORE ScopedShot (a no-op for this row), so a scoped shot uses the scoped tiers
	const bool zoomed = IsZoomed();
	const float flSpread = ConsumeShotSpread( tf_scope::AccuracyMode( WEAPON_DRAGUNOV, false, zoomed ));
	ScopedShot();	// no-op for this row (resumeAfterShot false): a shot keeps the zoom, OQ-S6

	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d zoomed=%d\n", m_iClip, zoomed ? 1 : 0 );
#endif

	const uint32_t seed = m_pLayer->GetRandomSeed();
	// P15ar: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const int anim = SendNamedShootAnim( m_iClip == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_g3sg1.cpp:160-161
	player->m_iWeaponFlash = NORMAL_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	// distance 8192, one hit (no wall penetration). [RGD] weapons.h:1984-1985
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, DRAGUNOV_DISTANCE, flSpread, BULLET_PLAYER_762NATO_DRAGUNOV, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireDragunov;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( DRAGUNOV_CYCLE_TIME );	// [RGD] wpn_g3sg1.cpp:91-106
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	// P15ar: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 1.8 s

	// CS retail kick ([RGD] wpn_g3sg1.cpp:193-196), drawn from the shot's seed (equal on both sides). The punch is read and set (the FAMAS pattern)
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const uint32_t kickSeed = tf_recoil::KickSeed( seed );
	const float up = m_pLayer->GetRandomFloat( kickSeed, DRAGUNOV_KICK_UP_MIN, DRAGUNOV_KICK_UP_MAX );
	const float side = m_pLayer->GetRandomFloat( kickSeed + 1u, -DRAGUNOV_KICK_SIDE, DRAGUNOV_KICK_SIDE );
	tf_recoil::CsSniperPunch( up, side, punch.x, punch.y );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CDragunovWeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return DRAGUNOV_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return DRAGUNOV_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot:
		return DRAGUNOV_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return DRAGUNOV_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload:
		return DRAGUNOV_RELOAD_ANIM_TIME;
	case Role::ReloadEmpty:
		return DRAGUNOV_RELOAD_EMPTY_ANIM_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CDragunovWeaponContext::Reload()
{
	// a reload with a full magazine or no reserve does nothing, and the zoom stays
	if( !tf_reload::CanReload( DRAGUNOV_MAX_CLIP, DRAGUNOV_CHAMBER, m_iClip, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType )))
		return;

	ScopedReload();	// the reload drops the zoom, [RGD] wpn_g3sg1.cpp (the reload drops the zoom)
	// with the chamber (P11f) a non-empty magazine fills to 10 + 1, an empty one to 10
	DefaultReload( DRAGUNOV_MAX_CLIP, tf_weapon_anim::kFromSet, DRAGUNOV_RELOAD_TIME );	// P15ar: reload / reload_empty, the time is the animation's length
}

void CDragunovWeaponContext::WeaponIdle()
{
	ResetEmptySound();

	NamedWeaponIdle();	// P15ar: idle, or idle_empty while empty
}
