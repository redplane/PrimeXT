/*
m3.cpp - Tactical Force P12d: the M3 weapon context (CS 1.6 M3 pump shotgun)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "m3.h"
#include "weapons/tf_ammo.h"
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

CM3WeaponContext::CM3WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), M3_CHAMBER, M3_EJECTS_SHELLS, M3_TRIGGER_MODES ),
	m_fReloadInterrupt( 0 )
{
	m_iDefaultAmmo = M3_DEFAULT_GIVE;	// P12m: the new-weapon grant is this full magazine plus M3_DEFAULT_CARRY reserve
	m_iId = WEAPON_M3;
	m_usFireM3 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "m3" ));
}

int CM3WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( M3_AMMO );

	p->pszName = CLASSNAME_STR( M3_CLASSNAME );
	p->pszAmmo1 = M3_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = M3_MAX_CLIP;
	p->iSlot = 0;		// Primary slot, key 1. [RGD] iSlot 0 (iPosition 5 there; 2 here: 0 is the dev primary, 1 the AWP)
	p->iPosition = 2;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = M3_WEIGHT;
	return 1;
}

const char *CM3WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( M3_CODE, "dryfire" );	// the CS rifle/shotgun dry-fire click, [RGD] weapons.cpp:1638-1655
}

bool CM3WeaponContext::Deploy()
{
	if( !DefaultDeploy( TF_WEAPON_MODEL( M3_CODE, "v" ), M3_P_MODEL, M3_DRAW, M3_HOLD_EXT ))
		return false;

	m_fInSpecialReload = tf_shotgun_reload::kIdle;
	m_fReloadInterrupt = 0;
	// [RGD] weapons.cpp:1509-1510: next attack +0.75 s, idle +1.5 s
	const float now = m_pLayer->GetWeaponTimeBase( UsePredicting());
	m_flNextPrimaryAttack = now + M3_DEPLOY_DELAY;
	m_flNextSecondaryAttack = now + M3_DEPLOY_DELAY;
	m_flTimeWeaponIdle = now + 1.5f;
	return true;
}

void CM3WeaponContext::Holster()
{
	// weapon switch, drop, death or give: the reload stops; shells already inserted stay in the clip
	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		ReloadLog( m_fInSpecialReload, tf_shotgun_reload::kIdle, m_fReloadInterrupt != 0 );
	m_fInSpecialReload = tf_shotgun_reload::kIdle;
	m_fReloadInterrupt = 0;
	CBaseWeaponContext::Holster();
}

void CM3WeaponContext::ReloadLog( int from, int to, bool interrupted ) const
{
#ifdef CLIENT_DLL
	if( m_pLayer->ShouldRunFuncs())
		gEngfuncs.Con_DPrintf( "TFRELOAD m3 %s->%s clip=%d reserve=%d interrupt=%d side=client\n", tf_shotgun_reload::PhaseName( from ),
			tf_shotgun_reload::PhaseName( to ), m_iClip, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ), interrupted ? 1 : 0 );
#else
	ALERT( at_aiconsole, "TFRELOAD m3 %s->%s clip=%d reserve=%d interrupt=%d side=server p=%d\n", tf_shotgun_reload::PhaseName( from ),
		tf_shotgun_reload::PhaseName( to ), m_iClip, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ), interrupted ? 1 : 0,
		m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif
}

void CM3WeaponContext::ApplyReload( const tf_shotgun_reload::Out &out, int fromPhase, bool interrupted )
{
	using namespace tf_shotgun_reload;
	const float now = m_pLayer->GetWeaponTimeBase( UsePredicting());

	if( out.addShell )
	{
		m_iClip++;
		m_pLayer->SetPlayerAmmo( m_iPrimaryAmmoType, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ) - 1 );
	}

	switch( out.anim )
	{
	case Anim::Start: SendWeaponAnim( M3_START_RELOAD ); break;
	case Anim::Insert: SendWeaponAnim( M3_INSERT ); break;
	case Anim::After: SendWeaponAnim( M3_AFTER_RELOAD ); RetimeReloadPose( out.delay ); break;	// P13g: the gesture ends with the pump, whatever stopped the inserts
	case Anim::None: break;
	}

	if( out.anim != Anim::None )
	{
		m_flTimeWeaponIdle = now + out.delay;
		if( out.setsAttackTime )
		{
			m_flNextPrimaryAttack = now + out.delay;
			m_flNextSecondaryAttack = now + out.delay;
		}
	}
	else if( fromPhase == kAfter && out.phase == kIdle )
		m_flTimeWeaponIdle = now + out.delay;	// after_reload is over: the idle animation comes 1.5 s later; a press fires at once

	if( out.holdLatch )
		m_fTriggerLatched = 1;	// the base clears it on the first frame Fire is up, so a fresh press is needed

	m_fReloadInterrupt = out.interrupt ? 1 : 0;
	m_fInSpecialReload = out.phase;
	if( out.phase != fromPhase || out.addShell )
		ReloadLog( fromPhase, out.phase, interrupted );
}

void CM3WeaponContext::ItemPostFrameBegin()
{
	using namespace tf_shotgun_reload;
	if( m_fInSpecialReload == kIdle )
		return;

	In in;
	in.phase = m_fInSpecialReload;
	in.interrupt = m_fReloadInterrupt != 0;
	in.fireHeld = m_pLayer->CheckPlayerButtonFlag( IN_ATTACK );
	in.phaseDone = CanAttack( m_flTimeWeaponIdle );
	in.clip = m_iClip;
	in.maxClip = M3_MAX_CLIP;
	in.reserve = m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType );
	ApplyReload( Step( in, m3::kReloadTiming ), in.phase, in.interrupt || in.fireHeld );
}

void CM3WeaponContext::Reload()
{
	using namespace tf_shotgun_reload;
	// (P13g: the third-person reload pose, ref_/crouch_reload_shotgun, is started below and timed to the whole reload) a reload starts only from Idle, with room in the magazine, a reserve, and not during the pump cycle ([RGD] weapons.cpp:1582)
	if( m_fInSpecialReload != kIdle )
		return;
	if( !CanStart( m_iClip, M3_MAX_CLIP, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType )))
		return;
	// the deploy delay and the pump: the secondary timer. A dry click sets only the primary one, so R right after a dry click reloads at once (P12i A9);
	// the shot's pump is inside the shoot animation that the base class gate already waits for (P12i)
	if( !CanAttack( m_flNextSecondaryAttack ))
		return;

	ResetAccuracy( "reload" );
	m_fReloadInterrupt = 0;
	StartReloadPose( PlannedDuration( m_iClip, M3_MAX_CLIP, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ), m3::kReloadTiming ));	// P13g
	ApplyReload( Begin( m3::kReloadTiming ), kIdle, false );
}

float CM3WeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	return ( iAnim == M3_SHOOT1 || iAnim == M3_SHOOT2 ) ? M3_SHOOT_ANIM_TIME : 0.0f;
}

void CM3WeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( HoldsLastShotPose())	// P14i: the last-shot pose stays until reload or switch
		return;

	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		return;	// the reload drives the animations and the idle time
	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	if( m_iClip != 0 )
	{
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 20.0f;	// [RGD] wpn_m3.cpp WeaponIdle: long idle
		SendWeaponAnim( M3_IDLE );
	}
}

void CM3WeaponContext::PrimaryAttack()
{
	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		return;	// defensive: a phase holds m_flNextPrimaryAttack, so this is not reached

	if( m_iClip <= 0 )
	{
		// one dry click per press. [RGD] wpn_m3.cpp: PlayEmptySound(), next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( M3_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click m3 (clip 0) latch=%d p=%d\n", m_fTriggerLatched, m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif
		return;
	}

	// P12i: Semi, one shot per click: the base class latches the trigger after every attack, so a held Fire does not repeat (CS repeats it)
	const float flSpread = ConsumeShotSpread( tf_accuracy::FireMode::Primary );
	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire m3 clip=%d p=%d\n", m_iClip, m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif

	const uint32_t seed = m_pLayer->GetRandomSeed() & 0x7FFF;
	const int anim = tf_shoot_anim::ChooseShootAnim( PlaysLastShotAnim(), LastShotAnim(), M3_SHOOT1 + m_pLayer->GetRandomInt( seed, 0, 1 ) );
	SendShootAnim( anim );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = LOUD_GUN_VOLUME;	// [RGD] wpn_m3.cpp:111-116
	player->m_iWeaponFlash = BRIGHT_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	Vector vecDir = m_pLayer->FireBullets( M3_PELLETS, vecSrc, aimMatrix, M3_DISTANCE, flSpread, BULLET_PLAYER_12GAUGE, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( M3_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + ( m_iClip > 0 ? 2.5f : M3_CYCLE_TIME );	// [RGD] wpn_m3.cpp:162-169

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireM3;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// [RGD] wpn_m3.cpp:178-181: punch x -= rand(4..6) on the ground, rand(8..11) in the air (seed + 1)
	const bool onGround = ( m_pLayer->GetPlayerFlags() & FL_ONGROUND ) != 0;
	const int kick = m_pLayer->GetRandomInt( seed + 1, onGround ? M3_PUNCH_MIN : M3_PUNCH_AIR_MIN, onGround ? M3_PUNCH_MAX : M3_PUNCH_AIR_MAX );
	m_pLayer->AddPlayerPunchangle( (float)-kick, 0.0f, 0.0f );
}
