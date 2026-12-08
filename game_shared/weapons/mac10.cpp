/*
mac10.cpp - Tactical Force P14w: the MAC-10 weapon context (CS 1.6 MAC-10 handling; Semi and Full-Auto)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "mac10.h"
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

namespace mac10
{
// [RGD] wpn_mac10.cpp:146-161: in the air first, then moving, then ducking, else standing (the MP7's order)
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

CMac10WeaponContext::CMac10WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), MAC10_CHAMBER, MAC10_EJECTS_SHELLS, MAC10_TRIGGER_MODES ),
	m_iKickDirection( 0 )
{
	m_iDefaultAmmo = MAC10_DEFAULT_GIVE;
	m_iId = WEAPON_MAC10;
	// sustained-fire accuracy: the defaults (drop 1 %, min 70 %, stable 1.5 s), no override named by the human: no SetSustainedAccuracy, no SustainedFor row
	m_usFireMac10 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "mac10" ));
}

int CMac10WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( MAC10_AMMO );

	p->pszName = CLASSNAME_STR( MAC10_CLASSNAME );
	p->pszAmmo1 = MAC10_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = MAC10_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload (P15j)
	p->iSlot = 0;		// Primary slot, key 1
	p->iPosition = 11;	// the lowest free primary position: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG, 5 AR-10, 6 MP7, 7 P90, 8 Dragunov, 9 XM1014, 10 MAC-10
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = MAC10_WEIGHT;
	return 1;
}

const char *CMac10WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( MAC10_CODE, "dryfire" );
}

bool CMac10WeaponContext::Deploy()
{
	// the CS MAC-10 uses the "onehanded" player animation set, as the TMP and the pistols (terror.mdl has ref/crouch_{aim,shoot,reload}_onehanded); the SubmachineGun class resolves to this extension.
	// P15an: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	// (MAC10_DEPLOY_DELAY, the CS 0.75 s [RGD] weapons.cpp:1509, is the fallback when the model cannot be read)
	return DefaultDeploy( TF_WEAPON_MODEL( MAC10_CODE, "v" ), MAC10_P_MODEL, tf_weapon_anim::kFromSet, MAC10_HOLD_EXT );
}

void CMac10WeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( MAC10_DRY_DELAY );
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

	// P15an: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( m_iClip == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;	// not suppressed
	player->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	player->m_iWeaponFlash = DIM_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = ConsumeShotSpread( tf_accuracy::ModeForTrigger( *AccuracyProfile(), GetTriggerMode()));
	// damage 29, range modifier 0.82, distance 8192, one hit (no wall penetration). [RGD] weapons.h:1447-1448, wpn_mac10.cpp:125
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, MAC10_DISTANCE, flSpread, BULLET_PLAYER_45ACP_MAC10, seed );
	NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireMac10;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( m_iClip == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// P15an: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim); CS waited 2.0 s [RGD] wpn_mac10.cpp:144
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( MAC10_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_mac10.cpp:146-161). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( mac10::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );
}

float CMac10WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawInitial: case Role::DrawEmpty:
		return MAC10_DEPLOY_DELAY;
	case Role::Shoot:
		return MAC10_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return MAC10_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload: case Role::ReloadEmpty:
		return MAC10_RELOAD_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CMac10WeaponContext::Reload()
{
	// Chambered round (P15j, P11f): a reload with a round left gives 30 + 1, from empty 30; P15an: reload / reload_empty, the time is the animation's length
	DefaultReload( MAC10_MAX_CLIP, tf_weapon_anim::kFromSet, MAC10_RELOAD_TIME );
}

void CMac10WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15an: idle, or idle_empty while empty
}
