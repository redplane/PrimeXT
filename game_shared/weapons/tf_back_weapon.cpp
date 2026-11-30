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
// One row per Primary-slot weapon, hand-tuned in game on terror.mdl from screenshots (P13j, CS:S style): the weapon's p_ model rigid on the Bomb bone (a child of Bip01 Spine2), on the right side
// of the back, muzzle up behind the right shoulder, stock leaning about 15 degrees toward the buttocks, flat against the back. Origin in the Bomb bone's frame, angles in degrees; PrimeXT's
// matrix3x4( origin, angles ) has the columns forward, left ( sr*sp*cy - cr*sy, sr*sp*sy + cr*cy, sr*cp ) and up ( cr*sp*cy + sr*sy, cr*sp*sy - sr*cy, cr*cp ). Tune with tf_dev_backweapon_id /
// ofs / ang, print with tf_dev_backweapon_print, a starting row with tf_dev_backweapon_start <code>. A new Primary-slot weapon adds a row here (TestBackWeapon and TestBackPenetration fail without it).
constexpr Placement kRows[] = {
	{ 0, { 1.4f, 0.8f, -6.9f }, { -70.9f, -31.8f, 126.6f }, },			// the default row
	{ WEAPON_AWP, { 7.1f, -6.3f, -4.9f }, { 22.8f, 27.9f, -50.2f } },
	{ WEAPON_M3, { -16.9f, -23.7f, -64.8f }, { 26.5f, 28.5f, -38.8f } },
	{ WEAPON_FAMASG2, { -11.2f, -23.7f, -64.3f }, { 21.7f, 24.8f, -40.7f } },
	{ WEAPON_AUGA2, { 44.9f, 23.1f, -18.7f }, { -49.4f, -71.1f, 84.0f } },
	{ WEAPON_AR10, { -13.2f, -22.0f, -67.3f }, { 21.7f, 29.0f, -40.6f } },
	{ WEAPON_MP7, { 42.2f, 28.8f, -38.6f }, { -49.7f, -52.8f, 66.4f } },
	{ WEAPON_P90, { 41.6f, -60.3f, -10.1f }, { -25.7f, -150.3f, 54.3f } },
	{ WEAPON_DRAGUNOV, { -17.3f, -19.6f, -71.5f }, { 23.2f, 28.2f, -39.6f } },
#ifdef TF_DEV_TESTS
	{ WEAPON_TF_DEVPRIMARY, { 1.4f, 0.8f, -6.9f }, { -70.9f, -31.8f, 126.6f } },
#endif
};
constexpr int kRowCount = (int)( sizeof( kRows ) / sizeof( kRows[0] ));
}

const Placement &PlacementFor( int weaponId, int slot )
{
	for( int i = 1; i < kRowCount; i++ )
		if( kRows[i].weaponId == weaponId && kRows[i].slot == slot )
			return kRows[i];
	if( slot != 0 )
		return PlacementFor( weaponId, 0 );	// no row for this slot yet: the slot 0 row
	return kRows[0];
}

bool HasOwnPlacement( int weaponId, int slot )
{
	for( int i = 1; i < kRowCount; i++ )
		if( kRows[i].weaponId == weaponId && kRows[i].slot == slot )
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

int PlacementCount( void ) { return kRowCount; }
const Placement &PlacementAt( int index ) { return kRows[index]; }
}
