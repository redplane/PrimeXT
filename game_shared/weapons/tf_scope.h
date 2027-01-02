/*
tf_scope.h - Tactical Force P11o: scope data (pure, compiled into both DLLs)
A scoped weapon is one row in kScopes. Nothing else keys on a weapon id: the client overlay, the view model gate, the
crosshair and the accuracy mode all read the row through GetScope().

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_accuracy.h"
#include "weapons/tf_weapon_attach.h"

namespace tf_scope
{
struct ScopeDef
{
	int weaponId;
	int zoomFov;			// the single zoom level, degrees (AWP 40, OQ-W1)
	bool hideViewModelZoomed;	// the v_ model is not drawn while zoomed (human requirement)
	bool resumeAfterShot;		// fire unzooms; re-zoom when the next shot is allowed (CS m_bResumeZoom, OQ-W2)
	float blurTapPx;		// moving blur: pixels per gaussian tap at 1080 lines (OQ-W7)
	// P12q, appended (the AWP initializer and the P11o self-test stay valid)
	bool zoomSelectsTier;		// AccuracyMode: zoomed -> Primary, else Secondary (snipers); false = the weapon chooses its own tier (AUG: by firing mode)
	const char *reticleSprite;	// "sprites/weapons/<code>/scope_<code>.spr", decoded by the overlay
	const char *zoomSound;		// TF_WEAPON_SOUND( code, "zoom" ), played by events/scopezoom.sc
	// P15df.1, appended (every earlier initializer stays valid: a missing trailing member is 0)
	int zoomFov2;			// the second zoom level, degrees, below zoomFov; 0 = one level (the 16x: 40, then 20)
};

constexpr int kScope16xFov = 40;	// P15df.1: the 16x cycles FOV 40, then FOV 20, then off
constexpr int kScope16xFov2 = 20;

// P12i A12 rule, moved here from awp.h (unchanged): what the zoom resume does this frame. pending: the resume flag; cycleOver: the next
// shot is allowed; inReload: m_fInReload; reloadPending: a reload is queued, or the magazine is empty with reserve (the reload would
// drop the zoom again: a flash)
enum class ZoomResume { Wait, Resume, Drop };
constexpr ZoomResume DecideZoomResume( bool pending, bool cycleOver, bool inReload, bool reloadPending )
{
	if( !pending || !cycleOver )
		return ZoomResume::Wait;
	if( reloadPending )
		return ZoomResume::Wait;
	return inReload ? ZoomResume::Drop : ZoomResume::Resume;
}

constexpr float kSteadySpeed = 10.0f;	// u/s; [RGD] wpn_awp.cpp:105 (the "> 10" moving tier). OQ-W6
constexpr float kBlurFadeTime = 0.15f;	// s, the blur fades in and out over this time
constexpr float kToggleDelay = 0.3f;	// [RGD] wpn_awp.cpp:92

const ScopeDef *GetScope( int weaponId );		// nullptr = the weapon has no scope of its own (P15df.3: every real weapon; only the test-build meter has a row)
bool IsZoomedFov( float fov );				// true when 0 < fov < 90 (0 = default FOV); NaN -> false
float ToggleFov( float currentFov, int zoomFov );	// zoomed -> 0; otherwise -> zoomFov (one level, no second step)
// P15df.1: the levels of a row (pure rules, no engine calls)
int LevelCount( const ScopeDef &s );			// 2 when zoomFov2 > 0, else 1
int LevelFov( const ScopeDef &s, int level );		// level 1 -> zoomFov, 2 -> zoomFov2 (a one-level row gives zoomFov); anything else 0
int LevelOf( const ScopeDef &s, float fov );		// 0 when not a zoomed FOV; with two levels 2 at or below the midpoint of the two FOVs, else 1; one level: 1
float NextFov( const ScopeDef &s, float currentFov );	// the right-button cycle: off -> level 1 -> level 2 -> off (a one-level row: exactly ToggleFov)
// P15db.5 / P15de.1: the scope row of the weapon in hand with its Scope item: the weapon's own row when it has one (AR-10, Dragunov), else the item's own row (ItemScope)
const ScopeDef *ScopeFor( int weaponId, tf_weapon_attach::ItemId item );
const ScopeDef *ItemScope( tf_weapon_attach::ItemId item );	// P15de.1: the optic's own zoom row (the ACOG: FOV 55, the 8x: FOV 40); nullptr for None
// P15dg.1: the accuracy bonus of an optic while zoomed (ItemScopeDef::accuracy). A gun with a scope row of its own (only the test-build meter, which fires no bullet) counts as the ACOG.
constexpr tf_accuracy::Optic kOwnScopeOptic = { 10.0f, 0.20f };
tf_accuracy::Optic OpticFor( int weaponId, tf_weapon_attach::ItemId item );	// own row -> kOwnScopeOptic; else the item's row (ACOG 10 / 20 %, 8x 15 / 30 %, 16x 20 / 40 %); else kNoOptic
bool IsBoltActionMount( int weaponId );			// P15de.1: the AWP and the Scout (no scope row, the bolt-action optic rules): a zoomed shot drops the zoom until the bolt is over
bool IsZoomTierMount( int weaponId );			// P15df.2 / P15df.3: the AWP, the Scout, the AR-10 and the Dragunov: no scope row; the mounted optic's zoom selects the accuracy tier
bool TierFollowsZoom( int weaponId, tf_weapon_attach::ItemId item );	// zoomed -> Primary tier, else Secondary: the own row's flag, or a zoom-tier gun (AWP, Scout, AR-10) with any optic
bool ResumesAfterShot( int weaponId, tf_weapon_attach::ItemId item );	// the own row's flag; P15de.2: a bolt action (AWP, Scout) with any optic; else false (the zoom stays while firing)
tf_accuracy::FireMode AccuracyModeFor( int weaponId, tf_weapon_attach::ItemId item, bool secondaryHeld, bool zoomed );
int Count( void );					// P12q: rows
const ScopeDef &At( int index );			// P12q: 0 <= index < Count()
bool IsValidRow( const ScopeDef &s );			// 0 < zoomFov < 90, blurTapPx > 0, hideViewModelZoomed, reticleSprite and zoomSound non-empty, zoomFov2 0 or 0 < zoomFov2 < zoomFov
tf_accuracy::FireMode AccuracyMode( int weaponId, bool secondaryHeld, bool zoomed );
	// a scoped weapon whose row has zoomSelectsTier: zoomed -> Primary (scoped tiers), else Secondary (unscoped tiers);
	// any other weapon (no row, or zoomSelectsTier false): secondaryHeld ? Secondary : Primary (today's rule, unchanged)
#ifdef TF_DEV_TESTS
void DevSetScopeOverride( int weaponId, const ScopeDef *row );	// dev only: a row for any weapon id at run time; nullptr clears
#endif
bool IsSteady( const tf_accuracy::Movement &mv );	// onGround && ( ducking || speed2D <= kSteadySpeed )
}
