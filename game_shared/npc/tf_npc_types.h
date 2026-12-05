/*
tf_npc_types.h - Tactical Force P14c: the NPC type table (pure, no engine calls)
One row per NPC type (today: the Black Ops soldier): model, abilities, health, team, SMG chance, body groups and animation names per weapon
pose. Speeds follow the player rule (a player holding the same weapon): run = tf_speed top speed, walk = the walk key capped by the run speed.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "nav/tf_nav_types.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_speed.h"

namespace tf_npc
{
enum class AnimAction : unsigned char { Idle, CombatIdle, Walk, Run, AimStand, AimCrouch, Reload, Count };
enum class WeaponPose : unsigned char { Smg, Sniper, Count };

// up to 2 alternatives per action, nullptr = none
struct AnimSet { const char *seq[(int)WeaponPose::Count][(int)AnimAction::Count][2]; };

struct NpcType
{
	const char *code;		// "blackops"
	const char *classname;		// "npc_blackops"
	const char *model;		// "models/npc/blackops/blackops.mdl"
	tf_nav::AbilityMask abilities;
	float maxHealth, eyeHeight;
	int defaultTeam;		// -1 = no team
	float smgChance;		// percent 0..100
	float minAccuracy, maxAccuracy;	// P14d Q7: percent 0..100, the aim error range (100 = straight at the target, 0 = up to 45 degrees off)
	int reserveAmmo;		// P14d Q8: rounds in reserve, -1 = unlimited
	const void *grenadeStrategy;	// P14d Q12: reserved slot for the future grenade task, null today
	unsigned int defaultMission;	// P14f Q7: the mission bit mask of an NPC nobody configured (tf_npc_mission::kPatrol)
	int weaponsBodygroup, weaponsBlankValue, headBodygroup, headCount;
	float runRateMin, walkRateMax;	// P14n: playback rate floor of the run and cap of the walk (see tf_npc_anim_rate.h)
	const char *fireLegs;		// P14n: sequence played on the legs while aiming, firing and reloading standing (nullptr = none)
	AnimSet anims;
};

const NpcType *FindType( const char *code );			// case-insensitive; nullptr -> nullptr
const NpcType *FindTypeByClassname( const char *classname );
int TypeCount( void );
const NpcType &TypeAt( int index );

// SubmachineGun -> Smg; SniperRifle, MarksmanRifle -> Sniper; every other class -> Smg
WeaponPose PoseFor( tf_weapon_registry::WeaponClass c );

constexpr float kWalkKeySpeed = tf_speed::kMinMaxSpeed;	// 68.75: cl_forwardspeed 400 x cl_movespeedkey 0.171875 (walk 1.75 m/s, 2026-12-05; was 120)
float RunSpeed( float weaponSpeedPenalty );			// tf_speed::SpeedFromPenalty( penalty )
float WalkSpeed( float weaponSpeedPenalty );			// min( kWalkKeySpeed, RunSpeed( penalty ))
float ClampChance( float percent );				// [0, 100]; NaN -> 50
const char *AnimName( const NpcType &t, WeaponPose pose, AnimAction a, int alt );	// nullptr when none
// P14n: the legs sequence for an action: AimStand and Reload (a standing pose) -> the row's fireLegs; every other action, the crouch included -> nullptr
const char *FireLegsFor( const NpcType &t, AnimAction a );
}
