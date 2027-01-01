/*
tf_bot_melee.h - Tactical Force P15cz.8 (G20, human 2027-01-01): a bot slashes and stabs, engine-free
JudgeStab: does one stab kill the target (every multiplier the server applies)? DecideMeleeButtons: which buttons this frame (slash, stab start, finish the stab).
Replaces the P15as.4 rule (2026-12-09) that a bot never stabs. DecideMeleeFire (reach, cone, friend, approach) is unchanged and feeds the buttons.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_combat.h"
#include "weapons/tf_melee.h"
#include "tf_loadout_choice.h"

namespace tf_bot_melee
{
constexpr float kStabStartMarginU = 24.0f;	// u: a stab may start this far beyond the stab reach (the 0.4 s wind-up covers the last step)
constexpr float kStabHoldMaxS = 0.5f;		// s in the Hold waiting for the target to come into reach, then the bot releases
constexpr float kStabGiveUpU = 160.0f;		// u: a target this far during the wind-up / hold: release at once
constexpr float kStabBackU = 40.0f;		// u: while a stab runs the bot keeps the target at this distance or more (the blade reaches full extension, 80 x multipliers, only at the full reach)
constexpr float kStabFriendWaitMul = 3.0f;	// a friend in line keeps the hold at most this many kStabHoldMaxS
enum class StabWhy : unsigned char { Kills = 0, TooHealthy, Infects, Shield, NoDamage };
const char *StabWhyName( StabWhy w );		// "kills", "too-healthy", "infects", "shield", "no-damage"; "" out of range

// D8.3: reachDist clamped to [stabMinReach, stabReach]; NaN -> stabReach
float StrikeDistance( float reachDist, const tf_melee::Def &d );
// StabDamage( d, dist, StabProgressAt( d, BladeTimeFor( d, dist, fps ), fps )); d is the attacker's hand Def (the nemesis x 2)
int PredictStabDamage( const tf_melee::Def &d, float strikeDist, float fps );

struct OneHitIn
{
	int stabDamage;				// PredictStabDamage with the attacker's HandDef
	bool botVsHuman;			// tf_melee::BotBonusDamage applies (a bot against a real player)
	float rearMult;				// tf_ghost_server::KnifeMultiplierFor (1 or 1.5)
	bool shieldCrossed; float shieldReduction;	// the line crosses a shield, the points it removes
	float health, armour;
	tf_loadout_choice::ArmorKind armourKind;	// None with armour > 0 counts as Kevlar (as TakeDamage)
	bool infects;				// a Classic zombie's hand on a living human
	bool takesDamage;			// alive, takedamage, not protected, friendly fire allows it
};
struct OneHitOut { bool stab; float healthDamage; StabWhy why; };
// D8.2: predicted health damage = Absorb( max( 0, round( BotBonus( stabDamage )) x rearMult - shieldReduction ), armour, generic, Melee ).healthDamage;
// kills when floor( healthDamage ) >= ceil( health ). NaN health or damage -> no stab, TooHealthy.
OneHitOut JudgeStab( const OneHitIn &in );

enum class Step : unsigned char { None = 0, Slash, Windup, Hold, Release, HoldTimeout, GiveUp, FriendWait, Busy };
const char *StepName( Step s );			// "none" "slash" "windup" "hold" "release" "hold-timeout" "give-up" "friend-wait" "busy"; "" out of range
struct ButtonsIn
{
	tf_bot::MeleeFireOutput fire;		// DecideMeleeFire's answer
	bool canAim, inCone, friendInLine, frozen;
	tf_melee::State state; bool attack2Latched;
	bool stabKills;				// JudgeStab( ... ).stab for the current target (ignored once a stab runs)
	bool stabAllowed = true;		// tf_dev_bot_stab (test build), always true in the real game
	float reachDist, stabReach;
	float holdFor;				// s since the Hold began (0 outside it)
	bool releaseKills = true;		// in the Hold: a release now (the strike distance is the current one) would still kill; false keeps the Hold until kStabHoldMaxS
	bool targetGone;			// dead, removed, or no target
};
struct ButtonsOut { bool attack, attack2; Step step; };
// D8.4 / D8.5; never attack and attack2 together
ButtonsOut DecideMeleeButtons( const ButtonsIn &in );
// The forward command while a stab runs (the wind-up and the Hold): the bot never walks into the target (the blade's damage grows with the distance: a target at 20 u takes half),
// it backs off when nearer than kStabBackU (0.6 x speed) and otherwise holds its place; beyond the stab reach (or not stabbing) the command is unchanged (the approach goes on). NaN distance: unchanged.
float StabSpacing( bool stabbing, float reachDist, float stabReach, float speed, float fwd );
}
