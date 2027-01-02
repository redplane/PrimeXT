/*
tf_scoped_weapon.h - Tactical Force P12q: the shared scoped-weapon behaviour (compiled into both DLLs)
Everything the AWP does while zoomed lives here: one zoom level, the toggle, the zoom dropped by a holster / a reload start, the drop and
resume after a scoped shot, the zoom click event and the resume flag networked in weapon_data_t.iuser3. A scoped weapon derives from this
class and is described by one tf_scope row (FOV, reticle, click sound, resume rule, accuracy rule). The overlay, the blur, the hidden view
model and the hidden crosshairs read the same row on the client.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapons/tf_gun_weapon.h"
#include "weapon_layer.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_trigger_mode.h"
#include <memory>

// P15db.5: the zoom operations, shared by CScopedWeaponContext (the AWP, AUG A3 ...) and by a gun with a mounted scope (the ACOG): one mechanism, the log lines keep their text
namespace tf_scope_zoom
{
bool IsZoomed( const CBaseWeaponContext &w );	// tf_scope::IsZoomedFov( player FOV )
void Log( bool runs, const char *what, float fov );	// the TFSCOPE line
// one level toggle: FOV, the log, the scopezoom event (iparam1 = weapon id, iparam2 = the Scope item code, 0 for a scoped weapon), next secondary + tf_scope::kToggleDelay; returns the new FOV
float Toggle( CBaseWeaponContext &w, const tf_scope::ScopeDef &row, unsigned short zoomEvent, int itemCode );
void Drop( CBaseWeaponContext &w, const char *why );	// FOV 0; logged "zoom=0 (<why>)" only when it was zoomed
}

class CScopedWeaponContext : public CBasePlayerGun
{
public:
	CScopedWeaponContext() = delete;
	CScopedWeaponContext( std::unique_ptr<IWeaponLayer> &&layer, bool canChamberRound, bool ejectsShells, tf_trigger::ModeDef modes );
	~CScopedWeaponContext() = default;

	const tf_scope::ScopeDef *Scope() const;	// P15de.1: ScopeFor( m_iId, ScopeItem()): the own row or the mounted optic's; nullptr = a bare gun (no zoom)
	bool IsAimingScoped() const override;	// P12z: IsZoomed() || m_fResumeZoom: the shouldered pose stays through the bolt cycle
	bool IsZoomed() const;				// tf_scope::IsZoomedFov( player FOV )
	bool SlowsAsZoomed() const override { return IsZoomed(); }	// P15dd.2: the shared zoomed speed rule (Scout, AR-10, Dragunov, AUG A3, AWP)
	void Holster() override;			// zoom 0 (logged when zoomed), resume 0, then CBaseWeaponContext::Holster()
	void OnHolsterStart() override;		// P15ce.5: the holster animation starts: zoomed -> FOV 0 (TFSCOPE "zoom=0 (holster start)"), resume 0, so the holster is seen
	void SecondaryAttack() override;		// one zoom level toggle, resume 0, the scopezoom event, next secondary + tf_scope::kToggleDelay
	void ItemPostFrameBegin() override;		// the zoom resume rule (tf_scope::DecideZoomResume)
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_fResumeZoom; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_fResumeZoom = in.iuser3; }

	int m_fResumeZoom;				// 0 = none; else the zoom level (1 or 2, P15df.1) to return to when the next shot is allowed (networked in weapon_data_t.iuser3)

protected:
	void ScopedDeploy();				// after DefaultDeploy: resume 0 (Holster left the FOV at 0)
	bool ScopedShot();				// after ConsumeShotSpread, before the bullet: zoomed && tf_scope::ResumesAfterShot -> FOV 0, resume 1; returns "was zoomed"
	void ScopedReload();				// once a reload is certain to start: FOV 0 (logged when zoomed), resume 0
	bool ReloadPending();				// P12i A12: a reload is queued, or the magazine is empty with reserve
	static void ScopeLog( bool runs, const char *what, float fov ) { tf_scope_zoom::Log( runs, what, fov ); }	// the TFSCOPE line

	uint16_t m_usScopeZoom;				// events/scopezoom.sc

private:
	mutable bool m_fMissingRowLogged;
};
