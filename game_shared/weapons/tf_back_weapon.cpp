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
// One row per Primary-slot weapon (P13g fit, replaces the P13f values). Target (human, 2026-11-30): the gun lies on the right half of the back along the line from the right shoulder blade to the butt,
// muzzle up behind the right shoulder, STOCK toward the spine at the butt (not the barrel toward the head), flat against the back and resting on its most prominent points. The w_ models are FLAT (2.4 to 4
// units thick in native Z) and several lie diagonally in their own plane, so the long axis is the principal axis of the mesh (muzzle = the narrower end). PrimeXT's matrix3x4( origin, angles ) has the
// columns forward, left ( sr*sp*cy - cr*sy, sr*sp*sy + cr*cy, sr*cp ) and up ( cr*sp*cy + sr*sy, cr*sp*sy - sr*cy, cr*cp ); the P13f triples used another roll convention and stood the models edge-on.
// Solved on the posed terror.mdl TRIANGLES (reference pose: standing, legs idle1, upper body ref_aim_onehanded): stock end at the butt, slid down for the head limit (top <= head top + 4) and up for the knee
// limit (bottom >= knee + 2), lean 8 to 25 degrees, then tilt about the width axis and roll about the long axis searched for the smallest 90th-percentile gap over the footprint between the hip and the shoulder,
// then slid back along the back normal to a 0.5 unit nearest gap. Origin in the Bomb bone's frame, angles in degrees. Check in game with tf_backweapon_debug 4 (TFBACK tri / fit / shape). A new
// Primary-slot weapon adds a row here (TestBackWeapon fails without it).
constexpr Placement kRows[] = {
	{ 0, { 1.4f, 0.8f, -6.9f }, { -70.9f, -31.8f, 126.6f }, },			// the default row
	{ WEAPON_AWP, { 1.2f, 0.9f, -2.7f }, { -30.1f, -162.9f, -110.8f } },
	{ WEAPON_M3, { 1.7f, 0.6f, -0.6f }, { 43.2f, 33.3f, 113.5f } },
	{ WEAPON_FAMASG2, { 2.8f, 1.2f, -2.9f }, { -36.3f, -3.7f, 103.7f } },
	{ WEAPON_AUGA2, { 4.3f, 2.2f, -8.6f }, { -80.1f, -57.9f, 156.4f } },
	{ WEAPON_AR10, { 2.4f, 1.8f, -11.2f }, { 43.9f, 18.0f, 101.7f } },
	{ WEAPON_MP7, { 1.4f, 0.8f, -6.9f }, { -70.9f, -31.8f, 126.6f } },
	{ WEAPON_P90, { 0.2f, 0.6f, -4.6f }, { -47.2f, -164.4f, -106.6f } },
	{ WEAPON_DRAGUNOV, { -4.3f, 1.3f, -7.2f }, { 33.2f, 15.1f, 117.3f } },
#ifdef TF_DEV_TESTS
	{ WEAPON_TF_DEVPRIMARY, { 1.4f, 0.8f, -6.9f }, { -70.9f, -31.8f, 126.6f } },
#endif
};
constexpr int kRowCount = (int)( sizeof( kRows ) / sizeof( kRows[0] ));

// P13h: the sling rows, written by tf_dev_backweapon_solve (the in-client solver, client/tf_back_fit.cpp SolveSling) on the live bones of the local player, p_ models in the reference pose
// (standing still, USP in hand, view pitch 0): { weapon, bladeShift, slide, flipLong, rollDeg }. The measured numbers are in plans/2026-11-30_2026-12-04/p13h-back-fit-crouch-jitter/evidence/.
constexpr SlingRow kSling[] = {
	{ WEAPON_AWP, 0.0f, -2.0f, false, -5.0f },
	{ WEAPON_M3, 0.0f, 1.5f, false, -15.0f },
	{ WEAPON_FAMASG2, 0.0f, 7.0f, true, 205.0f },
	{ WEAPON_AUGA2, -0.5f, 3.0f, false, 175.0f },
	{ WEAPON_AR10, 0.0f, -1.0f, true, 175.0f },
	{ WEAPON_MP7, 0.0f, -1.0f, true, -10.0f },
	{ WEAPON_P90, 0.0f, -4.0f, true, 5.0f },
	{ WEAPON_DRAGUNOV, 0.0f, -4.5f, true, 160.0f },
};
constexpr int kSlingCount = (int)( sizeof( kSling ) / sizeof( kSling[0] ));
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

const SlingRow *SlingFor( int weaponId )
{
	for( int i = 0; i < kSlingCount; i++ )
		if( kSling[i].weaponId == weaponId )
			return &kSling[i];
	return nullptr;
}

int SlingCount( void ) { return kSlingCount; }
const SlingRow &SlingAt( int index ) { return kSling[index]; }

int PlacementCount( void ) { return kRowCount; }
const Placement &PlacementAt( int index ) { return kRows[index]; }
}
