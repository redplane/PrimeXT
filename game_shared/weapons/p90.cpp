/*
p90.cpp - Tactical Force P13c: the FN P90 weapon context (CS 1.6 P90 handling; Semi and Full-Auto)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "p90.h"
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

namespace p90
{
// [RGD] wpn_p90.cpp:153-168: in the air first, then moving, then ducking, else standing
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

CP90WeaponContext::CP90WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), P90_CHAMBER, P90_EJECTS_SHELLS, P90_TRIGGER_MODES ),
	m_iKickDirection( 0 )
{
	m_iDefaultAmmo = P90_DEFAULT_GIVE;
	m_iId = WEAPON_P90;
	// sustained-fire accuracy: the defaults (drop 1 %, min 70 %, stable 1.5 s), no override named by the human (design D8)
	m_usFireP90 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "p90" ));
}

int CP90WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( P90_AMMO );

	p->pszName = CLASSNAME_STR( P90_CLASSNAME );
	p->pszAmmo1 = P90_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = P90_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1
	p->iPosition = 7;	// the lowest free primary position: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG, 5 AR-10, 6 MP7
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = P90_WEIGHT;
	return 1;
}

const char *CP90WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( P90_CODE, "dryfire" );
}

bool CP90WeaponContext::Deploy()
{
	// the CS P90 uses the "carbine" player animation set (terror.mdl has ref/crouch_{aim,shoot,reload}_carbine); the SubmachineGun class resolves to this extension
	if( !DefaultDeploy( TF_WEAPON_MODEL( P90_CODE, "v" ), P90_P_MODEL, P90_DRAW, P90_HOLD_EXT ))
		return false;

	// CS DefaultDeploy: next attack +0.75 s, idle +1.5 s. [RGD] weapons.cpp:1509-1510
	m_pLayer->SetPlayerNextAttackTime( m_pLayer->GetWeaponTimeBase( UsePredicting()) + P90_DEPLOY_DELAY );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 1.5f;
	return true;
}

void CP90WeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( P90_DRY_DELAY );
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
	// different command on the client and the server (TFANIMSYNC, as the FAMAS)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = tf_shoot_anim::ChooseShootAnim( PlaysLastShotAnim(), LastShotAnim(), P90_SHOOT1 + m_pLayer->GetRandomInt( 0x9E3779B1u * (uint32_t)( m_iClip + 1 ), 0, 2 ) );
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

	const float flSpread = ConsumeShotSpread( tf_accuracy::FireMode::Primary );
	// damage 21, range modifier 0.885, distance 8192, one hit (no wall penetration). [RGD] weapons.h:1564-1565, wpn_p90.cpp:133
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, P90_DISTANCE, flSpread, BULLET_PLAYER_57MM, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireP90;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + P90_IDLE_AFTER_SHOT;	// CS SMG idle time as the MP7, [RGD] wpn_mp5navy.cpp:145
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( P90_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_p90.cpp:153-168). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( p90::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CP90WeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	if( iAnim >= P90_SHOOT1 && iAnim <= P90_SHOOT3 )
		return P90_SHOOT_ANIM_TIME;
	return 0.0f;
}

void CP90WeaponContext::Reload()
{
	// With the chamber (P11f) a non-empty magazine fills to 50 + 1, an empty one to 50. The model's reload (3.444 s) is a little longer than the CS 3.4 s: the CS value is used (D6)
	DefaultReload( P90_MAX_CLIP, P90_RELOAD, P90_RELOAD_TIME );
}

void CP90WeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( HoldsLastShotPose())	// P14i: the last-shot pose stays until reload or switch
		return;

	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + P90_IDLE_TIME;
	SendWeaponAnim( P90_IDLE );
}
