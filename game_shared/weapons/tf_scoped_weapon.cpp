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

void tf_scope_zoom::Log( bool runs, const char *what, float fov )
{
	if( !runs )
		return;
#ifdef CLIENT_DLL
	gEngfuncs.Con_DPrintf( "TFSCOPE %s fov=%g side=client\n", what, fov );
#else
	ALERT( at_aiconsole, "TFSCOPE %s fov=%g side=server\n", what, fov );
#endif
}

bool tf_scope_zoom::IsZoomed( const CBaseWeaponContext &w )
{
	return tf_scope::IsZoomedFov( w.m_pLayer->GetPlayerFOV());
}

float tf_scope_zoom::Toggle( CBaseWeaponContext &w, const tf_scope::ScopeDef &scope, unsigned short zoomEvent, int itemCode )
{
	const float fov = tf_scope::NextFov( scope, w.m_pLayer->GetPlayerFOV());	// P15df.1: the 16x has two levels; a one-level row is exactly the old toggle
	w.m_pLayer->SetPlayerFOV( fov );
	Log( w.m_pLayer->ShouldRunFuncs(), fov > 0.0f ? ( tf_scope::LevelOf( scope, fov ) == 2 ? "zoom=2" : "zoom=1" ) : "zoom=0", fov );

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = zoomEvent;
	params.delay = 0.0f;
	params.origin = w.m_pLayer->GetGunPosition();
	params.angles = w.m_pLayer->GetCameraOrientation().GetAngles();
	params.fparam1 = 0.0f;
	params.fparam2 = 0.0f;
	params.iparam1 = w.m_iId;	// P12q: the click sound comes from this weapon's row (P15db.5: a mounted scope's row through iparam2)
	params.iparam2 = itemCode;
	params.bparam1 = fov > 0.0f ? 1 : 0;
	params.bparam2 = 0;	// not a fire event: no shell flag
	if( w.m_pLayer->ShouldRunFuncs())
		w.m_pLayer->PlaybackWeaponEvent( params );

	w.m_flNextSecondaryAttack = w.m_pLayer->GetWeaponTimeBase( w.UsePredicting()) + tf_scope::kToggleDelay;	// [RGD] wpn_awp.cpp:92
	return fov;
}

void tf_scope_zoom::Drop( CBaseWeaponContext &w, const char *why )
{
	if( IsZoomed( w ))
	{
		char what[48];
		snprintf( what, sizeof( what ), "zoom=0 (%s)", why );
		Log( w.m_pLayer->ShouldRunFuncs(), what, 0.0f );
	}
	w.m_pLayer->SetPlayerFOV( 0.0f );
}

const tf_scope::ScopeDef *CScopedWeaponContext::Scope() const
{
	// P15de.1: the weapon's own row (AR-10, Dragunov) or the row of its mounted optic (the AUG A3, the Scout, the AWP); a bare gun has none and that is normal
	const tf_scope::ScopeDef *row = tf_scope::ScopeFor( m_iId, ScopeItem());
	if( !row && ScopeItem() != tf_weapon_attach::ItemId::None && !m_fMissingRowLogged )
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
	// P15de.1: a bare AUG A3, Scout or AWP (no row) is never zoomed, whatever FOV is left
	return tf_scope::ScopeFor( m_iId, ScopeItem()) != nullptr && tf_scope::IsZoomedFov( m_pLayer->GetPlayerFOV());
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
	if( zoomed && scope && tf_scope::ResumesAfterShot( m_iId, ScopeItem()))	// P15de.2: own row, or any optic on a bolt action (Scout, AWP)
	{
		m_fResumeZoom = tf_scope::LevelOf( *scope, m_pLayer->GetPlayerFOV());	// P15df.1: the level to return to after the bolt (1 or 2)
		if( m_fResumeZoom <= 0 )
			m_fResumeZoom = 1;
		m_pLayer->SetPlayerFOV( 0.0f );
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
			const int level = m_fResumeZoom;
			m_fResumeZoom = 0;
			if( scope )
			{
				const float fov = (float)tf_scope::LevelFov( *scope, level );	// P15df.1: back to the level the shot left
				m_pLayer->SetPlayerFOV( fov );
				ScopeLog( m_pLayer->ShouldRunFuncs(), "resume", fov );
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

	m_fResumeZoom = 0;	// a manual toggle cancels a pending resume
	tf_scope_zoom::Toggle( *this, *scope, m_usScopeZoom, (int)ScopeItem());	// P15de.1: the click of the mounted optic (0 = the own row)
}
