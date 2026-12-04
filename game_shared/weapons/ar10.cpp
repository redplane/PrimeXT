/*
ar10.cpp - Tactical Force P12s: the AR-10 weapon context (CS 1.6 SG550 handling, one-level scope)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "ar10.h"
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

CAR10WeaponContext::CAR10WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CScopedWeaponContext( std::move( layer ), AR10_CHAMBER, AR10_EJECTS_SHELLS, AR10_TRIGGER_MODES )
{
	m_iDefaultAmmo = AR10_DEFAULT_GIVE;
	m_iId = WEAPON_AR10;
	SetSustainedAccuracy( AR10_MIN_ACCURACY, AR10_ACCURACY_DROP, AR10_ACCURACY_STABLE_TIME );	// P12u: 5 % per shot, the CS-style rifle never keeps its accuracy
	m_usFireAR10 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "ar10" ));
}

int CAR10WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( AR10_AMMO );

	p->pszName = CLASSNAME_STR( AR10_CLASSNAME );
	p->pszAmmo1 = AR10_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = AR10_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1. [RGD] wpn_sg550.cpp:48-57 iSlot 0 (iPosition 16 there; 5 here: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG)
	p->iPosition = 5;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;		// CS ITEM_FLAG_NOFIREUNDERWATER is not implemented by any TF weapon
	p->iId = m_iId;
	p->iWeight = AR10_WEIGHT;
	return 1;
}

const char *CAR10WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( AR10_CODE, "dryfire" );	// the CS rifle dry-fire click
}

bool CAR10WeaponContext::Deploy()
{
	// the CS SG550 uses the "rifle" player animation set, which HL's player.mdl lacks: "bow" is the AWP's set
	// P15ab: the draw animation is picked from the named set (draw_initial the first time, draw_empty when empty, else draw) and the wait before the
	// weapon can fire or scope is its length (the CS +0.75 s of [RGD] weapons.cpp DefaultDeploy is gone)
	if( !DefaultDeploy( TF_WEAPON_MODEL( AR10_CODE, "v" ), AR10_P_MODEL, tf_weapon_anim::kFromSet, AR10_HOLD_EXT ))
		return false;

	ScopedDeploy();	// Holster left the FOV at 0: nothing to resume
	return true;
}

void CAR10WeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press, the zoom stays. [RGD] wpn_sg550.cpp:202-218 next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AR10_DRY_DELAY );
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
	const float flSpread = ConsumeShotSpread( tf_scope::AccuracyMode( WEAPON_AR10, false, zoomed ));
	ScopedShot();	// no-op for this row (resumeAfterShot false): a shot keeps the zoom, OQ-S6

	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d zoomed=%d\n", m_iClip, zoomed ? 1 : 0 );
#endif

	const uint32_t seed = m_pLayer->GetRandomSeed();
	// P15ab: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const int anim = SendNamedShootAnim( m_iClip == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_sg550.cpp:160-161
	player->m_iWeaponFlash = NORMAL_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	// distance 8192, one hit (no wall penetration). [RGD] weapons.h:1984-1985
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, AR10_DISTANCE, flSpread, BULLET_PLAYER_556NATO_AR10, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireAR10;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AR10_CYCLE_TIME );	// [RGD] wpn_sg550.cpp:100-112
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	// P15ab: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 1.8 s [RGD] wpn_sg550.cpp:189

	// CS retail kick ([RGD] wpn_sg550.cpp:196-199), drawn from the shot's seed (equal on both sides). The punch is read and set (the FAMAS pattern)
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const uint32_t kickSeed = tf_recoil::KickSeed( seed );
	const float up = m_pLayer->GetRandomFloat( kickSeed, 0.75f, 1.25f );
	const float side = m_pLayer->GetRandomFloat( kickSeed + 1u, -0.75f, 0.75f );
	tf_recoil::CsSniperPunch( up, side, punch.x, punch.y );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CAR10WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return AR10_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return AR10_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot:
		return AR10_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return AR10_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload:
		return AR10_RELOAD_ANIM_TIME;
	case Role::ReloadEmpty:
		return AR10_RELOAD_EMPTY_ANIM_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CAR10WeaponContext::Reload()
{
	// a reload with a full magazine or no reserve does nothing, and the zoom stays
	if( !tf_reload::CanReload( AR10_MAX_CLIP, AR10_CHAMBER, m_iClip, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType )))
		return;

	ScopedReload();	// the reload drops the zoom, [RGD] wpn_sg550.cpp:202-218
	// with the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30
	DefaultReload( AR10_MAX_CLIP, tf_weapon_anim::kFromSet, AR10_RELOAD_TIME );	// P15ab: reload / reload_empty, the time is the animation's length
}

void CAR10WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15ab: idle, or idle_empty while empty
}
