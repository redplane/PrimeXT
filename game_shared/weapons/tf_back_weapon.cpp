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
// One row per Primary-slot weapon (P13f fit). The w_ models are FLAT: each lies in its native X/Y plane and is only 2 to 3 units thick in Z, so a weapon sits snug against the back only when its Z axis
// points straight back (away from the body) and its long axis runs diagonally up the back. The rows were computed from each model's bounding box (sequence 0) and the measured Bomb bone frame (x = the player's
// right, y = forward and down, z = up and forward; Bomb is 5 units inside the back, mid back): angles per long-axis class (native X: -49.5, -112, 154.4; native Y: 16.5, 177.1, 127.8), origin per weapon so that
// the model's bounding-box centre lies 0.5 unit behind the back surface (x = -11 in the player frame) at 14 units above the player origin (8 for the AR-10 and the Dragunov, which are long). Origin in the bone's frame, angles in degrees.
// A new Primary-slot weapon adds a row here (TestBackWeapon fails without it); a weapon without a row uses the default.
constexpr Placement kRows[] = {
	{ 0, { -0.4f, -5.4f, -4.2f }, { -49.5f, -112.0f, 154.4f }, },			// the default row
	{ WEAPON_AWP, { 2.3f, -6.5f, -2.1f }, { 16.5f, 177.1f, 127.8f } },
	{ WEAPON_M3, { 5.8f, -4.9f, -3.5f }, { 16.5f, 177.1f, 127.8f } },
	{ WEAPON_FAMASG2, { 2.0f, -6.3f, -2.5f }, { -49.5f, -112.0f, 154.4f } },
	{ WEAPON_AUGA2, { 5.5f, -3.2f, -5.8f }, { -49.5f, -112.0f, 154.4f } },
	{ WEAPON_AR10, { -3.9f, -7.8f, -1.8f }, { 16.5f, 177.1f, 127.8f } },
	{ WEAPON_MP7, { -0.4f, -5.4f, -4.2f }, { -49.5f, -112.0f, 154.4f } },
	{ WEAPON_P90, { 3.0f, -5.4f, -3.4f }, { 16.5f, 177.1f, 127.8f } },
	{ WEAPON_DRAGUNOV, { 3.4f, -8.4f, 0.7f }, { 16.5f, 177.1f, 127.8f } },
#ifdef TF_DEV_TESTS
	{ WEAPON_TF_DEVPRIMARY, { -0.4f, -5.4f, -4.2f }, { -49.5f, -112.0f, 154.4f } },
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
