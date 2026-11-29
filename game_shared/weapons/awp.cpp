/*
awp.cpp - Tactical Force P11o: the AWP weapon context (CS 1.6 AWP handling, one-level scope)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "awp.h"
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

namespace
{
void ScopeLog( bool runs, const char *what, float fov )
{
	if( !runs )
		return;
#ifdef CLIENT_DLL
	gEngfuncs.Con_DPrintf( "TFSCOPE %s fov=%g side=client\n", what, fov );
#else
	ALERT( at_aiconsole, "TFSCOPE %s fov=%g side=server\n", what, fov );
#endif
}
}

CAWPWeaponContext::CAWPWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBaseWeaponContext( std::move( layer ), AWP_CHAMBER, AWP_EJECTS_SHELLS, AWP_TRIGGER_MODES ),
	m_fResumeZoom( 0 ),
	m_kick{ 0.0f, 0.0f }
{
	m_iDefaultAmmo = AWP_DEFAULT_GIVE;
	m_iId = WEAPON_AWP;
	m_usFireAWP = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "awp" ));
	m_usZoomAWP = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "awpzoom" ));
}

int CAWPWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( AWP_AMMO );

	p->pszName = CLASSNAME_STR( AWP_CLASSNAME );
	p->pszAmmo1 = AWP_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = AWP_MAX_CLIP;
	p->iSlot = 0;		// Primary slot, key 1. [RGD] wpn_awp.cpp iSlot 0 (iPosition 2 there; 1 here, position 0 is the dev-only primary)
	p->iPosition = 1;
	p->iFlags = 0;
	p->iId = m_iId;
	p->iWeight = AWP_WEIGHT;
	return 1;
}

const char *CAWPWeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( AWP_CODE, "dryfire" );	// the CS rifle dry-fire click, [RGD] weapons.cpp:1650
}

bool CAWPWeaponContext::IsZoomed() const
{
	return tf_scope::IsZoomedFov( m_pLayer->GetPlayerFOV());
}

float CAWPWeaponContext::GetSpeedPenalty() const
{
	return awp::SpeedPenaltyFor( IsZoomed());
}

bool CAWPWeaponContext::Deploy()
{
	if( !DefaultDeploy( TF_WEAPON_MODEL( AWP_CODE, "v" ), TF_WEAPON_MODEL( AWP_CODE, "p" ), AWP_DRAW, "bow" ))
		return false;

	m_fResumeZoom = 0;
	m_kick = tf_recoil::Kick{ 0.0f, 0.0f };	// P12g: a redeployed AWP never resumes an old kick
	// [RGD] wpn_awp.cpp Deploy: next primary +1.45 s, next secondary +1.0 s. The FOV is untouched (Holster left it at 0).
	const float now = m_pLayer->GetWeaponTimeBase( UsePredicting());
	m_pLayer->SetPlayerNextAttackTime( now + AWP_DEPLOY_SECONDARY );	// the draw animation is 1.03 s; the scope may be used after it
	m_flNextPrimaryAttack = now + AWP_DEPLOY_DELAY;
	m_flNextSecondaryAttack = now + AWP_DEPLOY_SECONDARY;
	m_flTimeWeaponIdle = now + 1.5f;
	return true;
}

void CAWPWeaponContext::Holster()
{
	m_kick = tf_recoil::Kick{ 0.0f, 0.0f };	// P12g: the leftover punch decays by the engine's normal rule
	if( IsZoomed())
		ScopeLog( m_pLayer->ShouldRunFuncs(), "zoom=0 (holster)", 0.0f );
	m_pLayer->SetPlayerFOV( 0.0f );
	m_fResumeZoom = 0;
	CBaseWeaponContext::Holster();
}

// P12g: while a kick runs, SET the view punch from the curve of the time since the shot (the shared accuracy clock). Setting, not
// adding, so a prediction re-run or a server correction cannot stack the kick. The roll (landing punch) is left alone.
void CAWPWeaponContext::UpdateKick()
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
	if( t >= AWP_KICK_TIME )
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
		tf_recoil::Offset( awp::kKick, m_kick, t, punch.x, punch.y );
		if( log )
		{
			sprintf_s( line, sizeof( line ), "TFKICK %s t=%.3f pitch=%.3f yaw=%.3f\n", side, t, punch.x, punch.y );
			SpreadLogLine( line );
		}
	}
	m_pLayer->SetPlayerPunchangle( punch );
}

void CAWPWeaponContext::ItemPostFrameBegin()
{
	UpdateKick();
	// resume the zoom once the bolt cycle is over (CS m_bResumeZoom). Reload, holster and deploy clear the flag.
	// P12i A12: not while a reload is queued or pending (the reload would drop the zoom again 0.46 s later: a flash). A queued reload that is
	// cancelled or does nothing leaves the flag set, so today's rules apply from the next frame.
	switch( awp::DecideZoomResume( m_fResumeZoom != 0, CanAttack( m_flNextPrimaryAttack ), m_fInReload != 0, ReloadPending()))
	{
	case awp::ZoomResume::Wait:
		break;
	case awp::ZoomResume::Drop:
		m_fResumeZoom = 0;
		break;
	case awp::ZoomResume::Resume:
		{
			const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_AWP );
			m_fResumeZoom = 0;
			if( scope )
			{
				m_pLayer->SetPlayerFOV( (float)scope->zoomFov );
				ScopeLog( m_pLayer->ShouldRunFuncs(), "resume", (float)scope->zoomFov );
			}
		}
		break;
	}
}

bool CAWPWeaponContext::ReloadPending()
{
	if( m_fReloadQueued )
		return true;
	return m_iClip == 0 && !( iFlags() & ITEM_FLAG_NOAUTORELOAD ) && m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType ) > 0;
}

float CAWPWeaponContext::FallbackShootAnimLength( int iAnim ) const
{
	return ( iAnim >= AWP_SHOOT1 && iAnim <= AWP_SHOOT3 ) ? AWP_SHOOT_ANIM_TIME : 0.0f;
}

void CAWPWeaponContext::PrimaryAttack()
{
	if( m_iClip <= 0 )
	{
		// one dry click per press, the zoom stays (OQ-W13). [RGD] wpn_awp.cpp: PlayEmptySound(), next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AWP_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click (clip 0) latch=%d\n", m_fTriggerLatched );
#endif
		return;
	}

	m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );

	// the spread mode is taken BEFORE the unzoom, so a scoped shot uses the scoped tiers
	const bool zoomed = IsZoomed();
	const tf_accuracy::FireMode mode = tf_scope::AccuracyMode( WEAPON_AWP, false, zoomed );
	const float flSpread = ConsumeShotSpread( mode );

	const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_AWP );
	if( zoomed && scope && scope->resumeAfterShot )
	{
		m_pLayer->SetPlayerFOV( 0.0f );
		m_fResumeZoom = 1;
		ScopeLog( m_pLayer->ShouldRunFuncs(), "zoom=0 (shot)", 0.0f );
	}

	m_iClip--;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire clip=%d zoomed=%d\n", m_iClip, zoomed ? 1 : 0 );
#endif

	const uint32_t seed = m_pLayer->GetRandomSeed();
	const int anim = AWP_SHOOT1 + m_pLayer->GetRandomInt( seed, 0, 2 );
	SendShootAnim( anim );	// P12i: also starts the reload block for the length of this animation

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;	// [RGD] wpn_awp.cpp AWPFire
	player->m_iWeaponFlash = NORMAL_GUN_FLASH;	// [RGD] wpn_awp.cpp AWPFire
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = m_pLayer->GetCameraOrientation();	// no autoaim (CS has none)

	// distance 8192, one hit (no wall penetration). [RGD] wpn_awp.cpp AWPFire FireBullets3( ..., 8192, 3, ... )
	Vector vecDir = m_pLayer->FireBullets( 1, vecSrc, aimMatrix, AWP_DISTANCE, flSpread, BULLET_PLAYER_338MAG, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( AWP_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireAWP;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// P12g A7: the kick comes after the bullet, so it never moves the shot that caused it. The yaw is drawn from the shot's seed
	// (same on both sides) and quantised to the networking step.
	m_kick = tf_recoil::Start( awp::kKick, m_pLayer->GetRandomFloat( tf_recoil::KickSeed( seed ), -1.0f, 1.0f ));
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

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 2.0f;	// [RGD] wpn_awp.cpp
}

void CAWPWeaponContext::SecondaryAttack()
{
	const tf_scope::ScopeDef *scope = tf_scope::GetScope( WEAPON_AWP );
	if( !scope )
		return;

	const float fov = tf_scope::ToggleFov( m_pLayer->GetPlayerFOV(), scope->zoomFov );
	m_pLayer->SetPlayerFOV( fov );
	m_fResumeZoom = 0;	// a manual toggle cancels a pending resume
	ScopeLog( m_pLayer->ShouldRunFuncs(), fov > 0.0f ? "zoom=1" : "zoom=0", fov );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usZoomAWP;
	params.delay = 0.0f;
	params.origin = m_pLayer->GetGunPosition();
	params.angles = m_pLayer->GetCameraOrientation().GetAngles();
	params.fparam1 = 0.0f;
	params.fparam2 = 0.0f;
	params.iparam1 = 0;
	params.iparam2 = 0;
	params.bparam1 = fov > 0.0f ? 1 : 0;
	params.bparam2 = 0;	// not a fire event: no shell flag
	if( m_pLayer->ShouldRunFuncs())
		m_pLayer->PlaybackWeaponEvent( params );

	m_flNextSecondaryAttack = m_pLayer->GetWeaponTimeBase( UsePredicting()) + tf_scope::kToggleDelay;	// [RGD] wpn_awp.cpp:92
}

void CAWPWeaponContext::Reload()
{
	// a reload with a full magazine or no reserve does nothing, and the zoom stays
	if( !tf_reload::CanReload( AWP_MAX_CLIP, AWP_CHAMBER, m_iClip, m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType )))
		return;

	if( IsZoomed())
	{
		m_pLayer->SetPlayerFOV( 0.0f );
		ScopeLog( m_pLayer->ShouldRunFuncs(), "zoom=0 (reload)", 0.0f );
	}
	m_fResumeZoom = 0;
	m_kick = tf_recoil::Kick{ 0.0f, 0.0f };	// P12g: the engine's punch decay takes the rest of the kick down smoothly
	DefaultReload( AWP_MAX_CLIP, AWP_RELOAD, AWP_RELOAD_TIME );
}

void CAWPWeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting()))
		return;

	if( m_iClip != 0 )
	{
		m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting()) + 60.0f;	// [RGD] wpn_awp.cpp WeaponIdle
		SendWeaponAnim( AWP_IDLE );
	}
}
