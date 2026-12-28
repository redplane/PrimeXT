/*
tf_bot_climb.h - Tactical Force P15cj: how a melee chaser (the zombie bots) reaches a target on higher ground (engine-free, both DLLs)
A target on a crate, a ledge or a balcony stood out of the zombies' reach on cs_italy_cz: the straight chase (a clear line within 300 u) walked the zombie to the foot of the
target's platform and it stood there, and a target on a node of another part of the waypoint graph made every zombie wait where it stood. The rules:
  - the straight chase is only for a target about level with the chaser (ChaseDirectOk); above or far below it the chaser follows the waypoint path;
  - the last leg: within kClimbFlatU of a target kClimbMinU to kClimbCrouchMaxU above the feet the chaser jumps (a ledge up to the standing jump) or crouch-jumps (up to the crouch jump);
  - the goal node of the walk is a node the chaser can walk to (its own part of the graph) and, for a target on higher ground, one whose floor is within the climb reach below the target.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot_climb
{
constexpr float kDirectUpU = 24.0f, kDirectDownU = 100.0f;	// u: the straight chase when the target's feet are at most this above / below the chaser's feet
constexpr float kClimbMinU = 20.0f;				// u: a target less than this above is a step away (a walk)
constexpr float kClimbFlatU = 240.0f;				// u: the last leg starts within 6 m (across) of the target
constexpr float kStandJumpU = 41.0f;				// u: a ledge up to this is a standing jump (tf_nav::kStandJumpMax)
constexpr float kClimbCrouchMaxU = 62.0f;			// u: the crouch-jump reach (tf_nav::kJumpReachCrouch)
constexpr float kClimbTryU = 66.0f;				// u: a ledge up to this is still tried with a crouch-jump (a rounded height); higher is out of reach
constexpr float kClimbGiveUpS = 4.0f, kClimbPauseS = 6.0f;	// s: a climb that gains nothing for this long is dropped for kClimbPauseS
constexpr float kClimbGainU = 8.0f;				// u: the height that counts as progress
constexpr float kLedgeApproachU = 120.0f, kLedgeApproachSpeed = 90.0f;	// italy-balcony-waypoints: the last 120 u of a crouch-jump link on the ground a zombie walks at most this fast (u/s): at 250 u/s it overshot the ledge along the wall
constexpr float kApproachMaxU = 900.0f;				// u: a goal node is looked for within this of the target
#ifdef TF_DEV_TESTS
void SetP3Legacy( bool on );		// evidence only (tf_test_zreach p3legacy 1): the climb retry, the under-fire rule and the shove as of tf-base-421 (before P15cp.3)
bool P3Legacy( void );
void SetLegacy( bool on );		// evidence only (tf_test_zreach legacy 1): the chase as it was before P15cj
bool Legacy( void );
#else
inline bool Legacy( void ) { return false; }
inline bool P3Legacy( void ) { return false; }
#endif
enum class ClimbKind : unsigned char { None = 0, Jump, CrouchJump, TooHigh };
const char *ClimbKindName( ClimbKind k );			// "none" "jump" "crouch-jump" "too-high"

// rise: the target's feet above the chaser's feet; flat: the distance across. NaN -> None.
ClimbKind ClimbFor( float flatU, float riseU );
// the straight chase (walk straight at the target) is only for a target about level: riseU within [-kDirectDownU, kDirectUpU]; NaN -> false
bool ChaseDirectOk( float riseU );

// The ledge to climb first when the target is out of reach (a stack of crates, steps and balconies the waypoint file never linked): the landing spots looked for round the chaser. Each is
// a floor riseU above the chaser's feet, distToTargetU from the target (3D), clear: the standing hull fits there. A usable one rises kClimbMinU to kClimbCrouchMaxU, is clear and brings the
// chaser at least kLedgeGainU nearer the target (curDistU is the chaser's own distance); the nearest to the target wins. -1: none. NaN in an entry skips it; a NaN curDistU -> -1.
constexpr float kLedgeGainU = 8.0f;
struct LedgeCand { float riseU; float distToTargetU; bool clear; };
int PickLedge( const LedgeCand *c, int n, float curDistU );

struct NodeCand { float flatU; float floorZ; float distU; bool walkable; };		// flatU / distU: from the target; walkable: the chaser can walk to it (its part of the graph)
// The goal node for a walk to a target whose feet are at targetZ. The walkable candidates only; among them the nearest (distU) wins unless it lies more than kClimbCrouchMaxU below the
// target's feet, in which case the nearest walkable candidate whose floor is within [targetZ - kClimbCrouchMaxU, targetZ + kDirectUpU] wins when there is one. -1: none walkable. NaN input -> -1.
int PickApproachNode( const NodeCand *c, int n, float targetZ );

// ---- P15cp.3: a zombie bot's failed climb is tried again soon (human 2026-12-28) ----
constexpr float kZombieClimbRetryS = 3.0f, kZombieClimbFailWindowS = 60.0f, kZombieClimbLongAvoidS = 20.0f, kUnderFireS = 1.0f;
constexpr int kZombieClimbMaxFails = 6;
// Seconds a zombie bot avoids a failed link: a jump link -> kZombieClimbRetryS (kZombieClimbLongAvoidS once failsInWindow >= kZombieClimbMaxFails);
// a walk link -> todayS (the caller's existing avoid); NaN / negative todayS -> todayS unchanged.
float ZombieLinkAvoidS( bool jumpLink, int failsInWindow, float todayS );
bool ZombieReportsLink( bool jumpLink );			// false for a jump / crouch-jump link: the failure is never reported map-wide
bool TryCounts( float sinceHurtS, float sinceShoveS );	// false when either is within kUnderFireS (NaN counts as long ago): a try lost under fire teaches nothing
}
