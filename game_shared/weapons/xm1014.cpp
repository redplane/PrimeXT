/*
xm1014.cpp - Tactical Force P14l: the XM1014 weapon context (CS 1.6 XM1014 semi-automatic shotgun)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "xm1014.h"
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

CXM1014WeaponContext::CXM1014WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), XM1014_CHAMBER, XM1014_EJECTS_SHELLS, XM1014_TRIGGER_MODES ),
	m_fReloadInterrupt( 0 )
{
	m_iDefaultAmmo = XM1014_DEFAULT_GIVE;	// P12m: the new-weapon grant is this full magazine plus XM1014_DEFAULT_CARRY reserve
	m_iId = WEAPON_XM1014;
	m_usFireXM1014 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "xm1014" ));
}

int CXM1014WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( XM1014_AMMO );

	p->pszName = CLASSNAME_STR( XM1014_CLASSNAME );
	p->pszAmmo1 = XM1014_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = XM1014_MAX_CLIP;
	p->iSlot = 0;		// Primary slot, key 1. [RGD] iSlot 0; position 9: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG, 5 AR-10, 6 MP7, 7 P90, 8 Dragunov
	p->iPosition = 9;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = XM1014_WEIGHT;
	return 1;
}

const char *CXM1014WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( XM1014_CODE, "dryfire" );	// the CS rifle/shotgun dry-fire click, [RGD] weapons.cpp:1638-1655
}

bool CXM1014WeaponContext::Deploy()
{
	if( !DefaultDeploy( TF_WEAPON_MODEL( XM1014_CODE, "v" ), XM1014_P_MODEL, XM1014_DRAW, XM1014_HOLD_EXT ))
		return false;

	m_fInSpecialReload = tf_shotgun_reload::kIdle;
	m_fReloadInterrupt = 0;
	// [RGD] weapons.cpp:1509-1510: next attack +0.75 s, idle +1.5 s
	const float now = m_pLayer->GetWeaponTimeBase( UsePredicting());
	m_flNextPrimaryAttack = now + XM1014_DEPLOY_DELAY;
	m_flNextSecondaryAttack = now + XM1014_DEPLOY_DELAY;
	m_flTimeWeaponIdle = now + XM1014_IDLE_AFTER_RELOAD;
	return true;
}

void CXM1014WeaponContext::Holster()
{
	// weapon switch, drop, death or give: the reload stops; shells already inserted stay in the clip
	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		ReloadLog( m_fInSpecialReload, tf_shotgun_reload::kIdle, m_fReloadInterrupt != 0 );
	m_fInSpecialReload = tf_shotgun_reload::kIdle;
	m_fReloadInterrupt = 0;
	CBaseWeaponContext::Holster();
}

void CXM1014WeaponContext::ReloadLog( int from, int to, bool interrupted ) const
{
#ifdef CLIENT_DLL
	if( m_pLayer->ShouldRunFuncs())
		gEngfuncs.Con_DPrintf( "TFRELOAD xm1014 %s->%s clip=%d reserve=%d interrupt=%d side=client\n", tf_shotgun_reload::PhaseName( from ),
			tf_shotgun_reload::PhaseName( to ), m_iClip, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ), interrupted ? 1 : 0 );
#else
	ALERT( at_aiconsole, "TFRELOAD xm1014 %s->%s clip=%d reserve=%d interrupt=%d side=server p=%d\n", tf_shotgun_reload::PhaseName( from ),
		tf_shotgun_reload::PhaseName( to ), m_iClip, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ), interrupted ? 1 : 0,
		m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif
}

void CXM1014WeaponContext::ApplyReload( const tf_shotgun_reload::Out &out, int fromPhase, bool interrupted )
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
	case Anim::Start: SendWeaponAnim( XM1014_START_RELOAD ); break;
	case Anim::Insert: SendWeaponAnim( XM1014_INSERT ); break;
	case Anim::After: SendWeaponAnim( XM1014_AFTER_RELOAD ); RetimeReloadPose( out.delay ); break;	// P13g: the gesture ends with the pump, whatever stopped the inserts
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

void CXM1014WeaponContext::ItemPostFrameBegin()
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
	in.maxClip = XM1014_MAX_CLIP;
	in.reserve = m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType );
	ApplyReload( Step( in, xm1014::kReloadTiming ), in.phase, in.interrupt || in.fireHeld );
}

void CXM1014WeaponContext::Reload()
{
	using namespace tf_shotgun_reload;
	// (P13g: the third-person reload pose, ref_/crouch_reload_shotgun, is started below and timed to the whole reload) a reload starts only from Idle, with room in the magazine, a reserve, and not during the pump cycle ([RGD] weapons.cpp:1582)
	if( m_fInSpecialReload != kIdle )
		return;
	if( !CanStart( m_iClip, XM1014_MAX_CLIP, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType )))
		return;
	// the deploy delay and the pump: the secondary timer. A dry click sets only the primary one, so R right after a dry click reloads at once (P12i A9);
	// the shot's pump is inside the shoot animation that the base class gate already waits for (P12i)
	if( !CanAttack( m_flNextSecondaryAttack ))
		return;

	ResetAccuracy( "reload" );
	m_fReloadInterrupt = 0;
	StartReloadPose( PlannedDuration( m_iClip, XM1014_MAX_CLIP, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ), xm1014::kReloadTiming ));	// P13g
	ApplyReload( Begin( xm1014::kReloadTiming ), kIdle, false );
}

float CXM1014WeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	return ( iAnim == XM1014_SHOOT1 || iAnim == XM1014_SHOOT2 ) ? XM1014_SHOOT_ANIM_TIME : 0.0f;
}

void CXM1014WeaponContext::WeaponIdle()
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
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 20.0f;	// [RGD] wpn_xm1014.cpp WeaponIdle: long idle
		SendWeaponAnim( XM1014_IDLE );
	}
}

void CXM1014WeaponContext::PrimaryAttack()
{
	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		return;	// defensive: a phase holds m_flNextPrimaryAttack, so this is not reached

	if( m_iClip <= 0 )
	{
		// one dry click per press. [RGD] wpn_xm1014.cpp: PlayEmptySound(), next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( XM1014_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click xm1014 (clip 0) latch=%d p=%d\n", m_fTriggerLatched, m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif
		return;
	}

	// P12i: Semi, one shot per click: the base class latches the trigger after every attack, so a held Fire does not repeat (CS repeats it)
	const float flSpread = ConsumeShotSpread( tf_accuracy::FireMode::Primary );
	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire xm1014 clip=%d p=%d\n", m_iClip, m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif

	const uint32_t seed = m_pLayer->GetRandomSeed() & 0x7FFF;
	const int anim = tf_shoot_anim::ChooseShootAnim( PlaysLastShotAnim(), LastShotAnim(), XM1014_SHOOT1 + m_pLayer->GetRandomInt( seed, 0, 1 ) );
	SendShootAnim( anim );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = LOUD_GUN_VOLUME;	// [RGD] wpn_xm1014.cpp:111-116
	player->m_iWeaponFlash = BRIGHT_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	Vector vecDir = m_pLayer->FireBullets( XM1014_PELLETS, vecSrc, aimMatrix, XM1014_DISTANCE, flSpread, BULLET_PLAYER_12GAUGE_XM1014, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( XM1014_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + XM1014_IDLE_AFTER_SHOT;	// [RGD] wpn_xm1014.cpp:167

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireXM1014;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// [RGD] wpn_xm1014.cpp:178-181: punch x -= rand(4..6) on the ground, rand(8..11) in the air (seed + 1)
	const bool onGround = ( m_pLayer->GetPlayerFlags() & FL_ONGROUND ) != 0;
	const int kick = m_pLayer->GetRandomInt( seed + 1, onGround ? XM1014_PUNCH_MIN : XM1014_PUNCH_AIR_MIN, onGround ? XM1014_PUNCH_MAX : XM1014_PUNCH_AIR_MAX );
	m_pLayer->AddPlayerPunchangle( (float)-kick, 0.0f, 0.0f );
}
