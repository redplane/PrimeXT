/*
tf_zombie_class.h - Tactical Force P15ci.2: the zombie class table (Classic first)
A zombie class is one row: health, speeds, the hand and the player model, the sounds, the healing and the skill. Pure (no engine calls), compiled into the client and the server DLL.
A future class is one row plus its skill handler (SkillKind). See TACTICAL_FORCE.md "Zombie game play (P15ci)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "weapons/tf_weapon_assets.h"

namespace tf_zombie_class
{
enum class ClassId : unsigned char { Classic = 0, Count };
enum class SkillKind : unsigned char { None = 0, Sprint };

// Z23: a zombie that stood still and unhurt for `delay` seconds regains `amount` HP every `period` seconds, up to his start health
struct HealRow { float delay, period; int amount; };
// P15ci.4 (filled here, used there): the Sprint skill, speed in u/s, seconds, seconds, HP paid
struct SkillRow { SkillKind kind; float speed, duration, cooldown; int healthCost; };

struct Def
{
	ClassId id;
	const char *name;		// "Classic"
	const char *code;		// "zombie-classic": the asset code (the hand model models/weapons/<code>/v_<code>.mdl, sound/zombie/<code>/...)
	const char *modelKey;		// the player model key ("zombie": models/player/zombie/zombie.mdl)
	const char *handModel;		// the v_ model of his hand (the knife context draws it)
	int health;			// the class health (Z13)
	int firstBonusPerPlayer;	// P15ci.3: a first zombie's bonus per player
	int firstHealthMax;		// P15ci.3: the first zombie's health cap
	float runSpeed;			// u/s, a human-named exception to "never a CS number"
	float walkSpeed;		// u/s
	float crouchFactor;		// tf_speed::SpeedFactors::crouch
	HealRow heal;
	SkillRow skill;
	const char *physKey;		// the tfzm value of a Classic zombie: "1"
	const char *physKeySkill;	// ... while the skill runs: "1s" (P15ci.4)
	const char *handSlash[2];	// swing sounds (replace the knife's)
	const char *handHit[4];		// hits a body
	const char *handWall;
	const char *handStab;
	const char *handDeploy;
	const char *pain[5];		// the player's pain sounds
	const char *death[5];		// the death sounds
	const char *regainSound;	// the healing sound
};

const Def *Table( int &count );
const Def *Find( ClassId id );					// nullptr out of range
// "1" -> Classic; "1s" -> Classic with inSkill true; nullptr, "", "0", anything else -> nullptr (inSkill false)
const Def *FromPhysKey( const char *value, bool &inSkill );
// the hand model of the zombie the key names, nullptr when the key is not a zombie's
const char *HandModelFor( const char *physKeyValue );
}
