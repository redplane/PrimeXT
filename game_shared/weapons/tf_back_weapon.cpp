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
// One row per Primary-slot weapon (P13g fit, replaces the P13f values). Target (human, 2026-11-30): the weapon stands VERTICAL on the right side of the player's back (long axis up the back, muzzle up
// behind the right shoulder, stock at the right hip), flat against the back. The w_ models are FLAT (2.4 to 4 units thick in native Z), and several lie diagonally in their own plane, so the long axis is the
// principal axis of the mesh, not a box axis. PrimeXT's matrix3x4( origin, angles ) has the columns forward, left ( sr*sp*cy - cr*sy, sr*sp*sy + cr*cy, sr*cp ) and up ( cr*sp*cy + sr*sy, cr*sp*sy - sr*cy, cr*cp ):
// the P13f triples used another roll convention and stood the models edge-on (10 to 44 units deep). Solved on the posed meshes (reference pose: standing, legs idle1, upper body ref_aim_onehanded): thin
// axis -> straight back, long axis -> up (muzzle = the narrower end), width -> across; centre line max( 4.5, 0.5 + half the width ) units right of the spine; height centred between shoulders and hips, bottom
// at least 2 above the knee, top at most 4 above the head (the head rule wins); slid back until the nearest vertex is 0.5 unit from the body surface; stepped toward the spine until the right arm clears.
// Origin in the Bomb bone's frame, angles in degrees. Check in game with tf_backweapon_debug 4 (TFBACK fit / TFBACK shape). A new Primary-slot weapon adds a row here (TestBackWeapon fails without it).
constexpr Placement kRows[] = {
	{ 0, { 3.6f, -0.0f, -10.0f }, { -53.9f, -76.3f, 176.3f }, },			// the default row
	{ WEAPON_AWP, { 7.4f, -1.9f, -6.1f }, { -11.4f, -162.4f, -126.9f } },
	{ WEAPON_M3, { 6.1f, -3.9f, -4.4f }, { 32.5f, 36.8f, 134.2f } },
	{ WEAPON_FAMASG2, { 8.0f, -0.4f, -8.0f }, { -39.9f, -28.2f, 140.0f } },
	{ WEAPON_AUGA2, { 9.7f, 2.1f, -10.6f }, { -52.9f, -96.6f, -167.3f } },
	{ WEAPON_AR10, { 6.0f, 4.7f, -17.3f }, { 27.9f, 31.8f, 131.7f } },
	{ WEAPON_MP7, { 3.6f, -0.0f, -10.0f }, { -53.9f, -76.3f, 176.3f } },
	{ WEAPON_P90, { 4.8f, -0.7f, -9.9f }, { -28.1f, -148.0f, -131.8f } },
	{ WEAPON_DRAGUNOV, { 0.6f, 2.3f, -14.0f }, { 17.9f, 22.8f, 128.2f } },
#ifdef TF_DEV_TESTS
	{ WEAPON_TF_DEVPRIMARY, { 3.6f, -0.0f, -10.0f }, { -53.9f, -76.3f, 176.3f } },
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
