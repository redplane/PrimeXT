/*
tf_npc_types.cpp - Tactical Force P14c: the NPC type table (see tf_npc_types.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_types.h"
#include "tf_npc_mission.h"
#include "tf_team.h"
#include <string.h>
#include <math.h>
#ifdef _MSC_VER
#define TF_STRICMP _stricmp
#else
#define TF_STRICMP strcasecmp
#endif

namespace tf_npc
{
namespace
{
// body parts of massn.mdl in file order: body(0), massn_glock(1), backface(2), gloves(3), heads(4, 3 sub-models), weapons(5: MP5, M40A1, blank)
const NpcType kTypes[] = {
	{
		"blackops", "npc_blackops", "models/npc/blackops/blackops.mdl",
		tf_nav::kAbilityFootOnly,
		100.0f, 73.0f,
		tf_team::kBlackOps, 50.0f,
		60.0f, 97.0f, -1, nullptr, tf_npc_mission::kPatrol,
		5, 2, 4, 3,
		0.7f, 3.0f, "idle1",
		{ {
			// Smg
			{ { "idle1", "idle2" }, { "combatidle", nullptr }, { "Walk_Fixed", nullptr }, { "Run_New", nullptr },
			  { "standing_mp5", nullptr }, { "crouching_mp5", nullptr }, { "reload_mp5", nullptr } },
			// Sniper
			{ { "idle1", "idle2" }, { "combatidle", nullptr }, { "Walk_Fixed", nullptr }, { "Run_New", nullptr },
			  { "standing_m40a1", nullptr }, { "crouching_m40a1", nullptr }, { "reload_m40a1", nullptr } }
		} }
	}
};
const int kTypeCount = (int)( sizeof( kTypes ) / sizeof( kTypes[0] ));
}

int TypeCount( void ) { return kTypeCount; }
const NpcType &TypeAt( int index ) { return kTypes[( index < 0 || index >= kTypeCount ) ? 0 : index]; }

const NpcType *FindType( const char *code )
{
	if( !code || !*code ) return nullptr;
	for( int i = 0; i < kTypeCount; i++ )
		if( !TF_STRICMP( kTypes[i].code, code )) return &kTypes[i];
	return nullptr;
}

const NpcType *FindTypeByClassname( const char *classname )
{
	if( !classname || !*classname ) return nullptr;
	for( int i = 0; i < kTypeCount; i++ )
		if( !TF_STRICMP( kTypes[i].classname, classname )) return &kTypes[i];
	return nullptr;
}

WeaponPose PoseFor( tf_weapon_registry::WeaponClass c )
{
	using tf_weapon_registry::WeaponClass;
	return ( c == WeaponClass::SniperRifle || c == WeaponClass::MarksmanRifle ) ? WeaponPose::Sniper : WeaponPose::Smg;
}

float RunSpeed( float weaponSpeedPenalty )
{
	return tf_speed::SpeedFromPenalty( weaponSpeedPenalty );
}

float WalkSpeed( float weaponSpeedPenalty )
{
	const float run = RunSpeed( weaponSpeedPenalty );
	return run < kWalkKeySpeed ? run : kWalkKeySpeed;
}

float ClampChance( float percent )
{
	if( !( percent == percent )) return 50.0f;	// NaN
	if( percent < 0.0f ) return 0.0f;
	if( percent > 100.0f ) return 100.0f;
	return percent;
}

const char *AnimName( const NpcType &t, WeaponPose pose, AnimAction a, int alt )
{
	if( (int)pose < 0 || (int)pose >= (int)WeaponPose::Count || (int)a < 0 || (int)a >= (int)AnimAction::Count || alt < 0 || alt > 1 )
		return nullptr;
	return t.anims.seq[(int)pose][(int)a][alt];
}

const char *FireLegsFor( const NpcType &t, AnimAction a )
{
	if( a != AnimAction::AimStand && a != AnimAction::Reload )
		return nullptr;
	return ( t.fireLegs && *t.fireLegs ) ? t.fireLegs : nullptr;
}
}
