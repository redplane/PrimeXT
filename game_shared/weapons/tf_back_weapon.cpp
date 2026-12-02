/*
tf_back_weapon.cpp - Tactical Force P13e: see tf_back_weapon.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_back_weapon.h"
#include <stddef.h>
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a2.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_primary.h"
#endif

namespace tf_back_weapon
{
const char *const kAnchorBones[kAnchorBoneCount] = { "Bomb", "Bip01 Spine2", "Bip01 Spine" };

void VirtualBombFromSpine2( const float spine2[4][3], const float bombLocal[4][3], float out[4][3] )
{
	float res[4][3];
	for( int i = 0; i < 4; i++ )
	{
		// rows 0..2: the rotated axis; row 3: the rotated and translated origin (the translation of a point row is the parent's origin)
		for( int k = 0; k < 3; k++ )
			res[i][k] = bombLocal[i][0] * spine2[0][k] + bombLocal[i][1] * spine2[1][k] + bombLocal[i][2] * spine2[2][k] + ( i == 3 ? spine2[3][k] : 0.0f );
	}
	for( int i = 0; i < 4; i++ )
		for( int k = 0; k < 3; k++ )
			out[i][k] = res[i][k];
}

DrawSkip DecideDraw( const DrawInput &in )
{
	if( in.weaponId < 1 || in.weaponId > kMaxId )
		return DrawSkip::NoWeapon;
	if( in.modelIndex < 1 || in.modelIndex > kMaxModelIndex )
		return DrawSkip::NoModelIndex;
	if( !in.hasPlacement )
		return DrawSkip::NoPlacement;
	if( !in.modelLoaded )
		return DrawSkip::ModelNotLoaded;
	if( !in.modelIsStudio )
		return DrawSkip::NotStudio;
	return DrawSkip::None;
}

const char *DrawSkipName( DrawSkip s )
{
	switch( s )
	{
	case DrawSkip::None: return "none";
	case DrawSkip::NoWeapon: return "no-weapon";
	case DrawSkip::NoPlacement: return "no-placement";
	case DrawSkip::NoModelIndex: return "no-model-index";
	case DrawSkip::ModelNotLoaded: return "model-not-loaded";
	case DrawSkip::NotStudio: return "not-studio";
	}
	return "";
}

void ModelIndexCache::Reset()
{
	for( Slot &s : m_slots )
	{
		s.path[0] = 0;
		s.index = 0;
		s.resolved = false;
	}
}

int ModelIndexCache::Resolve( int weaponId, const char *path, ModelIndexFn fn, bool *newlyMissing )
{
	if( newlyMissing )
		*newlyMissing = false;
	if( weaponId < 1 || weaponId > kMaxId || !path || !path[0] || !fn )
		return 0;
	size_t len = 0;
	while( path[len] && len < sizeof( Slot::path ))
		len++;
	if( len >= sizeof( Slot::path ))
		return 0;
	Slot &s = m_slots[weaponId];
	if( s.resolved )
	{
		size_t i = 0;
		while( s.path[i] && s.path[i] == path[i] )
			i++;
		if( !s.path[i] && !path[i] )
			return s.index;	// the same path: the cached answer
	}
	int idx = fn( path );
	if( idx < 1 || idx > kMaxModelIndex )
		idx = 0;
	for( size_t i = 0; i <= len; i++ )
		s.path[i] = path[i];
	s.index = idx;
	s.resolved = true;
	if( !idx && newlyMissing )
		*newlyMissing = true;
	return idx;
}

int Decide( const Input &in )
{
	if( !in.alive || in.observer || in.noDraw )
		return 0;
	if( in.primaryId < 1 || in.primaryId > kMaxId )
		return 0;
	if( in.primaryId == in.activeId )
		return 0;	// the primary is in the hand
	return in.primaryId;
}

namespace
{
// P13l: the rows are DATA, not code: content/tactical-force/data/weapons/<weapon class>.json (client/tf_weapon_data.h loads them at HUD_Init and fills this table with SetLoadedPlacements).
// Row 0 is the compiled-in default row that PlacementFor returns for a weapon without its own row (an API fallback; a weapon without a valid file is not drawn). Hand-tuned in game on
// terror.mdl (P13j): the p_ model rigid on the Bomb bone, origin in the Bomb frame, angles in degrees, PrimeXT matrix3x4( origin, angles ).
constexpr int kMaxLoadedRows = 32;
Placement g_rows[1 + kMaxLoadedRows] = { { 0, { 1.4f, 0.8f, -6.9f }, { -70.9f, -31.8f, 126.6f }, 0 } };	// the default row, then the loaded rows
int g_rowCount = 1;
}

const Placement &PlacementFor( int weaponId, int slot )
{
	for( int i = 1; i < g_rowCount; i++ )
		if( g_rows[i].weaponId == weaponId && g_rows[i].slot == slot )
			return g_rows[i];
	if( slot != 0 )
		return PlacementFor( weaponId, 0 );	// no row for this slot yet: the slot 0 row
	return g_rows[0];
}

bool HasOwnPlacement( int weaponId, int slot )
{
	for( int i = 1; i < g_rowCount; i++ )
		if( g_rows[i].weaponId == weaponId && g_rows[i].slot == slot )
			return true;
	return false;
}

void AssignBackSlots( const int *carried, int nCarried, int activeId, int out[kBackSlots] )
{
	for( int s = 0; s < kBackSlots; s++ )
		out[s] = 0;
	if( !carried )
		return;
	int slot = 0;
	for( int i = 0; i < nCarried && slot < 1; i++ )	// only slot 0 is in use today; raise the limit with the second slot
	{
		if( carried[i] < 1 || carried[i] > kMaxId || carried[i] == activeId )
			continue;
		out[slot++] = carried[i];
	}
}

void SetLoadedPlacements( const Placement *rows, int count )
{
	Placement next[1 + kMaxLoadedRows];
	int n = 0;
	for( int i = 0; rows && i < count && n < kMaxLoadedRows; i++ )
	{
		if( rows[i].weaponId < 1 || rows[i].weaponId > kMaxId || rows[i].slot < 0 || rows[i].slot >= kBackSlots )
			continue;
		next[1 + n++] = rows[i];
	}
	next[0] = g_rows[0];
	for( int i = 0; i <= n; i++ ) g_rows[i] = next[i];
	g_rowCount = 1 + n;
}

int LoadedPlacementCount( void ) { return g_rowCount - 1; }

int PlacementCount( void ) { return g_rowCount; }
const Placement &PlacementAt( int index ) { return g_rows[index]; }
}
