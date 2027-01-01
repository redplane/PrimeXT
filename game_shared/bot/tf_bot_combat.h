/*
tf_bot_combat.h - Tactical Force P15o phase B: target choice, the fire decision, weapon rating and pickup rule, the aim error (engine-free)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/combat.cpp (LookupEnemy, DoFirePause, FireWeapon, IsWeaponBadInDistance, SelectBestWeapon)
and basecode.cpp (RateGroundWeapon) @4c364fb. SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by HsK-Dev Blog;
Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team. MIT notice: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_profile.h"

namespace tf_bot
{
// weapon class numbers are tf_weapon_registry's WeaponClass: 0 pistol 1 shotgun 2 rifle 3 marksman 4 sniper 5 submachine gun 6 equipment (the C4)
constexpr int kClassPistol = 0, kClassShotgun = 1, kClassRifle = 2, kClassMarksman = 3, kClassSniper = 4, kClassSmg = 5, kClassEquipment = 6, kClassGrenade = 7, kClassMelee = 9, kClassShield = 10;	// P15as.3/4: a bot carries the knife and slashes with it when no gun is usable (8 = tool);	// P15ac: a grenade is never rated or picked by a bot as a gun; P15ba.10: the ThrowGrenade task selects and throws it
constexpr float kZoomDist = 800.0f;		// scoped weapons zoom above this
constexpr float kTapDist = 1000.0f;		// a non-sniper taps above this
constexpr float kFriendCapsule = 16.0f;

constexpr float kShieldPreferCloseDist = 250.0f;	// P15bb.1 D2: u, a blocked holder this near keeps his place in the target choice (Q15 "very close")
constexpr float kShieldFrontalDeg = 60.0f;		// P15bb.1 D1: a holder with no ShieldView counts as blocked when his shield is in hand and he faces the bot within this angle
constexpr float kShieldDemoteTime = 1.5f;		// P15bb.1 D3: s, a holder whose tactic would be close-in / fall-back is ignored this long while another enemy can be shot

struct TargetInfo { int ent; float dist; bool facingMe, shooting, carriesC4, defusing; bool isVip = false;	// P15ba.6: a VIP scores double, like the C4 carrier
	bool shieldBlocked = false;	// P15bb.1 D1: a shield holder the bot cannot hurt now
	bool shieldException = false;	// P15bb.1 D2: within kShieldPreferCloseDist, or the only enemy shooting at the bot
	bool demoted = false; };	// P15bb.1 D3: forced out for kShieldDemoteTime (wins over the exception, never over the VIP / C4 carrier / defuser)
// P15bb.1: is this candidate skipped in the choice? ( shieldBlocked && !shieldException || demoted ) && !isVip && !carriesC4 && !defusing
bool TargetDemoted( const TargetInfo &t );
// nearer, facing the bot and shooting score higher; the C4 carrier and a defuser score double. Returns the entity, -1 when none. Ties: the first.
// P15bb.1: when at least one candidate is not demoted, the demoted ones are skipped; when all are, all stay candidates (P15ba.8 tactics as before).
int PickTarget( const TargetInfo *t, int n );

constexpr float kBurstMaxPause = 1.0f;
constexpr float kBurstPauseMoving[4] = { 1.0f, 0.6f, 0.35f, 0.2f };	// P15ct.1 (R2): easy, normal, hard, expert: the longest pause after a burst while the bot moves (the accuracy does not recover then)
float BurstMaxPause( Difficulty d, bool moving );		// P15bb.3a: s; a bot never waits longer than this for the weapon's sustained accuracy (it recovers only while the bot stands still)
// P15bb.3a: burst control of a full-auto, non-scoped gun: burstLimit rounds (0 = off), roundsInBurst fired in this run, resumeAccuracy percent, waiting / waited = the pause in progress
struct FireInput { bool canAim, inCone, friendInLine, frozen, semi, burst, scoped, zoomed; float dist, weaponAccuracy, tapAccuracy; bool triggerWasDown; int burstLimit = 0, roundsInBurst = 0; float resumeAccuracy = 0.0f; bool waiting = false; float waited = 0.0f;
	signed char zoomWant = -1; float maxPause = kBurstMaxPause; };	// P15cf.4: -1 the kZoomDist rule (today), 0 a scoped weapon fires unzoomed, 1 it zooms first
// wait: no shot because of burst control (the caller keeps / ends the pause); startWait: the burst is over, start the pause now
struct FireOutput { bool attack, attack2; bool wait = false, startWait = false; };
// weaponAccuracy and tapAccuracy are percent. attack2 toggles the zoom of a scoped weapon (above kZoomDist it wants to be zoomed, below not).
FireOutput DecideFire( const FireInput &in );

// ---- P15as.4: the knife. P15cz.8 (G20, human 2027-01-01) REPLACES "a bot never stabs" (2026-12-09): DecideMeleeFire decides reach, cone and approach; the slash or the stab is tf_bot_melee::DecideMeleeButtons ----
constexpr float kMeleeChaseDirect = 300.0f;	// u: inside this, with a clear line, the bot runs straight at the target
struct MeleeFireInput { bool canAim, inCone, friendInLine, frozen; float reachDist, reach; bool approachUnaimed = false; };	// reachDist: the eye to the target's box (tf_npc_melee::ReachDistance)
struct MeleeFireOutput { bool attack; bool approach; };
// P15cp.2 D2.6: approachUnaimed (a zombie bot) walks toward the target before its reaction time has passed (never attacks then)
// attack = canAim && inCone && !friendInLine && !frozen && reachDist <= reach; approach = canAim && !frozen && reachDist > reach; a NaN reach distance -> neither
MeleeFireOutput DecideMeleeFire( const MeleeFireInput &in );
// may this carried weapon be chosen? A shield is never chosen by a bot (P15ba.6: the bot VIP carries it on his back); a gun with no rounds at all (clip 0 and reserve 0) is not usable while a melee weapon is carried; maxClip <= 0 (no magazine) is always usable
bool WeaponUsable( int weaponClass, int clip, int maxClip, int reserve, bool carriesMelee );
// switch from the weapon in hand to the best one? The usual rule is best >= active + 15; a melee weapon in hand gives way to any usable gun (best is a gun, never a melee weapon)
bool ShouldSwitchWeapon( int activeClass, float activeScore, int bestClass, float bestScore );

float RateWeapon( int weaponClass, float dist, Difficulty d, Personality p );	// 0..100 higher is better at this distance
// Replace the carried primary only by a better class, never while an enemy is known. carriedClass < 0: no primary.
bool ShouldPickUp( int carriedClass, int groundClass, Difficulty d, Personality p, bool enemyKnown );
int PickUpRank( int weaponClass, Difficulty d, Personality p );	// P15cq.1: the rank ShouldPickUp compares (Rifle 5, Marksman 4, SMG 3, Shotgun 2, Sniper 1 or 6 for a Careful bot of difficulty 2-3; other classes 0)

// ---- phase D (6.9): ammo discipline, last-seen fire, unlimited reserve ----
constexpr float kLowAmmoFraction = 0.2f;		// low = clip <= max( 1, floor( 0.2 x maxClip ))
constexpr float kSwitchDist = 1200.0f;			// switch to the secondary only when the enemy is this near or nearer
constexpr float kLastStandDist = 400.0f;
constexpr float kCoverKnownDist = 1500.0f;
constexpr float kLowAmmoPickupChance = 0.80f;		// human 2026-12-03: low ammo, fighting, nothing to switch to: 80 % go to the nearest weapon
constexpr float kLowAmmoPickupRadius = 800.0f;		// the search radius (straight line; the walk is planned along the waypoints, a path over kLowAmmoPathCost gives it up)
constexpr float kLowAmmoPathCost = 1200.0f;
constexpr float kLastSeenMaxDist = 2000.0f;

bool MagazineLow( int clip, int maxClip );		// maxClip <= 0 (no magazine): false
// the roll of the low-ammo pickup, drawn once per low-ammo occurrence: roll in [0,1) -> true below 80 %
bool LowAmmoPickupWon( float roll );
struct AmmoInput
{
	bool low;				// the weapon in hand is low
	bool enemySeenRecently;			// an enemy Seen now or lost less than 2 s ago: the bot is fighting
	bool enemyKnownNear;			// a Seen or Server enemy within kCoverKnownDist
	float enemyDist;
	bool otherLoaded;			// another carried weapon has a magazine that is not low (something to switch to)
	bool otherLow;				// there is another weapon and it is low too
	bool pickupWon;				// the occurrence's roll came up (80 %)
	bool pickupAvailable;			// a reachable weapon within the radius was found
};
// the table of 6.9.1 plus the pickup rule: None when not low. Order: switch, last stand (nothing to switch to, enemy Seen within 400 u: cover would be death),
// pickup (fighting, nothing to switch to, roll won, a weapon in reach), cover (an enemy known near), reload (no enemy near)
AmmoAction DecideAmmo( const AmmoInput &in );

struct LastSeenInput { bool ownSighting; float sinceLost, window, dist; bool tracePasses, friendInLine, magazineLow, phaseAllowsFire; int roundsFired, roundBudget; bool seenAgain; };
// true = fire this frame; false with why = the reason to give up (None: just no fire, e.g. the bot never had a sighting)
bool DecideLastSeenFire( const LastSeenInput &in, LastSeenStop &why );
int LastSeenRounds( bool automatic, bool semiOrBurst, bool sniperOrShotgun );	// per lost sighting: automatic 5, Semi / Burst 3, sniper and shotgun 1

// P15t (replaces the P15o top-up): a bot whose reserve is 0 gets 1 or 2 magazines (the caller rolls magazines), min( magazines * maxClip, maxCarry );
// magazines is clamped to 1..2; a reserve above 0, disabled or no magazine: unchanged
int BotReserveRefill( int reserve, int maxClip, int maxCarry, bool enabled, int magazines );
// The reserve a bot spawns with: the same 1 or 2 magazines, whatever the current reserve is; disabled or no magazine: reserve unchanged
int BotSpawnReserve( int reserve, int maxClip, int maxCarry, bool enabled, int magazines );

// the aim: accuracy percent from the time the target has been kept in view, and the shot direction deviated from the axis by that error
// P15bb.3: kept for its self-test and no longer called by the bot code (tf_bot_aim.h: BotAimAccuracy / BotAimDirection, the accuracy as a hit share)
float AimAccuracy( const DifficultyRow &row, float timeOnTarget );
Vec3 AimDirection( const Vec3 &axis, const DifficultyRow &row, float timeOnTarget, float rollA, float rollB );
}
