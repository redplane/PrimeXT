/*
scout.cpp - Tactical Force P15ap: the Steyr Scout weapon context (CS 1.6 Scout handling, one-level scope, AWP-like accuracy)
Every value is cited as [RGD] = ReGameDLL_CS 6433fac24380dde2b363daa3a0f168d11ff477be file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "scout.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_semiauto.h"
#include <utility>

#ifdef CLIENT_DLL
#include "hud.h"
#include "utils.h"
#else
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#endif

CScoutWeaponContext::CScoutWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CScopedWeaponContext( std::move( layer ), SCOUT_CHAMBER, SCOUT_EJECTS_SHELLS, SCOUT_TRIGGER_MODES ),
	m_kick{ 0.0f, 0.0f }
{
	m_iDefaultAmmo = SCOUT_DEFAULT_GIVE;
	m_iId = WEAPON_SCOUT;
	SetAccuracy( SCOUT_MAX_ACCURACY, SCOUT_MIN_ACCURACY, SCOUT_ACCURACY_DROP, SCOUT_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
	// sniper rule: all three sustained-fire values explicit (the defaults, human 2026-12-09); mirrored by a tf_accuracy::SustainedFor row
	m_usFireScout = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "scout" ));
}

int CScoutWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( SCOUT_AMMO );

	p->pszName = CLASSNAME_STR( SCOUT_CLASSNAME );
	p->pszAmmo1 = SCOUT_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = SCOUT_MAX_CLIP;
	p->iSlot = 0;		// Primary slot, key 1
	p->iPosition = 15;	// the last Primary position of the first 16 (MAX_WEAPON_POSITIONS is 32 since P15au.2: the MP5 is 16)
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = SCOUT_WEIGHT;
	return 1;
}

const char *CScoutWeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( SCOUT_CODE, "dryfire" );	// the CS rifle dry-fire click
}

bool CScoutWeaponContext::Deploy()
{
	// the draw animation is picked from the named set (draw_initial the first time, draw_empty when empty, else draw) and the wait before the
	// weapon can fire or scope is its length (the fallbacks are SCOUT_DRAW_ANIM_TIME and SCOUT_DRAW_INITIAL_ANIM_TIME)
	if( !DefaultDeploy( TF_WEAPON_MODEL( SCOUT_CODE, "v" ), SCOUT_P_MODEL, tf_weapon_anim::kFromSet, SCOUT_HOLD_EXT ))
		return false;

	ScopedDeploy();	// the FOV is untouched (Holster left it at 0)
	m_kick = tf_recoil::Kick{ 0.0f, 0.0f };	// a redeployed Scout never resumes an old kick
	return true;
}

void CScoutWeaponContext::Holster()
{
	m_kick = tf_recoil::Kick{ 0.0f, 0.0f };	// the leftover punch decays by the engine's normal rule
	CScopedWeaponContext::Holster();	// the zoom drop (logged), the resume flag
}

// while a kick runs, SET the view punch from the curve of the time since the shot (the shared accuracy clock). Setting, not
// adding, so a prediction re-run or a server correction cannot stack the kick. The roll (landing punch) is left alone.
void CScoutWeaponContext::UpdateKick()
{
	if( !tf_recoil::Active( m_kick ))
		return;

	const float t = m_accuracy.age;
	Vector punch = m_pLayer->GetPlayerPunchangle();
	const bool log = m_pLayer->ShouldRunFuncs() && SpreadLogOn();
	char line[160];
#ifdef CLIENT_DLL
	const char *side = "client";
#else
	const char *side = "server";
#endif
	if( t >= SCOUT_KICK_TIME )
	{
		punch.x = punch.y = 0.0f;
		m_kick = tf_recoil::Kick{ 0.0f, 0.0f };
		if( log )
		{
			sprintf_s( line, sizeof( line ), "TFKICK %s end t=%.3f\n", side, t );
			SpreadLogLine( line );
		}
	}
	else
	{
		tf_recoil::Offset( scout::kKick, m_kick, t, punch.x, punch.y );
		if( log )
		{
			sprintf_s( line, sizeof( line ), "TFKICK %s t=%.3f pitch=%.3f yaw=%.3f\n", side, t, punch.x, punch.y );
			SpreadLogLine( line );
		}
	}
	m_pLayer->SetPlayerPunchangle( punch );
}

void CScoutWeaponContext::ItemPostFrameBegin()
{
	UpdateKick();
	CScopedWeaponContext::ItemPostFrameBegin();	// the zoom resume once the bolt cycle is over
}

void CScoutWeaponContext::WriteNetExtra( WeaponNetExtra &out ) const
{
	CScopedWeaponContext::WriteNetExtra( out );
	out.fuser2 = m_kick.yaw;	// the running kick (exact: whole 1/128 degrees)
	out.fuser3 = m_kick.pitch;
}

void CScoutWeaponContext::ReadNetExtra( const WeaponNetExtra &in )
{
	CScopedWeaponContext::ReadNetExtra( in );
	m_kick.yaw = in.fuser2;
	m_kick.pitch = in.fuser3;
}

float CScoutWeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty:
		return SCOUT_DRAW_ANIM_TIME;
	case Role::DrawInitial:
		return SCOUT_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot:
		return SCOUT_SHOOT_ANIM_TIME;
	case Role::ShootEmpty:
		return SCOUT_SHOOT_EMPTY_ANIM_TIME;
	case Role::Reload:
		return SCOUT_RELOAD_ANIM_TIME;
	case Role::ReloadEmpty:
		return SCOUT_RELOAD_EMPTY_ANIM_TIME;
	default:
		return 0.0f;	// idle: none; holster: an unreadable model switches at once
	}
}

void CScoutWeaponContext::PrimaryAttack()
{
	if( Clip() <= 0 )
	{
		// one dry click per press, the zoom stays. [RGD] wpn_scout.cpp:132-146: PlayEmptySound(), next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( SCOUT_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );

	// the spread mode is taken BEFORE the unzoom, so a scoped shot uses the scoped tiers
	const bool zoomed = IsZoomed();	// P15de.1: zoomed through the mounted optic (a bare Scout never is)
	const float flSpread = ConsumeShotSpread();	// P15dg.2: the optic's bonus applies while zoomed (read before the bolt-action unzoom)

	ScopedShot();	// P15de.2: a zoomed shot drops the zoom and arms the resume with either optic (a bolt action)

	SetClip( Clip() - 1 );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d zoomed=%d\n", Clip(), zoomed ? 1 : 0 );
#endif

	const uint32_t seed = m_pLayer->GetRandomSeed();
	// P15aa: one shoot animation (the bolt cycle is in it); the round that empties the magazine plays shoot_empty (found by name)
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_scout.cpp:154
	player->m_iWeaponFlash = NORMAL_GUN_FLASH;	// [RGD] wpn_scout.cpp:154
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	// distance 8192, one hit (no wall penetration). [RGD] wpn_scout.cpp:165 FireBullets3( ..., 8192, 3, ... )
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, SCOUT_DISTANCE, flSpread, BULLET_PLAYER_762NATO_SCOUT, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( SCOUT_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireScout;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = ( Clip() == 0 ) ? 1 : 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// the kick comes after the bullet, so it never moves the shot that caused it. The yaw is drawn from the shot's seed
	// (same on both sides) and quantised to the networking step.
	m_kick = tf_recoil::Start( scout::kKick, m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), -1.0f, 1.0f ));
	if( m_pLayer->ShouldRunFuncs() && SpreadLogOn() )
	{
		char line[160];
#ifdef CLIENT_DLL
		sprintf_s( line, sizeof( line ), "TFKICK client start pitch=%.3f yaw=%.3f seed=%u\n", m_kick.pitch, m_kick.yaw, (unsigned)seed );
#else
		sprintf_s( line, sizeof( line ), "TFKICK server start pitch=%.3f yaw=%.3f seed=%u\n", m_kick.pitch, m_kick.yaw, (unsigned)seed );
#endif
		SpreadLogLine( line );
	}
	UpdateKick();	// writes the t = 0 value (0 degrees); the peak follows within 0.03 s
	// the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim)
}

void CScoutWeaponContext::Reload()
{
	// a reload that would add nothing (11 loaded, or no reserve) does nothing, and the zoom stays
	if( !tf_reload::CanReload( SCOUT_MAX_CLIP, SCOUT_CHAMBER, Clip(), ReserveAmmo()))
		return;

	ScopedReload();
	m_kick = tf_recoil::Kick{ 0.0f, 0.0f };	// the engine's punch decay takes the rest of the kick down smoothly
	DefaultReload( SCOUT_MAX_CLIP, tf_weapon_anim::kFromSet, SCOUT_RELOAD_TIME );	// reload / reload_empty, the time is the animation's length
}

void CScoutWeaponContext::WeaponIdle()
{
	ResetEmptySound();
	NamedWeaponIdle();	// P15aa: idle, or idle_empty while empty
}
