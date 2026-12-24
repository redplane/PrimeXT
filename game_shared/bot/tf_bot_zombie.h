/*
tf_bot_zombie.h - Tactical Force P15ci.5: the human-side bots of a Zombie match (engine-free, both DLLs)
The personality names, the hunt-or-hold roll, the drift of a neutral bot that was infected twice, the camp spot score, the groups, "grouped or alone", the back-away rule, the fire mode
a grouped or lone bot wants and the guard of a grenade against the humans near its aim point. Server side: server/bot/tf_bot_zombie_server.h and tf_bot_zombie_run.cpp.
See TACTICAL_FORCE.md "Bots in a Zombie match (P15ci.5)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_weapon_tactics.h"

namespace tf_bot
{
constexpr float kGroupRadiusM = 6.0f, kBackAwayM = 8.0f, kBackAwayClearBehindM = 4.0f, kSpotSeparationM = 6.0f;	// D5.4 - D5.6
constexpr int kGroupMax = 4, kGroupedMates = 2, kDriftInfectedRounds = 2;						// D5.3 - D5.5
constexpr float kCampHeightCapU = 384.0f, kCampHeightStepU = 48.0f;							// D5.4: the score counts a height gain up to 8 m, one point per 48 u
constexpr int kCampApproachCap = 8;												// D5.4: the score counts at most 8 ways in
enum class HumanRole : unsigned char { None = 0, Hunter, Holder };

const char *ZombieTraitName( Personality p );			// D5.1 (Z26): Normal "neutral", Rusher "aggressive", Careful "defensive"; anything else "?"
const char *HumanRoleName( HumanRole r );			// "none" "hunter" "holder"
float HuntChance( Personality p );				// D5.2 (Z27): Rusher 0.8, Normal 0.5, Careful 0.2
HumanRole RollRole( Personality p, float roll );		// roll < chance -> Hunter, else Holder; NaN -> Holder
bool RerollAllowed( HumanRole r, int livingGroupMates, bool rerolled );	// a Holder whose group has no living human other than him rolls once more
Personality DriftedTrait( Personality base, int infectedRounds );	// D5.3 (Z28): Normal -> Careful from kDriftInfectedRounds; Rusher and Careful never change
// D5.4: higher is better, < 0 = not reachable in the countdown (or an unusable input: NaN, negative path, no speed, no time)
float CampSpotScore( float heightAboveSpawnU, int approaches, float pathU, float countdownLeft, float runSpeed );
bool IsGrouped( int matesWithinRadius );			// D5.5: at least kGroupedMates other living humans within kGroupRadiusM
bool BackAway( float nearestZombieU, bool floorBehind, bool zombieBehindWithin4m );	// D5.6
// D5.7: the fire mode of a rifle or SMG: grouped -> full auto; alone -> burst, else semi, else full auto in short bursts of 2 (roll < 0.5) or 3; every other kind -> mode 0 (leave as today)
ModeWant ZombieModeWant( WeaponKind k, bool grouped, int supportedMask, float roll );
// D5.7a: a grenade is never thrown when a living human (bot or player, the thrower excluded) stands within `radiusU` of the aim point; NaN counts as inside
bool GrenadeHumanGuard( const float *humanDistU, int n, float radiusU );	// true = the throw may go on
// D5.4: groups of at most kGroupMax: the first unassigned bot and its nearest unassigned bots (the order of the array decides ties). group[i] = 0..; returns the number of groups
struct GroupPos { float x, y, z; };
int MakeGroups( const GroupPos *p, int n, int *group );
}
