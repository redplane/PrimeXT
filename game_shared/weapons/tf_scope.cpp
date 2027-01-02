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
// P15dd.3 / P15de.1 / P15df.2 / P15df.3: no real weapon has a scope row of its own any more (the AWP, the AUG A3 and the Scout lost theirs in P15dd / P15de, the AR-10 and the Dragunov in
// P15df: every scope is an optic, kItemScopes below). The table holds only the test-build meter row; an empty array is not allowed in C++, so the real build's table is (nullptr, 0).
#ifdef TF_DEV_TESTS
const ScopeDef kScopes[] = {
	// P15ae: weapon_meter zooms exactly like the old AR-10 (the same FOV, overlay and click sound; the AR-10's scope code is reused, this row only names the weapon)
	{ WEAPON_TF_METER, METER_ZOOM_FOV, true, false, 1.5f, true, "sprites/" TF_WEAPON_SPRITE( AR10_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( AR10_CODE, "zoom" ) },
};
constexpr int kScopeCount = (int)( sizeof( kScopes ) / sizeof( kScopes[0] ));
#else
const ScopeDef *const kScopes = nullptr;
constexpr int kScopeCount = 0;
const ScopeDef kNoScope = {};
#endif

// P15de.1: the optics' own zoom rows (R1, R2). zoomSelectsTier is false on both: an optic never picks the accuracy tier, the gun does (kBoltActionMounts)
struct ItemScopeDef { tf_weapon_attach::ItemId item; ScopeDef row; tf_accuracy::Optic accuracy; };	// P15dg.1: accuracy = the optic's max bonus (points) and drop cut while zoomed (every zoom level)
const ItemScopeDef kItemScopes[] = {
	// the ACOG (R1): today's zoom exactly, the old AUG A3 row: FOV 55 ([RGD] wpn_aug.cpp:72), view model hidden, a shot keeps the zoom, the AUG A3 overlay and click
	{ tf_weapon_attach::ItemId::Acog, { 0, AUGA3_ZOOM_FOV, true, false, 1.5f, false, "sprites/" TF_WEAPON_SPRITE( AUGA3_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( AUGA3_CODE, "zoom" ) }, { 10.0f, 0.20f } },
	// P15df.1 (D1, human 2027-01-02): the 16x, the old AR-10 scope's reticle and click, TWO zoom levels: the right button cycles FOV 40, then FOV 20, then off; view model hidden, a shot keeps the zoom
	// (the gun decides the bolt-action drop, kBoltActionMounts), no tier of its own
	{ tf_weapon_attach::ItemId::Scope16x, { 0, kScope16xFov, true, false, 1.5f, false, "sprites/" TF_WEAPON_SPRITE( AR10_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( AR10_CODE, "zoom" ), kScope16xFov2 }, { 20.0f, 0.40f } },
	// the 8x (R2): the old Scout row: FOV 40, view model hidden, the Scout reticle and click. P15de.2: the drop and resume after a shot is the gun's rule (kBoltActionMounts), for either optic
	{ tf_weapon_attach::ItemId::Scope8x, { 0, SCOUT_ZOOM_FOV, true, true, 1.5f, false, "sprites/" TF_WEAPON_SPRITE( SCOUT_CODE, "scope" ) ".spr", TF_WEAPON_SOUND( SCOUT_CODE, "zoom" ) }, { 15.0f, 0.30f } },
};

// P15dd.3 / P15de.1 / P15de.2: the bolt actions with no scope row: their mounted optic (the ACOG or the 8x) selects the accuracy tier (zoomed / not zoomed), and a zoomed shot drops the zoom until the bolt is over
const int kBoltActionMounts[] = { WEAPON_AWP, WEAPON_SCOUT };
// P15df.2 / P15df.3: the guns with no scope row whose mounted optic's zoom selects the accuracy tier (zoomed -> Primary, else Secondary): the bolt actions and the semi-automatic AR-10 and Dragunov, which keep the zoom while firing
const int kZoomTierMounts[] = { WEAPON_AWP, WEAPON_SCOUT, WEAPON_AR10, WEAPON_DRAGUNOV };

#ifdef TF_DEV_TESTS
const int kMaxOverrides = 4;
int g_overrideId[kMaxOverrides];
const ScopeDef *g_overrideRow[kMaxOverrides];
int g_overrideCount = 0;
#endif
}

int Count( void ) { return kScopeCount; }

const ScopeDef &At( int index )
{
#ifdef TF_DEV_TESTS
	return kScopes[index];
#else
	(void)index;	// the real build has no rows: Count() is 0, a caller never gets here
	return kNoScope;
#endif
}

bool IsValidRow( const ScopeDef &s )
{
	return s.zoomFov > 0 && s.zoomFov < 90 && s.blurTapPx > 0.0f && s.hideViewModelZoomed
		&& s.reticleSprite && *s.reticleSprite && s.zoomSound && *s.zoomSound
		&& ( s.zoomFov2 == 0 || ( s.zoomFov2 > 0 && s.zoomFov2 < s.zoomFov ));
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
	for( int i = 0; i < kScopeCount; i++ )
		if( kScopes[i].weaponId == weaponId )
			return &kScopes[i];
	return nullptr;
}

bool IsBoltActionMount( int weaponId )
{
	for( int id : kBoltActionMounts )
		if( id == weaponId )
			return true;
	return false;
}

bool IsZoomTierMount( int weaponId )
{
	for( int id : kZoomTierMounts )
		if( id == weaponId )
			return true;
	return false;
}

const ScopeDef *ItemScope( tf_weapon_attach::ItemId item )
{
	for( const ItemScopeDef &s : kItemScopes )
		if( s.item == item && item != tf_weapon_attach::ItemId::None )
			return &s.row;
	return nullptr;
}

tf_accuracy::Optic OpticFor( int weaponId, tf_weapon_attach::ItemId item )
{
	if( GetScope( weaponId ))
		return kOwnScopeOptic;
	for( const ItemScopeDef &s : kItemScopes )
		if( s.item == item && item != tf_weapon_attach::ItemId::None )
			return s.accuracy;
	return tf_accuracy::kNoOptic;
}

const ScopeDef *ScopeFor( int weaponId, tf_weapon_attach::ItemId item )
{
	if( const ScopeDef *own = GetScope( weaponId ))
		return own;
	return ItemScope( item );
}

bool TierFollowsZoom( int weaponId, tf_weapon_attach::ItemId item )
{
	(void)item;	// P15de.1 (R3): the optic never decides; a bolt action follows the zoom with either optic, every other gun keeps its firing mode
	if( const ScopeDef *own = GetScope( weaponId ))
		return own->zoomSelectsTier;
	return IsZoomTierMount( weaponId );	// the AWP (zoomed 85 %, not zoomed 75 %), the Scout and the AR-10 (today's scoped / unscoped tiers)
}

bool ResumesAfterShot( int weaponId, tf_weapon_attach::ItemId item )
{
	if( const ScopeDef *own = GetScope( weaponId ))
		return own->resumeAfterShot;
	if( !IsBoltActionMount( weaponId ))
		return false;	// P15de.1 (Q3): the AUG A3 and every other gun keep the zoom while firing, with either optic
	return ItemScope( item ) != nullptr;	// P15de.2 (human 2027-01-02): a bolt action (Scout, AWP) drops the zoom after a shot and resumes it after the bolt with EITHER optic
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

int LevelCount( const ScopeDef &s )
{
	return s.zoomFov2 > 0 ? 2 : 1;
}

int LevelFov( const ScopeDef &s, int level )
{
	if( level == 1 )
		return s.zoomFov;
	if( level == 2 )
		return s.zoomFov2 > 0 ? s.zoomFov2 : s.zoomFov;
	return 0;
}

int LevelOf( const ScopeDef &s, float fov )
{
	if( !IsZoomedFov( fov ))
		return 0;
	if( s.zoomFov2 <= 0 )
		return 1;
	return fov <= 0.5f * (float)( s.zoomFov + s.zoomFov2 ) ? 2 : 1;	// the midpoint: a rounded or predicted FOV still finds its level
}

float NextFov( const ScopeDef &s, float currentFov )
{
	const int level = LevelOf( s, currentFov );
	if( level == 0 )
		return (float)LevelFov( s, 1 );
	if( level == 1 && LevelCount( s ) > 1 )
		return (float)LevelFov( s, 2 );
	return 0.0f;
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
