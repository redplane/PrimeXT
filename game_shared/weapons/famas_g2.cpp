/*
famas_g2.cpp - Tactical Force P12o-B: the FAMAS G2 weapon context (CS 1.6 FAMAS handling; Semi, Full-Auto and Burst)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "famas_g2.h"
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

namespace famasg2
{
// [RGD] wpn_famas.cpp:192-207: moving first, then in the air, then ducking, else standing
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

CFamasG2WeaponContext::CFamasG2WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), FAMASG2_CHAMBER, FAMASG2_EJECTS_SHELLS, FAMASG2_TRIGGER_MODES ),
	m_iKickDirection( 0 )
{
	m_iDefaultAmmo = FAMASG2_DEFAULT_GIVE;
	m_iId = WEAPON_FAMASG2;
	SetSustainedAccuracy( FAMASG2_MIN_ACCURACY, FAMASG2_ACCURACY_DROP, FAMASG2_ACCURACY_STABLE_TIME, FAMASG2_ACCURACY_BURST_DROP );	// P12x: 2 % per shot; P12y: 4 % per Burst round
	m_usFireFamasG2 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "famasg2" ));
}

int CFamasG2WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( FAMASG2_AMMO );

	p->pszName = CLASSNAME_STR( FAMASG2_CLASSNAME );
	p->pszAmmo1 = FAMASG2_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = FAMASG2_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1. [RGD] wpn_famas.cpp:54 iSlot 0 (iPosition 18 there; 3 here: 0 dev primary, 1 AWP, 2 M3)
	p->iPosition = 3;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;		// CS ITEM_FLAG_NOFIREUNDERWATER is not implemented by any TF weapon (design R-B4)
	p->iId = m_iId;
	p->iWeight = FAMASG2_WEIGHT;
	return 1;
}

const char *CFamasG2WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( FAMASG2_CODE, "dryfire" );	// the CS rifle dry-fire click
}

bool CFamasG2WeaponContext::Deploy()
{
	// P15am: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	// (FAMASG2_DEPLOY_DELAY, the CS 0.75 s [RGD] weapons.cpp:1509, is the fallback when the model cannot be read)
	return DefaultDeploy( TF_WEAPON_MODEL( FAMASG2_CODE, "v" ), FAMASG2_P_MODEL, tf_weapon_anim::kFromSet, FAMASG2_HOLD_EXT );
}

// One round. first = the round of the pull (every Semi and Full-Auto round, and round 1 of a burst); !first = a later burst round
// (BurstRoundSpread: the 1st round's cone, no accuracy update, no kick, [RGD] wpn_famas.cpp:212; weapons.cpp:813-866).
void CFamasG2WeaponContext::FireRound( bool first )
{
	const bool burst = GetTriggerMode() == tf_trigger::kBurst;
	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d mode=%s\n", m_iClip, tf_trigger::ModeName( GetTriggerMode()));
#endif

	// P15am: one shoot animation on every round (burst rounds too); the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( m_iClip == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = NORMAL_GUN_VOLUME;	// [RGD] wpn_famas.cpp:176
	player->m_iWeaponFlash = BRIGHT_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = first ? ConsumeShotSpread( tf_accuracy::ModeForTrigger( *AccuracyProfile(), GetTriggerMode())) : BurstRoundSpread();
	// OQ-2: every burst round does the burst damage (34); Semi and Full-Auto 30. Distance 8192 and one hit (no wall penetration)
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, FAMASG2_DISTANCE, flSpread,
		burst ? BULLET_PLAYER_556NATO_BURST : BULLET_PLAYER_556NATO, seed );
	if( first )
		NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireFamasG2;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// P15am: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 1.1 s [RGD] wpn_famas.cpp:190
	if( !first )
		return;

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( FAMASG2_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_famas.cpp:192-207). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( famasg2::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );

	if( burst )
	{
		StartBurst();	// last: it sets the 0.55 s burst cycle on the primary timer
		m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	}
}

void CFamasG2WeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press. [RGD] wpn_famas.cpp:137 next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( FAMASG2_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}
	FireRound( true );
}

void CFamasG2WeaponContext::FireBurstRound()
{
	if( m_iClip <= 0 )	// the base ends the burst on an empty clip before calling; defensive
		return;
	FireRound( false );
}

float CFamasG2WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawInitial: case Role::DrawEmpty:
		return FAMASG2_DEPLOY_DELAY;
	case Role::Shoot:
		return FAMASG2_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return FAMASG2_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return FAMASG2_RELOAD_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CFamasG2WeaponContext::Reload()
{
	// With the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30; P15am: reload / reload_empty, the time is the animation's length
	DefaultReload( FAMASG2_MAX_CLIP, tf_weapon_anim::kFromSet, FAMASG2_RELOAD_TIME );
}

void CFamasG2WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15am: idle, or idle_empty while empty
}
