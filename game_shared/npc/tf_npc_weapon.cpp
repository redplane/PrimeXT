/*
tf_npc_weapon.cpp - Tactical Force P14d: the weapons an NPC can fire (see tf_npc_weapon.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_weapon.h"
#include "weapons/awp.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"

namespace tf_npc_weapon
{
namespace
{
// The bullet types are the ones each weapon .cpp passes to FireBullets (a literal there, not a header constant); tracer: the header
// <W>_TRACER where it has one, false for the sniper rifles (no tracer constant).
const Spec kSpecs[] = {
	{ WEAPON_MP7, BULLET_PLAYER_46X30_MP7, 1, MP7_CYCLE_TIME, MP7_MAX_CLIP, MP7_RELOAD_TIME, MP7_DISTANCE, MP7_TRACER, WeaponPose::Smg, TF_WEAPON_FIRE_SOUND( MP7_CODE ) },
	{ WEAPON_P90, BULLET_PLAYER_57MM, 1, P90_CYCLE_TIME, P90_MAX_CLIP, P90_RELOAD_TIME, P90_DISTANCE, P90_TRACER, WeaponPose::Smg, TF_WEAPON_FIRE_SOUND( P90_CODE ) },
	{ WEAPON_AWP, BULLET_PLAYER_338MAG, 1, AWP_CYCLE_TIME, AWP_MAX_CLIP, AWP_RELOAD_TIME, AWP_DISTANCE, false, WeaponPose::Sniper, TF_WEAPON_FIRE_SOUND( AWP_CODE ) },
	{ WEAPON_AR10, BULLET_PLAYER_556NATO_AR10, 1, AR10_CYCLE_TIME, AR10_MAX_CLIP, AR10_RELOAD_TIME, AR10_DISTANCE, false, WeaponPose::Sniper, TF_WEAPON_FIRE_SOUND( AR10_CODE ) },
	{ WEAPON_DRAGUNOV, BULLET_PLAYER_762NATO_DRAGUNOV, 1, DRAGUNOV_CYCLE_TIME, DRAGUNOV_MAX_CLIP, DRAGUNOV_RELOAD_TIME, DRAGUNOV_DISTANCE, false, WeaponPose::Sniper, TF_WEAPON_FIRE_SOUND( DRAGUNOV_CODE ) },
};
const int kSpecCount = (int)( sizeof( kSpecs ) / sizeof( kSpecs[0] ));

// Q2 / Q3 / Q4 / Q5 / Q16 (human-approved numbers)
const CombatStyle kStyles[] = {
	// Smg: engage, sight, reaction min/max, pause min/max, aim-in, burst min/max, crouch, zoomed
	{ 1200.0f, 2048.0f, 0.4f, 0.7f, 0.25f, 0.5f, 2.0f, 3, 6, false, false },
	// Sniper: single shots paced by the cycle time of the weapon, crouched, zoomed spread
	{ 4096.0f, 4096.0f, 0.8f, 1.2f, 0.0f, 0.0f, 3.0f, 1, 1, true, true },
};
}

const Spec *SpecFor( int weaponId )
{
	for( int i = 0; i < kSpecCount; i++ )
		if( kSpecs[i].weaponId == weaponId ) return &kSpecs[i];
	return nullptr;
}

const CombatStyle &StyleFor( WeaponPose pose )
{
	return kStyles[pose == WeaponPose::Sniper ? 1 : 0];
}

int Count( void ) { return kSpecCount; }
const Spec &At( int index ) { return kSpecs[( index < 0 || index >= kSpecCount ) ? 0 : index]; }

int Reload( int clipSize, int &clip, int &reserve )
{
	if( clip < 0 ) clip = 0;
	if( clipSize <= 0 || clip >= clipSize )
		return 0;
	const int need = clipSize - clip;
	if( reserve == kUnlimitedReserve )
	{
		clip = clipSize;
		return need;
	}
	if( reserve < 0 )
		reserve = 0;
	const int take = need < reserve ? need : reserve;
	clip += take;
	reserve -= take;
	return take;
}

bool OutOfAmmo( int clip, int reserve )
{
	return clip <= 0 && reserve != kUnlimitedReserve && reserve <= 0;
}
}
