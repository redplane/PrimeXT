/*
tf_scoped_weapon.cpp - Tactical Force P12q: the shared scoped-weapon behaviour (see tf_scoped_weapon.h)
Moved unchanged from CAWPWeaponContext (P11o scope, P12i A12 resume rule); the log lines keep their text.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_scoped_weapon.h"
#include "weapons/tf_weapon_assets.h"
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

CScopedWeaponContext::CScopedWeaponContext( std::unique_ptr<IWeaponLayer> &&layer, bool canChamberRound, bool ejectsShells, tf_trigger::ModeDef modes ) :
	CBasePlayerGun( std::move( layer ), canChamberRound, ejectsShells, modes ),
	m_fResumeZoom( 0 ),
	m_fMissingRowLogged( false )
{
	m_usScopeZoom = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "scopezoom" ));
}

void CScopedWeaponContext::ScopeLog( bool runs, const char *what, float fov )
{
	if( !runs )
		return;
#ifdef CLIENT_DLL
	gEngfuncs.Con_DPrintf( "TFSCOPE %s fov=%g side=client\n", what, fov );
#else
	ALERT( at_aiconsole, "TFSCOPE %s fov=%g side=server\n", what, fov );
#endif
}

const tf_scope::ScopeDef *CScopedWeaponContext::Scope() const
{
	const tf_scope::ScopeDef *row = tf_scope::GetScope( m_iId );
	if( !row && !m_fMissingRowLogged )
	{
		m_fMissingRowLogged = true;
#ifdef CLIENT_DLL
		gEngfuncs.Con_DPrintf( "TFSCOPE no scope row for weapon id=%d (behaves unscoped)\n", m_iId );
#else
		ALERT( at_aiconsole, "TFSCOPE no scope row for weapon id=%d (behaves unscoped)\n", m_iId );
#endif
	}
	return row;
}

bool CScopedWeaponContext::IsZoomed() const
{
	return tf_scope::IsZoomedFov( m_pLayer->GetPlayerFOV());
}

bool CScopedWeaponContext::IsAimingScoped() const
{
	return IsZoomed() || m_fResumeZoom != 0;
}

void CScopedWeaponContext::OnHolsterStart()
{
	// P15ce.5: StartHolster is about to play holster / holster_empty: the zoom goes now (FOV 0, scope overlay and hidden view model with it), not when the wait is over,
	// and a pending re-zoom after a bolt cycle must not fire during the holster. No zoom click for this drop, as for the holster and reload drops.
	if( IsZoomed())
		ScopeLog( m_pLayer->ShouldRunFuncs(), "zoom=0 (holster start)", 0.0f );
	m_pLayer->SetPlayerFOV( 0.0f );
	m_fResumeZoom = 0;
	CBasePlayerGun::OnHolsterStart();
}

void CScopedWeaponContext::Holster()
{
	if( IsZoomed())
		ScopeLog( m_pLayer->ShouldRunFuncs(), "zoom=0 (holster)", 0.0f );
	m_pLayer->SetPlayerFOV( 0.0f );
	m_fResumeZoom = 0;
	CBaseWeaponContext::Holster();
}

void CScopedWeaponContext::ScopedDeploy()
{
	m_fResumeZoom = 0;
}

bool CScopedWeaponContext::ScopedShot()
{
	const bool zoomed = IsZoomed();
	const tf_scope::ScopeDef *scope = Scope();
	if( zoomed && scope && scope->resumeAfterShot )
	{
		m_pLayer->SetPlayerFOV( 0.0f );
		m_fResumeZoom = 1;
		ScopeLog( m_pLayer->ShouldRunFuncs(), "zoom=0 (shot)", 0.0f );
	}
	return zoomed;
}

void CScopedWeaponContext::ScopedReload()
{
	if( IsZoomed())
	{
		m_pLayer->SetPlayerFOV( 0.0f );
		ScopeLog( m_pLayer->ShouldRunFuncs(), "zoom=0 (reload)", 0.0f );
	}
	m_fResumeZoom = 0;
}

void CScopedWeaponContext::ItemPostFrameBegin()
{
	// resume the zoom once the bolt cycle is over (CS m_bResumeZoom). Reload, holster and deploy clear the flag.
	// P12i A12: not while a reload is queued or pending (the reload would drop the zoom again 0.46 s later: a flash). A queued reload that is
	// cancelled or does nothing leaves the flag set, so today's rules apply from the next frame.
	switch( tf_scope::DecideZoomResume( m_fResumeZoom != 0, CanAttack( m_flNextPrimaryAttack ), m_fInReload != 0, ReloadPending()))
	{
	case tf_scope::ZoomResume::Wait:
		break;
	case tf_scope::ZoomResume::Drop:
		m_fResumeZoom = 0;
		break;
	case tf_scope::ZoomResume::Resume:
		{
			const tf_scope::ScopeDef *scope = Scope();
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

bool CScopedWeaponContext::ReloadPending()
{
	if( m_fReloadQueued )
		return true;
	// P15k: only an owner whose empty weapon reloads by itself (a bot) has a reload coming; a player reloads by hand, so the zoom resumes
	return Clip() == 0 && m_pLayer->GetOwnerEmptyWeaponPolicy().autoReload && !( iFlags() & ITEM_FLAG_NOAUTORELOAD ) && ReserveAmmo() > 0;
}

void CScopedWeaponContext::SecondaryAttack()
{
	const tf_scope::ScopeDef *scope = Scope();
	if( !scope )
		return;

	const float fov = tf_scope::ToggleFov( m_pLayer->GetPlayerFOV(), scope->zoomFov );
	m_pLayer->SetPlayerFOV( fov );
	m_fResumeZoom = 0;	// a manual toggle cancels a pending resume
	ScopeLog( m_pLayer->ShouldRunFuncs(), fov > 0.0f ? "zoom=1" : "zoom=0", fov );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usScopeZoom;
	params.delay = 0.0f;
	params.origin = m_pLayer->GetGunPosition();
	params.angles = m_pLayer->GetCameraOrientation().GetAngles();
	params.fparam1 = 0.0f;
	params.fparam2 = 0.0f;
	params.iparam1 = m_iId;	// P12q: the click sound comes from this weapon's row
	params.iparam2 = 0;
	params.bparam1 = fov > 0.0f ? 1 : 0;
	params.bparam2 = 0;	// not a fire event: no shell flag
	if( m_pLayer->ShouldRunFuncs())
		m_pLayer->PlaybackWeaponEvent( params );

	m_flNextSecondaryAttack = m_pLayer->GetWeaponTimeBase( UsePredicting()) + tf_scope::kToggleDelay;	// [RGD] wpn_awp.cpp:92
}
