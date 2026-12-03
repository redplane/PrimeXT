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
	// the CS AK-47 uses the "ak47" player animation set (terror.mdl has ref/crouch_{aim,shoot,reload}_ak47); the Rifle class resolves to this extension
	if( !DefaultDeploy( TF_WEAPON_MODEL( AK47_CODE, "v" ), AK47_P_MODEL, AK47_DRAW, AK47_HOLD_EXT ))
		return false;

	// CS DefaultDeploy: next attack +0.75 s, idle +1.5 s. [RGD] weapons.cpp:1509-1510
	m_pLayer->SetPlayerNextAttackTime( m_pLayer->GetWeaponTimeBase( UsePredicting()) + AK47_DEPLOY_DELAY );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 1.5f;
	return true;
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

	// shoot1..3 at random. Seeded by the clip count (networked, equal on both sides) and not by the command seed: a held Full-Auto round can run in a
	// different command on the client and the server (TFANIMSYNC, as the FAMAS and the MP7). The model has no last-shot sequence (P14i), so this stays shoot1-3
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = tf_shoot_anim::ChooseShootAnim( PlaysLastShotAnim(), LastShotAnim(), AK47_SHOOT1 + m_pLayer->GetRandomInt( 0x9E3779B1u * (uint32_t)( m_iClip + 1 ), 0, 2 ) );
	SendShootAnim( anim );	// P12i: also moves the reload block to the end of this animation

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
	params.bparam1 = 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + AK47_IDLE_AFTER_SHOT;	// [RGD] wpn_ak47.cpp:154
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AK47_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_ak47.cpp:156-171). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( ak47::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CAK47WeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	if( iAnim >= AK47_SHOOT1 && iAnim <= AK47_SHOOT3 )
		return AK47_SHOOT_ANIM_TIME;
	return 0.0f;
}

void CAK47WeaponContext::Reload()
{
	// With the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30. The model's reload (2.432 s) is shorter than the CS 2.45 s: the weapon idles for the rest
	DefaultReload( AK47_MAX_CLIP, AK47_RELOAD, AK47_RELOAD_TIME );
}

void CAK47WeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( HoldsLastShotPose())	// P14i: harmless here (no last-shot sequence); the rule stays in every weapon
		return;

	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + AK47_IDLE_TIME;
	SendWeaponAnim( AK47_IDLE1 );
}
