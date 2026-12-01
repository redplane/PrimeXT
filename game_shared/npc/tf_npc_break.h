/*
tf_npc_break.h - Tactical Force P14g: the rules for an agent that breaks a destroyable obstacle (func_breakable) in its way (engine-free)
Which entities qualify, whether an explosive one is safe to shoot, what breaking costs against walking around, the choice between the two
(always break when it is the only way, a chance when it is only a shortcut), the memory of the roll, the give-up rule and the aim points.
An NPC and a later bot use the same functions.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>
#include "nav/tf_nav_types.h"

namespace tf_npc_break
{
constexpr float kDefaultChance = 30.0f;		// percent: a shortcut through a breakable is taken this often
constexpr float kDefaultMaxHealth = 300.0f;
constexpr float kDefaultGiveUp = 15.0f;		// s of shooting
constexpr int kGiveUpMagazines = 2;		// magazines emptied without lowering the health
constexpr float kMemoSeconds = 30.0f;
constexpr float kAvoidSeconds = 60.0f;		// a link an NPC gave up on is avoided this long
constexpr float kReachBreakDist = 384.0f;	// an NPC starts shooting a breakable on its way from this far when it has a clear line
constexpr float kBlastScale = 2.5f;		// blast radius = explosion magnitude x this (Half-Life env_explosion)
constexpr float kHugeCost = 1.0e6f;
constexpr int kMaterialUnbreakableGlass = 7;	// func_break.h matUnbreakableGlass

float ClampChance( float percent );		// 0 .. 100; NaN gives the default
float ClampMaxHealth( float health );		// 1 .. 100000; NaN gives the default
float ClampGiveUp( float seconds );		// 5 .. 120; NaN gives the default

struct BreakableInfo
{
	bool isBreakable;		// a func_breakable
	bool isPushableBreakable;	// a func_pushable with its breakable flag
	bool triggerOnly;		// SF_BREAK_TRIGGER_ONLY
	bool takesDamage;
	float health;
	int material;
	float explodeMagnitude;		// 0 = not explosive
};

// func_breakable or a breakable func_pushable, not trigger-only, takes damage, 0 < health <= maxHealth, not unbreakable glass
bool Qualifies( const BreakableInfo &b, float maxHealth );
// An explosive one is shot only from outside the blast radius (kBlastScale x magnitude, measured to the nearest point of the box) with no ally inside it
bool ExplosiveSafe( const tf_nav::Vec3 &npc, const tf_nav::Vec3 &boxMin, const tf_nav::Vec3 &boxMax, float magnitude, const tf_nav::Vec3 *allies, int allyCount );
// seconds to break (health / damage per second) x run speed, i.e. the walking distance it is worth; dps <= 0 or NaN gives kHugeCost
float BreakCost( float health, float weaponDps, float runSpeed );

enum class GoalKind : uint8_t { Hunt, Chase, Search, Investigate, Return, Patrol, Wander };
enum class Choice : uint8_t { Break, Detour, NoPath };
struct SearchOutcome { bool found; float cost; bool usesBreakable; };

// Both routes exist and the one through a breakable is cheaper: only then a roll is made
bool NeedsRoll( const SearchOutcome &clear, const SearchOutcome &brk );
// clear = the search with the breakable links closed, brk = the same with them open (extra cost included). roll is in [0, 100): Break when roll < chancePercent.
// A patrol or wander goal never breaks to reach a goal that has no other way (Q9): NoPath.
Choice Decide( const SearchOutcome &clear, const SearchOutcome &brk, GoalKind kind, float roll, float chancePercent );

// The last 4 (breakable, goal) rolls, kept 30 s so a re-plan does not roll again
class RollMemo
{
public:
	bool Lookup( int serial, int goalId, float now, bool &broke ) const;
	void Store( int serial, int goalId, float now, bool broke );
	void Clear( void );
private:
	struct Entry { int serial, goalId; float time; bool broke; bool used; int seq; };
	Entry m_e[4] = {};
	int m_seq = 0;
};

struct GiveUp { float started; int shots; int magazines; float healthAtStart; };
bool ShouldGiveUp( const GiveUp &g, float now, float giveupSeconds, float healthNow );
// One magazine was emptied: progress (the health went down since the baseline) restarts the count, no progress adds one
void NoteMagazine( GiveUp &g, float healthNow );

// 9 points of the box to aim at: the centre first, then the 8 points at a quarter of the half extents (every sign combination). Returns 9.
int AimPoints( const tf_nav::Vec3 &mins, const tf_nav::Vec3 &maxs, tf_nav::Vec3 *out );
}
