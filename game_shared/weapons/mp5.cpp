/*
mp5.cpp - Tactical Force P15au.2: the MP5 weapon context (CS 1.6 MP5 Navy handling; Full-Auto and a 2-round Burst)
Every CS value is cited as [RGD] = ReGameDLL_CS wpn_mp5navy.cpp / weapons.h / weapontype.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "mp5.h"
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

namespace mp5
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

CMP5WeaponContext::CMP5WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerGun( std::move( layer ), MP5_CHAMBER, MP5_EJECTS_SHELLS, MP5_TRIGGER_MODES )
{
	m_iDefaultAmmo = MP5_DEFAULT_GIVE;
	m_iId = WEAPON_MP5NAVY;
	PrecacheMountZoom();	// P15db.5: the ACOG's zoom click event
	// sustained-fire accuracy: the defaults (1 % per round, 70 %, 1.5 s), no override named, so no SetSustainedAccuracy call
	m_usFireMP5 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "mp5" ));
}

int CMP5WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( MP5_AMMO );

	p->pszName = CLASSNAME_STR( MP5_CLASSNAME );
	p->pszAmmo1 = MP5_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = MP5_MAX_CLIP;	// 30; the chambered round makes it 31 after a tactical reload
	p->iSlot = 0;		// Primary slot, key 1
	p->iPosition = 16;	// the lowest free primary position (0-15 are taken; MAX_WEAPON_POSITIONS is 32 since P15au.2)
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = MP5_WEIGHT;
	return 1;
}

const char *CMP5WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( MP5_CODE, "dryfire" );
}

bool CMP5WeaponContext::Deploy()
{
	// P15p: the draw animation is picked from the named set (draw_initial / draw / draw_empty) and the wait before the weapon can fire is its length
	return DefaultDeploy( TF_WEAPON_MODEL( MP5_CODE, "v" ), MP5_P_MODEL, tf_weapon_anim::kFromSet, MP5_HOLD_EXT );
}

void CMP5WeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( MP5_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	FireRound( true );
}

void CMP5WeaponContext::FireBurstRound()
{
	if( Clip() <= 0 )	// the base ends the burst on an empty clip before calling; defensive
		return;
	FireRound( false );
}

// One round. first = the round of the pull; !first = a later burst round (BurstRoundSpread: the 1st round's cone plus its own sustained term, no kick), as the FAMAS G2
void CMP5WeaponContext::FireRound( bool first )
{
	const bool burst = GetTriggerMode() == tf_trigger::kBurst;
	SetClip( Clip() - 1 );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d mode=%s\n", Clip(), tf_trigger::ModeName( GetTriggerMode()));
#endif

	// P15p: one shoot animation; the round that empties the magazine plays shoot_empty (found by name)
	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also moves the reload block to the end of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;	// not suppressed
	player->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	player->m_iWeaponFlash = BRIGHT_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	const float flSpread = first ? ConsumeShotSpread( tf_accuracy::ModeForTrigger( *AccuracyProfile(), GetTriggerMode())) : BurstRoundSpread();
	// damage 26, range modifier 0.84, distance 8192, one hit (no wall penetration). [RGD] weapons.h:596-597, wpn_mp5navy.cpp:123
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, MP5_DISTANCE, flSpread, BULLET_PLAYER_9MM_MP5, seed );
	if( first )
		NoteShotResult( vecDir );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireMP5;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// P15p: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim)
	if( !first )
		return;

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( MP5_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	// CS KickBack with the counted shots including this one ([RGD] wpn_mp5navy.cpp). The punch is set, not added to a stale value
	const tf_accuracy::Movement mv = GetAccuracyMovement();
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const float flip = m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), 0.0f, 1.0f );
	tf_recoil::CsKickBack( mp5::KickFor( mv.onGround, mv.ducking, mv.speed2D ), m_accuracy.shots, flip, punch.x, punch.y, m_iKickDirection );
	m_pLayer->SetPlayerPunchangle( punch );

	if( burst )
	{
		StartBurst();	// last: it sets the 0.55 s burst cycle on the primary timer
		m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	}
}

float CMP5WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return MP5_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return MP5_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot: case Role::ShootEmpty:
		return MP5_SHOOT_ANIM_TIME;
	case Role::Reload:
		return MP5_RELOAD_ANIM_TIME;
	case Role::ReloadEmpty:
		return MP5_RELOAD_EMPTY_ANIM_TIME;
	case Role::Holster: case Role::HolsterEmpty:
		return MP5_HOLSTER_ANIM_TIME;
	default:
		return 0.0f;	// idle: none
	}
}

void CMP5WeaponContext::Reload()
{
	// With the chamber (P11f) a non-empty magazine fills to 30 + 1, an empty one to 30; reload / reload_empty, the time is the animation's length
	DefaultReload( MP5_MAX_CLIP, tf_weapon_anim::kFromSet, MP5_RELOAD_TIME );
}

void CMP5WeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15p: idle, or idle_empty while empty
}
