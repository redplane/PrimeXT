/*
tf_npc_mission.h - Tactical Force P14f: the NPC mission bit mask and the rules that follow from it (pure, no engine calls)
A mission is a bit mask on CNpcBase: Hunt (find and kill an enemy), Patrol (walk the map), Defend (stay inside a radius of an anchor, by default
the spawn point). Defend is a constraint (an area every goal and chase is kept inside); Hunt and Patrol are activities (what to do with no enemy).
The server (CNpcHuman) and, later, a bot adapter fill Inputs and ask ChooseIdleGoal; the area helpers work on a tf_nav::Graph.
P14q: Idle (1<<5) is a third activity: stand at the anchor, look around, charge what it sees, search, walk back. It decides the idle goal only when it is the
only activity (Idle, or Idle | Defend: the spot is the Defend anchor); with Hunt or Patrol set the P14f row applies unchanged (activities win).
Bits 3 and 4 are reserved for later shared missions (kEscort 1<<3, kHoldArea 1<<4), bits 6 .. 15 too, bits 16 .. 31 for type-specific missions. Unknown bits are
kept by the property (forward compatible saves) but ignored by the rules.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>
#include "nav/tf_nav_graph.h"

namespace tf_npc_mission
{
using MissionMask = uint32_t;
enum Mission : uint32_t { kHunt = 1u << 0, kPatrol = 1u << 1, kDefend = 1u << 2, kIdle = 1u << 5 /* reserved: kEscort 1u << 3, kHoldArea 1u << 4 */ };
constexpr MissionMask kKnown = kHunt | kPatrol | kDefend;		// the P14f combination table (unchanged)
constexpr MissionMask kAllKnown = kKnown | kIdle;		// what Parse, Format and the settings understand

constexpr float kDefaultRadius = 512.0f, kMinRadius = 128.0f, kMaxRadius = 4096.0f;
constexpr float kDefendHeight = 128.0f;		// the area is a cylinder: 2D radius, and this height above and below the anchor
constexpr float kLeashMargin = 128.0f;			// leash = radius + margin
constexpr float kBlurRadius = 384.0f;			// Hunt: the enemy's node is replaced by a random node this close to it
constexpr float kHuntReplan = 5.0f;			// seconds between hunt re-plans (and the age after which a path cost is recomputed)
constexpr float kHuntHold = 15.0f;			// seconds a chosen enemy is kept
constexpr int kHuntCandidates = 4;				// nearest enemies (straight line) whose path cost is compared
constexpr float kDefaultHuntAfter = 20.0f, kMaxHuntAfter = 600.0f;
// P14q Idle: a new look direction every 3 to 6 s, a turn of 45 to 180 degrees to either side; farther than 96 u from its spot it walks back
constexpr float kIdleLookMin = 3.0f, kIdleLookMax = 6.0f, kIdleTurnMin = 45.0f, kIdleTurnMax = 180.0f, kIdleReturnDist = 96.0f;
constexpr int kIdleGoalReturn = 100;			// the NPC's "last idle goal" value for the walk back to the anchor (not an IdleGoal)

enum class IdleGoal : uint8_t { Guard, Wander, Patrol, PatrolInArea, Hunt, Idle };	// Idle appended by P14q
const char *IdleGoalName( IdleGoal g );			// "guard", "wander", "patrol", "patrol_area", "hunt", "idle"; "?" out of range

// P14r: a name table (the zombie says "patrol" for the Defend bit). The forms without a table use DefaultNames().
struct NameBit { const char *name; MissionMask bit; };
struct NameTable { const NameBit *rows; int count; };
const NameTable &DefaultNames( void );			// hunt, patrol, defend, idle
const NameTable &ZombieNames( void );			// idle -> kIdle, hunt -> kHunt, patrol -> kDefend
bool Parse( const char *text, MissionMask &out, const NameTable &names, bool *sawUnknown = nullptr );
// table order; a known bit the table does not name is printed as its decimal value; "none" when no known bit
int Format( MissionMask m, const NameTable &names, char *out, int size );

// Text -> mask. Accepts a decimal number ("3"; unknown bits kept) or names ("hunt|patrol", "HUNT | defend", "hunt,patrol", spaces) or a mix.
// Unknown names are skipped and reported through *sawUnknown. Returns false (out untouched) when no token was valid.
bool Parse( const char *text, MissionMask &out, bool *sawUnknown = nullptr );
// Mask -> "hunt|patrol|defend|idle" (known bits only, that order), "none" when no known bit. Always terminated; returns the length written.
int Format( MissionMask m, char *out, int size );

struct Inputs
{
	MissionMask mask;
	float sinceContact, huntAfter;			// seconds since the last contact, and the Patrol|Hunt threshold
	bool huntTargetAvailable;			// a living enemy exists and a hunt can start
	bool huntTargetInArea;				// ... and at least one lies inside the area (+ leash); only read with Defend
};
IdleGoal ChooseIdleGoal( const Inputs &in );		// the table of the design (4.2); rows are data in the .cpp. P14q: Idle alone (or with Defend) -> Idle, before the table; with Hunt or Patrol the table decides

// P14q Idle. IdleLookDelay: seconds until the next new direction, kIdleLookMin + roll * (max - min), roll clamped to [0,1], NaN -> 0.
// IdleLookYaw: the next ideal yaw = current +- (45 .. 180) degrees, in [0, 360); rollSide < 0.5 turns left (+), else right (-); NaN rolls -> 0 (a 45 degree left turn).
// IdleWantsReturn: farther than kIdleReturnDist (2D) from the spot and not told to idle where it stands; NaN -> false.
float IdleLookDelay( float roll );
float IdleLookYaw( float currentYaw, float rollSide, float rollTurn );
bool IdleWantsReturn( float distToAnchor2d, bool idleHere );
// A setting (cvar text and value): Parse( text ) when it parses (names or a number), else the number (NaN or negative -> 0); masked with kAllKnown either way.
MissionMask SettingMask( const char *text, float numericValue );

float ClampRadius( float r );				// [128, 4096]; NaN -> 512
float ClampHuntAfter( float s );				// [0, 600]; NaN -> 20
bool InsideArea( const tf_nav::Vec3 &anchor, float radius, const tf_nav::Vec3 &p );
float LeashRadius( MissionMask m, float radius );		// radius + 128 with Defend, else a very large value

// Goal inside the area: `desired` itself when it is allowed and inside, else the allowed area node nearest to it (to the anchor when `desired` is
// invalid); -1 when the area has no allowed node.
int ClampGoal( const tf_nav::Graph &g, const tf_nav::Vec3 &anchor, float radius, int desired, tf_nav::AbilityMask am );
// A random allowed node in the same component as `from`, inside the area, minDist .. maxDist (3D, floor points) away; roll in [0,1) picks among the
// candidates in index order. If none lies in that range: any other area node of the component (the relaxed fallback). -1 if none at all.
int PickWanderNode( const tf_nav::Graph &g, int from, tf_nav::AbilityMask am, const tf_nav::Vec3 &anchor, float radius, float minDist, float maxDist, float roll );
// A random allowed node within `radius` (3D, floor points) of `node`, same component, `node` itself included; -1 for an invalid node.
int BlurNode( const tf_nav::Graph &g, int node, tf_nav::AbilityMask am, float radius, float roll );

struct HuntCandidate { int entIndex; float pathCost; bool reachable; bool inArea; };
// Lowest path cost among the reachable (and, with requireInArea, inside) candidates; ties -> lower entIndex. Index into c, -1 if none.
int ChooseHuntTarget( const HuntCandidate *c, int n, bool requireInArea );
}
