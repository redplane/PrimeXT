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
enum class ClassId : unsigned char { Classic = 0, Nemesis, Count };	// P15cs.1: the Nemesis row
enum class SkillKind : unsigned char { None = 0, Sprint };

// Z23: a zombie that stood still and unhurt for `delay` seconds regains `amount` HP every `period` seconds, up to his start health
// P15cs.1: capPercent = the share of the start health he heals up to (Classic 50, Nemesis 75); 0 means tf_zombie_rules::kHealCapPercent
struct HealRow { float delay, period; int amount; int capPercent; };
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
	const char *skillSound;		// P15ci.4: the sound of the skill starting (heard by everybody near)
	float handDamageScale;		// P15cs.1: the hand's slash and stab damage x this (Nemesis 2, Classic 1)
	float shoveScale;		// P15cs.1: the human-hit shove x this (Nemesis 0.8 since P15cw.1, Classic 1)
	bool staggers;			// P15cs.1: a shove slows him for tf_knockback::kZombieStaggerSeconds (Nemesis false)
	bool infects;			// P15cs.1: his hit may infect in a Classic round (Nemesis false; documentation, the round kind decides)
	float skillGravity;		// P15cs.2: gravity x this while the skill runs (Nemesis 0.8), 1 otherwise
};

// ---- P15ci.4: the skill clock (pure) ----
// Ready -> (a press, health above the cost) Active for `duration` -> Cooldown for `cooldown` -> Ready. Reset (death, Humanize, the round start) puts it back to Ready.
enum class SkillState : unsigned char { Ready = 0, Active, Cooldown };
struct SkillClock { SkillState state = SkillState::Ready; float until = 0.0f; };
enum class SkillResult : unsigned char { Started = 0, NotReady, NoHealth, NoSkill };
SkillResult SkillTry( SkillClock &c, float now, int health, const SkillRow &row );	// the press: ticks the clock to `now` first; a NaN `now` changes nothing and is NotReady
void SkillTick( SkillClock &c, float now, const SkillRow &row );	// Active past its end -> Cooldown (until + cooldown); Cooldown past its end -> Ready; a NaN `now` keeps the state
void SkillReset( SkillClock &c );
float SkillTimeLeft( const SkillClock &c, float now );	// seconds left of the Active or Cooldown state; 0 when Ready (or after the end)
bool SkillActiveAt( const SkillClock &c, float now );	// Active and not past its end
// the HUD label: "SPRINT 7.3" (Active), "READY IN 12" (Cooldown, whole seconds rounded up), "READY" (Ready); wire state 0 / 1 / 2 and the time left in tenths
int SkillText( int wireState, int tenthsLeft, char *buf, int bufSize );
const char *SkillCueText( int cue );	// the short refusal on the screen: 1 "SKILL NOT READY", 2 "NOT ENOUGH HEALTH"; nullptr otherwise

const Def *Table( int &count );
const Def *Find( ClassId id );					// nullptr out of range
// "1" -> Classic; "1s" -> Classic with inSkill true; nullptr, "", "0", anything else -> nullptr (inSkill false)
const Def *FromPhysKey( const char *value, bool &inSkill );
// the hand model of the zombie the key names, nullptr when the key is not a zombie's
const char *HandModelFor( const char *physKeyValue );
// P15cs.2 (read by the movement code): the gravity factor of the zombie the key names: skillGravity while the key says the skill runs ("2s"), 1 for every other key, nullptr and ""
float GravityFactorFromPhysKey( const char *value );
}
