/*
tf_scope.cpp - Tactical Force P11o: scope data (see tf_scope.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_scope.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/dragunov.h"
#include "weapons/tf_weapon_attach_ids.h"

namespace tf_scope
{
namespace
{
// weaponId, zoomFov, hideViewModelZoomed, resumeAfterShot, blurTapPx, zoomSelectsTier, reticleSprite, zoomSound
const ScopeDef kScopes[] = {
	// P15dd.3: the AWP has no scope row (the Default AWP cannot zoom); its ACOG takes the AUG A3 row through tf_weapon_attach::ScopeLikeWeaponId
	// AUG A3 (P12r): FOV 55 ([RGD] wpn_aug.cpp:72); no drop-and-resume after a shot (CS keeps the zoom through
	// full-auto fire, OQ-R4); the CS spread ignores the zoom, so the accuracy tier does not follow it (the firing mode picks it)
	{ WEAPON_AUGA3, AUGA3_ZOOM_FOV, true, false, 1.5f, false, "sprites/" TF_WEAPON_SPRITE( AUGA3_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( AUGA3_CODE, "zoom" ) },
	// AR-10 (P12s): FOV 40 (the AWP's single level, OQ-S5); view model hidden zoomed; no drop-and-resume after a shot (the CS SG550 keeps the zoom, OQ-S6);
	// the zoom picks the accuracy tier (CS adds 0.025 unscoped)
	{ WEAPON_AR10, AR10_ZOOM_FOV, true, false, 1.5f, true, "sprites/" TF_WEAPON_SPRITE( AR10_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( AR10_CODE, "zoom" ) },
	// Dragunov (P13d): as the AR-10 (FOV 40, one level, OQ-D3): view model hidden zoomed, a shot keeps the zoom (the CS G3SG1), the zoom picks the accuracy tier
	{ WEAPON_DRAGUNOV, DRAGUNOV_ZOOM_FOV, true, false, 1.5f, true, "sprites/" TF_WEAPON_SPRITE( DRAGUNOV_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( DRAGUNOV_CODE, "zoom" ) },
	// Scout (P15ap): the AWP's row with the Scout's FOV, reticle and click: CS 40 / 15 reduced to one level (as the AWP), the drop and resume of a bolt action
	{ WEAPON_SCOUT, SCOUT_ZOOM_FOV, true, true, 1.5f, true, "sprites/" TF_WEAPON_SPRITE( SCOUT_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( SCOUT_CODE, "zoom" ) },
#ifdef TF_DEV_TESTS
	// P15ae: weapon_meter zooms exactly like the AR-10 (the same FOV, overlay and click sound; the AR-10's scope code is reused, this row only names the weapon)
	{ WEAPON_TF_METER, AR10_ZOOM_FOV, true, false, 1.5f, true, "sprites/" TF_WEAPON_SPRITE( AR10_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( AR10_CODE, "zoom" ) },
#endif
};

// P15dd.3: guns with no scope row whose mounted scope selects the accuracy tier
const int kMountedTierFollowsZoom[] = { WEAPON_AWP };

#ifdef TF_DEV_TESTS
const int kMaxOverrides = 4;
int g_overrideId[kMaxOverrides];
const ScopeDef *g_overrideRow[kMaxOverrides];
int g_overrideCount = 0;
#endif
}

int Count( void ) { return (int)( sizeof( kScopes ) / sizeof( kScopes[0] )); }

const ScopeDef &At( int index ) { return kScopes[index]; }

bool IsValidRow( const ScopeDef &s )
{
	return s.zoomFov > 0 && s.zoomFov < 90 && s.blurTapPx > 0.0f && s.hideViewModelZoomed
		&& s.reticleSprite && *s.reticleSprite && s.zoomSound && *s.zoomSound;
}

#ifdef TF_DEV_TESTS
void DevSetScopeOverride( int weaponId, const ScopeDef *row )
{
	for( int i = 0; i < g_overrideCount; i++ )
	{
		if( g_overrideId[i] == weaponId )
		{
			g_overrideRow[i] = row;
			return;
		}
	}
	if( row && g_overrideCount < kMaxOverrides )
	{
		g_overrideId[g_overrideCount] = weaponId;
		g_overrideRow[g_overrideCount++] = row;
	}
}
#endif

const ScopeDef *GetScope( int weaponId )
{
#ifdef TF_DEV_TESTS
	for( int i = 0; i < g_overrideCount; i++ )
		if( g_overrideId[i] == weaponId && g_overrideRow[i] )
			return g_overrideRow[i];
#endif
	for( const ScopeDef &s : kScopes )
		if( s.weaponId == weaponId )
			return &s;
	return nullptr;
}

const ScopeDef *ScopeFor( int weaponId, tf_weapon_attach::ItemId item )
{
	if( const ScopeDef *own = GetScope( weaponId ))
		return own;
	if( item == tf_weapon_attach::ItemId::None )
		return nullptr;
	return GetScope( tf_weapon_attach::ScopeLikeWeaponId( item ));
}

bool TierFollowsZoom( int weaponId, tf_weapon_attach::ItemId item )
{
	if( const ScopeDef *own = GetScope( weaponId ))
		return own->zoomSelectsTier;
	for( int id : kMountedTierFollowsZoom )
		if( id == weaponId )
			return true;	// P15dd.3: the AWP's mounted scope picks its accuracy tier (zoomed 85 %, not zoomed 75 %)
	if( item == tf_weapon_attach::ItemId::None )
		return false;
	const ScopeDef *like = GetScope( tf_weapon_attach::ScopeLikeWeaponId( item ));
	return like && like->zoomSelectsTier;
}

tf_accuracy::FireMode AccuracyModeFor( int weaponId, tf_weapon_attach::ItemId item, bool secondaryHeld, bool zoomed )
{
	if( TierFollowsZoom( weaponId, item ))
		return zoomed ? tf_accuracy::FireMode::Primary : tf_accuracy::FireMode::Secondary;
	return secondaryHeld ? tf_accuracy::FireMode::Secondary : tf_accuracy::FireMode::Primary;
}

bool IsZoomedFov( float fov )
{
	return fov > 0.0f && fov < 90.0f;	// NaN fails both comparisons
}

float ToggleFov( float currentFov, int zoomFov )
{
	return IsZoomedFov( currentFov ) ? 0.0f : (float)zoomFov;
}

tf_accuracy::FireMode AccuracyMode( int weaponId, bool secondaryHeld, bool zoomed )
{
	if( TierFollowsZoom( weaponId, tf_weapon_attach::ItemId::None ))
		return zoomed ? tf_accuracy::FireMode::Primary : tf_accuracy::FireMode::Secondary;
	return secondaryHeld ? tf_accuracy::FireMode::Secondary : tf_accuracy::FireMode::Primary;
}

bool IsSteady( const tf_accuracy::Movement &mv )
{
	return mv.onGround && ( mv.ducking || mv.speed2D <= kSteadySpeed );
}
}
