/*
tf_back_weapon.cpp - Tactical Force P13e: see tf_back_weapon.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_back_weapon.h"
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
// One row per Primary-slot weapon, tuned in game on terror.mdl (P13e evidence): the weapon lies diagonally across the back. Origin in the bone's frame (x = the player's right, y = forward and down, z = up and forward),
// angles in degrees. The w_ models do not share one axis convention (CS models differ), so the angles differ per weapon: the base (-49.5, -111.8, 0) suits most; the AWP and the Dragunov need -40.5, 68.2, -180; the P90 needs 40.5, -111.8, 0.
// A new Primary-slot weapon adds a row here (TestBackWeapon fails without it); a weapon without a row uses the default.
constexpr Placement kRows[] = {
	{ 0, { 0.0f, -8.0f, -6.0f }, { -49.5f, -111.8f, 0.0f }, },			// the default row
	{ WEAPON_AWP, { 0.0f, -8.0f, -6.0f }, { -40.5f, 68.2f, -180.0f } },
	{ WEAPON_M3, { 0.0f, -8.0f, -6.0f }, { -49.5f, -111.8f, 0.0f } },
	{ WEAPON_FAMASG2, { 0.0f, -8.0f, -6.0f }, { -49.5f, -111.8f, 0.0f } },
	{ WEAPON_AUGA2, { 0.0f, -8.0f, -6.0f }, { -49.5f, -111.8f, 0.0f } },
	{ WEAPON_AR10, { 0.0f, -8.0f, -6.0f }, { -49.5f, -111.8f, 0.0f } },
	{ WEAPON_MP7, { 0.0f, -8.0f, -6.0f }, { -49.5f, -111.8f, 0.0f } },
	{ WEAPON_P90, { 0.0f, -8.0f, -6.0f }, { 40.5f, -111.8f, 0.0f } },
	{ WEAPON_DRAGUNOV, { 0.0f, -8.0f, -6.0f }, { -40.5f, 68.2f, -180.0f } },
#ifdef TF_DEV_TESTS
	{ WEAPON_TF_DEVPRIMARY, { 0.0f, -8.0f, -6.0f }, { -49.5f, -111.8f, 0.0f } },
#endif
};
constexpr int kRowCount = (int)( sizeof( kRows ) / sizeof( kRows[0] ));
}

const Placement &PlacementFor( int weaponId )
{
	for( int i = 1; i < kRowCount; i++ )
		if( kRows[i].weaponId == weaponId )
			return kRows[i];
	return kRows[0];
}

bool HasOwnPlacement( int weaponId )
{
	for( int i = 1; i < kRowCount; i++ )
		if( kRows[i].weaponId == weaponId )
			return true;
	return false;
}

int PlacementCount( void ) { return kRowCount; }
const Placement &PlacementAt( int index ) { return kRows[index]; }
}
