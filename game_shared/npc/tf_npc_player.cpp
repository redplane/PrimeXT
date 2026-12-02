/*
tf_npc_player.cpp - Tactical Force P14r: the player-model NPC type table (see tf_npc_player.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_player.h"
#include "tf_npc_mission.h"
#include "weapons/tf_player_anim.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#ifdef _MSC_VER
#define TF_STRICMP _stricmp
#else
#define TF_STRICMP strcasecmp
#endif

namespace tf_npc_player
{
namespace
{
using namespace tf_nav;
constexpr AbilityMask kZombieAbilities = kAbilityWalk | kAbilityRun | kAbilityCrouchMove | kAbilityJump | kAbilitySwim | kAbilityDrop;	// 0x5F: no ladder

const PlayerNpcType kTypes[] = {
	{ "zombie", "npc_zombie", "models/npc/zombie/zombie.mdl", kZombieAbilities, 100.0f, tf_team::kZombie, tf_npc_mission::kHunt, 250.0f, 120.0f, tf_npc_team::kFactionZombie, false },
#ifdef TF_DEV_TESTS
	// the test build only: a player-model NPC that holds a weapon and plays aim / shoot / reload on command (never fights)
	{ "devplayer", "npc_dev_player", "models/npc/zombie/zombie.mdl", kZombieAbilities, 100.0f, tf_team::kNone, tf_npc_mission::kIdle, 250.0f, 120.0f, tf_npc_team::kFactionNone, true },
#endif
};
constexpr int kCount = (int)( sizeof( kTypes ) / sizeof( kTypes[0] ));
}

const PlayerNpcType *FindByCode( const char *code )
{
	if( !code || !*code ) return nullptr;
	for( const PlayerNpcType &t : kTypes )
		if( !TF_STRICMP( t.code, code )) return &t;
	return nullptr;
}

const PlayerNpcType *FindByClassname( const char *classname )
{
	if( !classname || !*classname ) return nullptr;
	for( const PlayerNpcType &t : kTypes )
		if( !TF_STRICMP( t.classname, classname )) return &t;
	return nullptr;
}

int Count( void ) { return kCount; }

const PlayerNpcType &At( int index )
{
	if( index < 0 ) index = 0;
	if( index >= kCount ) index = kCount - 1;
	return kTypes[index];
}

DuckStep AutoDuckStep( bool ducked, bool autoDucked, bool standClear, bool duckClear )
{
	if( !ducked )
		return ( !standClear && duckClear ) ? DuckStep::Duck : DuckStep::Keep;
	return ( autoDucked && standClear ) ? DuckStep::Stand : DuckStep::Keep;
}

float CrouchSpeed( float runSpeed )
{
	if( !( runSpeed >= 0.0f )) return 0.0f;
	return runSpeed * kCrouchFactor;
}

float SwimSpeed( float runSpeed )
{
	if( !( runSpeed >= 0.0f )) return 0.0f;
	return runSpeed * kSwimFactor;
}

bool UpperSequence( UpperAction a, bool ducking, const char *ext, char *out, int outSize )
{
	if( out && outSize > 0 ) out[0] = 0;
	if( !out || outSize <= 0 || !ext || !*ext ) return false;
	const char *kind = a == UpperAction::Aim ? "aim" : ( a == UpperAction::Shoot ? "shoot" : "reload" );
	const int n = snprintf( out, outSize, "%s_%s_%s", ducking ? "crouch" : "ref", kind, ext );
	if( n < 0 || n >= outSize )
	{
		out[0] = 0;
		return false;
	}
	return true;
}

const char *ExtensionFor( const tf_weapon_registry::WeaponEntry *e )
{
	if( !e ) return "knife";
	using tf_weapon_registry::WeaponClass;
	const char *deployExt = "ak47";
	switch( e->weaponClass )
	{
	case WeaponClass::Pistol: deployExt = "onehanded"; break;
	case WeaponClass::Shotgun: deployExt = "shotgun"; break;
	case WeaponClass::SubmachineGun: deployExt = !TF_STRICMP( e->code, "p90" ) ? "carbine" : "mp5"; break;
	default: break;
	}
	const char *ext = tf_player_anim::Resolve( tf_player_anim::ForClass( e->weaponClass ), false, deployExt );
#ifdef TF_DEV_TESTS
	ext = tf_player_anim::ApplyDevHold( tf_player_anim::GetDevHold(), e->weaponId, false, ext );	// P14x
#endif
	return ext;
}
}
