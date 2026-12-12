/*
tf_npc_player.h - Tactical Force P14r: the player-model NPC type table and the player animation names (pure, no engine calls)
A player-model NPC (CBaseNpcPlayer) is drawn and animated like a player: the upper body plays the player's aim / shoot / reload sequences of the
weapon class it holds (the "knife" set when it holds none), the legs play the gait. One row per type: the zombie (and, in the test build only, the
"devplayer" that holds a weapon for the screenshots).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "nav/tf_nav_types.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_speed.h"
#include "npc/tf_npc_team.h"

namespace tf_npc_player
{
struct PlayerNpcType
{
	const char *code, *classname, *model;		// "zombie", "npc_zombie", "models/npc/zombie/zombie.mdl"
	tf_nav::AbilityMask abilities;			// walk | run | crouch | jump | swim | drop (0x5F): no ladder
	float maxHealth;
	int defaultTeam;
	unsigned int defaultMission;
	float runSpeed, walkSpeed;
	int faction;
	bool holdsWeapon;
};

const PlayerNpcType *FindByCode( const char *code );		// case-insensitive; null or "" -> nullptr
const PlayerNpcType *FindByClassname( const char *classname );
int Count( void );
const PlayerNpcType &At( int index );				// clamps

constexpr float kCrouchFactor = tf_speed::kCrouchFactor, kSwimFactor = 0.8f;	// the player's PLAYER_DUCKING_MULTIPLIER and the water speed
float CrouchSpeed( float runSpeed );				// NaN or < 0 -> 0
float SwimSpeed( float runSpeed );

enum class UpperAction : unsigned char { Aim, Shoot, Reload };
// "ref_aim_knife", "crouch_shoot_mp5", "ref_reload_ak47"; false (out = "") for a null or empty ext, a null out or a buffer that is too small
bool UpperSequence( UpperAction a, bool ducking, const char *ext, char *out, int outSize );
// The animation extension of a hand weapon, the same rule as a player (tf_player_anim::Resolve( ForClass( class ), false, deployExt )); nullptr -> "knife"
const char *ExtensionFor( const tf_weapon_registry::WeaponEntry *e );

// P14r fix: the stance off crouch links (the last stretch of a walk, a nook only a crouched player fits in). Standing: duck when the standing hull is blocked
// ahead and the crouched hull is not. Ducked by this rule: stand again once the standing hull is clear. A duck from a crouch link or a test aid is never undone here.
enum class DuckStep : unsigned char { Keep, Duck, Stand };
DuckStep AutoDuckStep( bool ducked, bool autoDucked, bool standClear, bool duckClear );
}
