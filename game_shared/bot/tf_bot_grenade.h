/*
tf_bot_grenade.h - Tactical Force P15ba.10: bots carry and throw explosive grenades and flashbangs (pure, engine-free, compiled into both DLLs)
The decision (which grenade, if any, at an opportunity), the safety rules (never hurt self or team), the aim (the view pitch that makes the real throw land on a
point, from the grenade's own physics in tf_grenade), the spam rule (a team spot table) and the round give counts. The traces, the memory and the task are the server's
(server/bot/tf_bot_grenade_run.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kThrowCooldown = 8.0f, kTeamSpotTime = 4.0f, kTeamSpotRadius = 300.0f;
constexpr float kFragSafetyMargin = 32.0f, kThrowShortFraction = 0.15f, kLandTolerance = 48.0f;
constexpr float kGroupRadius = 150.0f, kPushDesire = 89.0f, kMinPushTime = 1.5f;
// P15ba.11: the tuning (measured: of 125 opportunities in 5 dust2 rounds none threw; the bot stood 800 u from the enemy, beyond the 470 u throw reach, and the position was forgotten before he came near)
constexpr float kFlashCandRadius = 400.0f;	// the flash landing may be this far from the enemy's known position (was 300; the flash reaches 590 u and fades with the distance)
constexpr float kRoutePassDist = 600.0f, kRouteLookAhead = 1000.0f;	// a mission move whose next kRouteLookAhead of path passes within kRoutePassDist of a known enemy (was 400 / 600)
constexpr float kHuntMatchRadius = 500.0f;	// a hunt: a known enemy within this of the hunt point (was 300)
constexpr float kKnownFresh = 10.0f, kHeardFresh = 6.0f;	// how long the bot trusts a known position for a throw (was 6 / 4): long enough to walk into the throw reach
constexpr float kDuelMinTime = 3.0f;		// a duel on one target this long, then he is out of view, is a duel opportunity (was 6)
constexpr float kRetryAfterFail = 1.0f;		// a failed landing search is repeated this soon while the opportunity lasts (was 2)
constexpr float kFragCandRadius = 250.0f;	// P15ba.11: a frag may land this near the enemy's position (a choke or room ahead), not only on it; inside the blast radius (315)
constexpr int kFragCandTries = 6;
// P15ba.11: the entry flash. A bot pushing along a mission path flashes the room / choke ahead before he walks in, without a known enemy (a believed one: the objective is where the enemy is).
constexpr float kEntryMinAhead = 150.0f, kEntryMaxAhead = 500.0f;	// the unseen path node ahead (path distance from the bot) that the flash covers
constexpr float kEntryWill = 1.0f;			// the share of the throw willingness an entry flash takes (one roll per kEntryRollGap)
constexpr float kEntryRollGap = 4.0f;		// seconds between entry rolls of one bot
constexpr int kEntryMinFlash = 1;			// an entry flash needs this many flashbangs (real hunts are rare: the flashbangs are better spent on entries than carried unused)
bool EntryRole( Role r );					// the roles that push into a position: Rush, Hunt, Search, Escort, Fetch			// at most this many traced aims for the nearby landings per search
constexpr float kThrowAbortSeenDist = 300.0f;	// an enemy in view this near during the pin pull aborts the throw
constexpr int kTeamSpotMax = 32;
constexpr float kFlatFloorNormalZ = 0.98f;	// the flight must first meet a flat floor (about 11 degrees at most): on a slope the grenade rolls away from the aim
constexpr float kImpactSafeFraction = 0.75f;	// a frag may first land no nearer the thrower than this fraction of its blast radius (the roll after the first bounce is never exactly known)
constexpr float kPlanSpotHold = 3.0f;		// a planned throw holds its spot this long before the release (then kTeamSpotTime from the release)

// P15bb.1 D4 (Q18): a gun target in plain view is shot, not grenaded. A grenade is planned or kept only against a Group (2+ Seen enemies within kGroupRadius)
// or when no gun target is in view (the enemy is behind cover). opp None -> false.
constexpr float kGrenadeLostGrace = 0.6f;	// s: a Duel / Hunt opportunity needs the enemy unseen this long (a one-tick loss of sight never starts a throw)
constexpr float kGunTargetRange = 2500.0f;	// u: a gun target is within this (the perception sphere)
float ThrowWill( Difficulty d );		// Easy 0.4, Normal 0.75, Hard 0.9, Expert 1.0 (P15ba.11; was 0.3 / 0.6 / 0.85 / 1.0)
// P15cf.5 (human 2026-12-23: hard and expert bots throw grenades more often): the chance is 1.5 (hard) and 2 (expert) times a normal bot's, capped at 100 %; the waits
// between rolls and throws are divided by the same multiplier (the chance alone caps equal for both). The carry cap (kBotGrenadeCarry) is unchanged.
float ThrowMultiplier( Difficulty d );		// 1, 1, 1.5, 2 (an unknown difficulty: 1)
float ThrowChance( Difficulty d );			// ThrowWill for Easy / Normal, min( 1, ThrowWill( Normal ) x ThrowMultiplier ) for Hard / Expert
float ThrowCooldownFor( Difficulty d );		// kThrowCooldown / ThrowMultiplier
float EntryRollGapFor( Difficulty d );		// kEntryRollGap / ThrowMultiplier
enum class Opportunity : unsigned char { None = 0, Hunt, Route, Duel, Group, Shield, Entry, GhostCharge, Zombie };
struct GunVsGrenadeIn { Opportunity opp; bool gunTargetInView; bool shootingGroupMember = false; };	// P15bb.1a: the bot is already firing at a gun target of the group
bool GrenadeOverGun( const GunVsGrenadeIn &in );	// P15bb.1 D4 (P15bb.1a: a Group is refused while the bot is already shooting a gun target): true: opp == Group, or (opp != None and no gun target in view); false otherwise
const char *OpportunityName( Opportunity o );	// "none" "hunt" "route" "duel" "group" "shield" "entry" "ghost-charge" "zombie"

// P15ci.5b (D5.7a, gap 1): a human bot of a Zombie match throws at a zombie on its way, seen or not. Before this the only opportunities were an unseen enemy (a duel, a hunt, a route: the
// zombie was 30 to 100 m away and no landing existed) and a group of two in view; a single zombie in plain view is a gun target, so no throw was ever planned. The zombie opportunity needs
// the zombie between kZombieThrowMinU (the frag's blast radius 315 + the safety margin 32, rounded up: nearer is a self-blast) and kZombieThrowMaxU. A zombie within the throw's reach
// (kZombieReachU) is the aim point; a farther one is met by a landing kZombieLandU from the thrower on the line to him: the spot he runs through. It is always a frag first, then a flashbang.
constexpr float kZombieThrowMinU = 360.0f, kZombieReachU = 440.0f, kZombieLandU = 420.0f, kZombieThrowMaxU = 900.0f;
// A frag takes 4 s to burst: a zombie that runs at the bot is on the bot by then, so a frag is for a zombie that stays about (it gathers, stalks, waits: at most kZombieSlowU u/s, led by
// kZombieLeadS s along his velocity); a faster one gets the flashbang (1.5 s fuse, 590 u radius: it blinds the zombie who runs through and looks at the burst).
constexpr float kZombieSlowU = 80.0f, kZombieLeadS = 3.0f;
bool ZombieFragWorks( float zombieSpeedU );	// speed <= kZombieSlowU (NaN: false)
float ZombieAimDistU( float zombieDistU );	// the distance from the thrower to the aim point along the line to the zombie; < 0: no throw (too near, too far, NaN)
enum class GrenadeKind : unsigned char { None = 0, Frag, Flash };
const char *GrenadeKindName( GrenadeKind k );	// "none" "frag" "flash"

struct GrenadeIn
{
	bool live, frozen, blind, busyTask;
	Opportunity opp;
	bool willRoll;					// the once-per-opportunity roll won
	bool hasFrag, fragLanding, fragCooldown;	// fragLanding: a valid frag landing was found (FragSafe); fragCooldown: still cooling down (own or team spot)
	bool hasFlash, flashLanding, flashCooldown;
	bool willPush;					// the opportunity is followed by a push (Hunt, Route, Duel, Shield)
};
GrenadeKind DecideGrenade( const GrenadeIn &in );	// None when a gate fails; a flash before a frag when a push follows; a group is always a frag

// D4: the frag lands where the bot's eye and every teammate are outside blastRadius + kFragSafetyMargin (a NaN distance is unsafe)
bool FragSafe( float botToLanding, float blastRadius, const float *teammateToLanding, int nTeam );

// D3: a flash landing, the traces done by the caller
struct FlashCand { bool botEyeBlocked; float botEyeDist; bool enemyEyeClear; bool teammateClearWithin; bool reachable; float toEnemy; };
// -1 none; the valid one nearest the enemy. P15cj.1 (D11): throwerImmune (a living ghost is immune to the flash, so are his teammates) skips the thrower's-own-eye and the teammates'-eye tests
int PickFlashLanding( const FlashCand *c, int n, float flashRadius, bool throwerImmune = false );
// P15cj.1 (D9): a flashbang at a target that is immune to it (a living ghost) is wasted
bool FlashUseful( bool targetImmune );

// D5: the real throw's flight. eyeHeight = the eye above the feet (the release point is eye + 16 u along the launch direction); view pitch: engine sign (negative = up)
bool GrenadeViewPitch( int grenadeWeaponId, float eyeHeight, float horiz, float dz, float &pitchOut, bool lob = false );	// the low arc (lob: the high arc, P15ba.11: over a wall or a crate) to a point horiz away (flat) and dz above the eye; false beyond reach
int GrenadeArc( int grenadeWeaponId, float eyeHeight, const Vec3 &eye, float viewPitch, float viewYaw, Vec3 *out, int max );	// points 0.05 s apart from the release point (no bounce)
int GrenadeArcLong( int grenadeWeaponId, float eyeHeight, const Vec3 &eye, float viewPitch, float viewYaw, Vec3 *out, int max );	// P15ba.11: the same up to 61 points (3 s), for the lob
Vec3 AimPointFor( const Vec3 &from, const Vec3 &landing );	// the landing pulled kThrowShortFraction of the horizontal distance toward `from` (the roll after the bounce)

// D7: the team spot table
struct TeamSpot { Vec3 pos; float until; };
bool SpotTaken( const TeamSpot *spots, int n, const Vec3 &p, float now );

// P15bv.4 (human 2026-12-16): a grenade type carries up to 5 (tf_grenade::kMaxPerSlot), a human the count of his loadout; a bot never holds more than 2 of a type, pick-ups included
constexpr int kBotGrenadeCarry = 2;
inline int GrenadeCarryFor( bool isBot, int maxCarry ) { return ( isBot && maxCarry > kBotGrenadeCarry ) ? kBotGrenadeCarry : maxCarry; }

// D1: what a bot carries at a round start: the target counts (frag, flash)
struct GrenadeCounts { int frag, flash; };
GrenadeCounts BotGrenadeCounts( bool bannedFrag, bool meleeOnly, bool isVip, const int held[2], const int maxCarry[2], bool ghostRebel = false, bool bannedFlash = false );	// P15cq.1: bannedFlash (a Rebel of a hostage round) gives no flashbang	// P15cf.6: a Ghost Rebel bot carries no frag and exactly tf_ghost_rules::kGhostBotFlashbangs flashbang
}
