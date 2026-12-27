/*
tf_bot_split.h - Tactical Force P15bb.4: bots split the team across bomb sites and escape zones from experience (engine-free, pure)
A per-map table of what happened at each target (deaths, plants, defuses, explosions, VIP escapes and kills), decayed every round, and the pure decisions
built on it: the Special Force defence of a de_ map, the Rebel attack (all together or split), the Rebel zone guards of a VIP round.
In the spirit of SyPB's experience tables (per-goal values raised or lowered by what a team met there); no SyPB code is ported.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_sites.h"

namespace tf_bot
{
constexpr float kTargetRegion = 1024.0f;	// u: a death within this distance of a target's centre counts for that target
constexpr float kExpDecay = 0.8f;		// every counter x this at each round end
constexpr float kStackShare = 0.6f;		// the top target's share at or above this: the team stacks on it
constexpr float kAttackSplitChance = 0.35f;	// a Rebel team of kSplitMinBots with two near-equal sites splits with this chance
constexpr float kAttackNearTie = 0.2f;		// the two best site weights within 20 % of each other
constexpr int kSplitMinBots = 4;

enum class TargetKind : unsigned char { Site = 0, Zone, Hostages };	// P15cm.6: Hostages (the hostage groups of a hostage rescue map)
// team 0 Rebel, 1 Special Force. An event is recorded under the team that did it: Rebel: plants, explosions, attackedNoPlant, vipKills; Special Force: defuses, escapes.
struct TeamExp { float deaths, enemyDeaths, plants, defuses, explosions, attackedNoPlant, presence, escapes, vipKills, rescues; };	// P15cm.6: rescues (Special Force: the hostages rescued from a group)
struct TargetExperience { int targets; TargetKind kind; TeamExp team[2][kMaxSites]; int rounds; };
void ResetExperience( TargetExperience &e, int targets, TargetKind kind );
void DecayExperience( TargetExperience &e );		// x kExpDecay on every counter (the presence is an average and is kept), rounds++
enum class ExpEvent : unsigned char { Death = 0, Plant, Defuse, Explode, AttackedNoPlant, Escape, VipKill, Rescue };	// P15cm.6: Rescue (recorded under Special Force at the group the hostage came from)
const char *ExpEventName( ExpEvent ev );
// out-of-range team / target ignored; Death adds `deaths` to the team and `enemyDeaths` to the other team
void AddEvent( TargetExperience &e, int team, int target, ExpEvent ev, float amount = 1.0f );
void SetPresence( TargetExperience &e, const float *sfShare, int targets );	// the Special Force share near each site: a running average ( 0.5 old + 0.5 new )
// higher = the team lost there: SF site 3 explosions + plants + 0.5 deaths - 2 defuses - 0.25 enemy deaths; Rebel site 2 attackedNoPlant + 0.5 deaths - plants
// - 3 explosions - 0.25 enemy deaths; Rebel zone 3 escapes + 0.5 deaths - 2 vipKills; Special Force at a zone 0;
// P15cm.6 Rebel at a hostage group 3 rescues + 0.5 deaths - 0.25 enemy deaths (rescues = the Special Force count of that group); Special Force at a hostage group 0
float LossScore( const TargetExperience &e, int team, int target );

enum class SplitMode : unsigned char { None = 0, Stack, Split };
const char *SplitModeName( SplitMode m );		// "none" "stack" "split"
struct DefenceIn { const TargetExperience *exp; int team; int targets; const bool *reachable; int bots; };
struct DefenceOut { SplitMode mode; int count[kMaxSites]; float share[kMaxSites]; int top; };
// the allocation of `bots` over the reachable targets (SF at sites, Rebel guards at zones). Weight 1 + max( 0, loss ); the top share >= kStackShare stacks
// (every other reachable target keeps one watcher while there are bots for it), else the largest-remainder split with at least one per target.
DefenceOut DecideDefence( const DefenceIn &in );
float ExpAttackFactor( const TargetExperience &e, int target );	// the Rebel plan weight factor, 0.25 .. 3
struct AttackIn { const float *planWeights; int targets; const bool *reachable; int bots; int plan; float roll; };	// roll: the split roll; plan: the site already picked
struct AttackOut { SplitMode mode; int plan, second; int secondCount; };
AttackOut DecideAttack( const AttackIn &in );
int PickWeighted( const float *weights, int n, float roll );	// the index the roll falls on (negative weights are 0); -1 when every weight is 0
int ZoneGuardCount( int rebelBots, int zones );		// ceil( n / 2 ) when zones >= 2, else 0
}
