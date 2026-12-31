/*
tf_bot_hostage.h - Tactical Force P15cm.6: the bots in a hostage rescue round (engine-free, pure; compiled into both DLLs)
What a Special Force bot does about the hostages (go to a group, call it, lead it to a rescue zone, go back for a refused or fled hostage), how the Rebel bots'
hostage groups are formed, when a bot walks instead of runs while it leads, and when a shot is held because a hostage stands in the line of fire (H37, H38, H44).
A bot uses the same Use rule and the same rolls as a human: nothing here knows a hostage's characteristic or its roll (the server fills a view only with what a
player could see: where it is, whether it follows somebody, whether it cowers, and what the bot itself learned from a failed close call).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_hostage_control.h"

namespace tf_bot
{
constexpr float kHostageUnitsPerMeter = 39.37f;
constexpr float kHostageGroupRadius = 6.0f * kHostageUnitsPerMeter;	// hostages within 6 m of each other form one group (single link)
constexpr float kLeadLag = 6.0f * kHostageUnitsPerMeter;		// the leader walks when his farthest follower lags more than this
constexpr float kTargetHoldS = 4.0f;					// the first seconds after a walk target is chosen it is kept while it stays a candidate (a re-plan on every change made the bots turn on the spot)
constexpr float kClaimedPenalty = 1.6f;					// a hostage a teammate works on counts this much farther when the walk target is picked
constexpr float kStartSpreadS = 4.0f;					// every Special Force bot leaves the spawn within this many seconds of the round going live (a ragged line, not five bots in one doorway)
constexpr float kKeepTargetFactor = 1.3f;				// the hostage the bot walks to is kept unless another one is more than 23 % nearer (1 / 1.3)
constexpr float kLeadLagHysteresis = 2.5f * kHostageUnitsPerMeter;	// a walking leader runs again only when the lag is below kLeadLag minus this
constexpr float kLeadWaitLag = 14.0f * kHostageUnitsPerMeter;		// a follower this far behind: the leader goes back to it instead of on to the zone
constexpr float kCallStand = 1.6f * kHostageUnitsPerMeter;		// a bot calls from within this (inside the 2 m close range: every characteristic follows, H17)
constexpr int kMaxTurnBacks = 2;						// P15cm.7c (H50): a leader turns back for a straggler at most this many times per escort (the count starts again after kTurnBackReset s of no lag)
constexpr float kTurnBackReset = 30.0f;
constexpr float kTurnBackMaxDist = 30.0f * kHostageUnitsPerMeter;		// a straggler farther than this is not fetched: the leader goes on with the others
constexpr float kTurnBackMaxTime = 20.0f;					// a turn-back that has not brought the straggler in line after this many seconds is over (it counts as a trip)
constexpr float kLeadWaitMax = 6.0f;						// a leader whose follower lags (it has a route) first stands still for up to this many seconds instead of walking back
constexpr int kMaxLeadFollowers = 4;						// a leader collects up to this many: every hostage of a normal map in one trip (P15cm.6b: 2 before; the follow tie-break, tf_hostage_rules::YieldsTo, ended the doorway deadlock that cap worked around)
constexpr float kCollectRange = 8.0f * kHostageUnitsPerMeter;		// a leader first calls the other callable hostages of the group within this, up to kMaxLeadFollowers followers (a player collects the group too)
constexpr float kCallAimTime = 0.25f;					// seconds on target before the Use press
constexpr float kCallRepeat = 0.6f;					// at most one Use press per this
constexpr float kCallJudge = 0.5f;					// seconds after a close press the bot looks whether the hostage follows; none: the hostage refuses it
constexpr float kHostageBodyRadius = 16.0f;				// u, the line-of-fire capsule radius
constexpr float kHostageBeyondTarget = 100.0f;				// u: the line of fire of a bot goes this far past the target (a miss flies on)
constexpr float kHostageAimMargin = 0.02f, kHostageAimMarginMax = 24.0f;	// the shot is not on the line exactly (weapon cone, sustained-fire spread, the bot's aim error: about 3 degrees): the capsule radius grows by this share of the distance to the target, at most this many u
constexpr int kMaxHostageGroups = 4;						// the target tables hold kMaxSites (4) targets
constexpr float kGuardRadius = 15.0f * kHostageUnitsPerMeter;	// P15cq.9 (H64): a Rebel guard holds a camp or cover spot within 15 m of its group
constexpr float kGuardLeash = 8.0f * kHostageUnitsPerMeter;	// a guard follows a seen enemy at most this far beyond its guard area
constexpr float kStrayReach = 20.0f * kHostageUnitsPerMeter;	// H79: a guard takes a Lost / Escaping-alone hostage home when it sees one within its area plus this
constexpr float kStrayUse = 2.0f * kHostageUnitsPerMeter;	// the Use press range of the Rebel lead (H76)
constexpr float kStrayQuietS = 3.0f;				// no enemy seen for this long before a guard leaves its post for a stray
constexpr float kHuntMaxS = 45.0f;				// H65: a hunter returns to guarding after this long
constexpr float kHuntCooldownS = 30.0f;				// a hunter that timed out is not picked again for this long
constexpr float kHuntZoneShot = 5.0f * kHostageUnitsPerMeter;	// H78: a hunter shoots the hostage when it is within this of a rescue zone and the leader cannot be shot
constexpr float kEntranceAhead = 15.0f * kHostageUnitsPerMeter;	// D9.2: an entrance is the point of a route to a hostage group this far (path length) from the group
constexpr float kEntranceMerge = 6.0f * kHostageUnitsPerMeter;	// two entrances closer than this are one
constexpr int kMaxEntrances = 4;

struct HostageView
{
	int ent;			// entity index
	float pos[3];			// the feet (the floor point under it)
	float height;			// feet to head, u
	bool alive;			// living and not dying
	bool rescued;
	bool following;			// it follows somebody
	int leader;			// the player index it follows, 0 none
	bool refusesMe;			// this bot learned (a close call that did not make it follow) that it refuses him: another bot takes it
	bool lockedForMe;		// the 5 s lock of a failed far call is running for this bot (informational: a call inside the 2 m close range ignores the lock, H17, and a bot only calls from inside it)
	bool cowering;			// it hides after a gunfight (visible)
	bool wasMine;			// it followed this bot earlier this round (it fled, or was left behind)
	bool unreachable;		// the bot found no path to it
	bool claimed;			// a teammate bot is going to, calling or going back for it (the team spreads over the hostages instead of crowding one door)
	float pathToMe;			// the path length from the bot, < 0 = unknown (the straight distance is used)
	bool skip = false;		// P15ct.5: this bot works for the rescue plan and leaves this hostage to another bot (a caller takes his group's, a fetcher one, an escort none): never a candidate
};

// single-link clustering: two hostages are in one group when a chain of hostages at most kHostageGroupRadius apart joins them. groupOf[i] is the group of hostage i (0 .. count - 1,
// numbered by the lowest hostage index of the group); centres[g] the mean position. More groups than maxGroups: the extra ones are merged into the last group. Returns the group count.
int GroupHostages( const HostageView *h, int n, int *groupOf, float ( *centres )[3], int maxGroups );

enum class HostageTask : unsigned char { None = 0, GoTo, Call, LeadOut, Return, Hunt };
const char *HostageTaskName( HostageTask t );		// "none" "goto" "call" "lead" "return" "hunt"
struct HostageSelfIn { bool sf; int me; float pos[3]; int keepEnt = 0; bool strongKeep = false; };	// the bot: team Special Force, its player index, its feet, the hostage it walks to now (kept unless another is clearly nearer; strongKeep: kept while it is still a candidate, the first seconds after the choice)
struct HostageOut { HostageTask task; int targetEnt; int followers; };
// Special Force: followers (living, not rescued, following me) > 0 -> LeadOut, but a callable hostage within kCollectRange is called first (Call when inside the call range, else GoTo: the group is led out together);
// else a callable hostage (alive, not rescued, not following anybody, not refusing me, not locked for me)
// within callRange of the bot -> Call (the nearest; a hostage that was mine and fled counts first); else the nearest hostage by path (the straight distance when the path is unknown) that is
// alive, not rescued, not following, not refusing me and not unreachable -> Return when it was mine, else GoTo; none left -> Hunt. A Rebel: None.
HostageOut DecideHostageTask( const HostageSelfIn &s, const HostageView *h, int n, float callRange );
inline bool IsHostageRole( Role r ) { return r == Role::Rescue || r == Role::LeadOut || r == Role::GuardHostages || r == Role::HuntRescue || r == Role::HoldZone; }
int HostageGuardCount( int rebelBots );		// P15cq.9 (H64): every Rebel bot guards: 0 for none, else n
int DealGuards( const int *livingPerGroup, int groups, int bots, int *outPerGroup );	// D9.1: bots dealt over the groups by their living hostages: every group with a living hostage gets one first (while bots last), then the group with the most hostages per guard; returns the bots dealt
bool LeashAllowsChase( float targetDistFromCentre, float myDistFromCentre );	// D9.3: both within kGuardRadius + kGuardLeash
int HuntersFor( const int *hostagesPerLeader, int leaders, int livingRebelBots );	// D9.5: 1 per leader, 2 for a leader of 2 or more hostages, at most half of the living Rebel bots (at least 1 when a rescue runs)
bool RebelProtects( tf_hostage_control::Control c );	// D9.6 (H63): every living state but LedBySf
bool HoldsFireFor( bool shooterIsRebel, tf_hostage_control::Control c );	// a Special Force shooter holds for every hostage; a Rebel holds for a protected one only
struct HuntPickIn { bool leaderShootable; bool hostageShootable; bool lastHostageWins; float hostageZoneDist; };
enum class HuntPick : unsigned char { None = 0, Leader, Hostage };
HuntPick HunterPick( const HuntPickIn &in );		// D9.6b (H78)
const char *HuntPickName( HuntPick p );		// "none" "leader" "hostage"
// D9.2: an entrance of a hostage group: the point of a route (polyline from far to the group's centre) at path distance `ahead` from the centre (the route's start when it is shorter); returns false for an empty route
bool EntranceOfRoute( const float ( *pts )[3], int n, float ahead, float out[3] );
int AddEntrance( float ( *list )[3], int n, int max, const float p[3], float mergeRadius );	// adds p unless one is within mergeRadius; returns the new count
// P15cm.7c (H50): what a leader does about a lagging follower. lag = the farthest follower's distance, stranded = a follower has had no route to him for kNoRouteCallBack s,
// routeBack = a hostage route from the leader to that follower exists, backTrips = the turn-backs made in this escort, waited = seconds he has stood waiting for it
enum class LagAction : unsigned char { Continue = 0, Wait, GoBack };
struct LagIn { float lag; bool stranded; bool routeBack; int backTrips; float waited; };
LagAction LeaderLagAction( const LagIn &in );	// near enough (lag <= kLeadWaitLag, not stranded): Continue; a follower that has a route: Wait up to kLeadWaitMax; then (or stranded) GoBack when a route back exists, the straggler is within kTurnBackMaxDist and fewer than kMaxTurnBacks were made, else Continue
const char *LagActionName( LagAction a );	// "continue" "wait" "back"
bool LeaderShouldWalk( float farthestFollowerLag );	// > kLeadLag
bool LeaderWalking( float farthestFollowerLag, bool wasWalking );	// the same with the hysteresis (a walking leader keeps walking until the lag is below kLeadLag - kLeadLagHysteresis)
// the line of fire: a hostage whose body capsule (radius kHostageBodyRadius + extraRadius, from its feet to its head) comes within the shot's line from the muzzle to the target (the target's own end
// included: a Rebel standing beside a hostage is not shot at) -> true: hold the shot. Returns the index of the first such hostage via `which` (-1 none).
bool HostageInLineOfFire( const float muzzle[3], const float target[3], const float ( *hostageFeet )[3], const float *hostageHeights, int n, int *which = nullptr, float extraRadius = 0.0f );
// P15cq.9 (H63): see HoldsFireFor above (it replaces the P15cm.6b HoldsFireForHostage)
float AimMargin( float distToTarget );		// the extra capsule radius for a shot of that length: kHostageAimMargin x distance, at most kHostageAimMarginMax
// ---- P15ct.4 (H87, H88): the Rebel bots of a hostage round hold the rescue zones or hunt the escort ----
constexpr float kAmbushMinU = 15.0f * kHostageUnitsPerMeter, kAmbushMaxU = 30.0f * kHostageUnitsPerMeter;	// H87: a hunter's ambush point is 15-30 m out from the hostages along its route
int ZoneHolderCount( int rebelBots, int zones );	// H87: n <= 0 -> 0; else max( ceil( n / 2 ), min( zones, n )) (zones <= 0: ceil( n / 2 ) only); one bot holds
int DealZones( const int *routesPerZone, int zones, int holders, int *outPerZone );	// every zone one holder first (the zone with the most routes first, ties to the lower index) while holders last, then the zone with the most routes per holder (a zone with no route counts as one); returns the holders dealt
int AmbushIndex( const float ( *pts )[3], const unsigned char *isCover, int n );	// the route point (hostages first) 15-30 m of path from the hostage end: the cover point nearest 22.5 m, else the point nearest 22.5 m; a route under 15 m: its last point; -1 for an empty route
int HunterRoute( int hunterRank, int routes );		// route 1 first, then route 2 ...: hunterRank % routes (0 when routes <= 0)
enum class HuntPhase : unsigned char { Ambush = 0, Chase };
HuntPhase HunterPhaseFor( int leaderChased );		// Chase when a Special Force leader is chased (> 0), else Ambush
const char *HuntPhaseName( HuntPhase p );		// "ambush" "chase"
// R5 (P15ct.4): the hostage line of fire tests the point the bot really aims at with its real aim cone
constexpr float kHostageSidestepAfter = 0.3f;		// s a shot is held before the side step (a teammate in the line: 0.8)
constexpr float kHostageSidestepDist = 128.0f;		// u, the farthest side step for a hostage in the line (a teammate: 64)
float HostageAimMargin( float distToTarget, float coneDeg );	// the capsule growth of a shot of that length: distance x tan( cone half angle ), at most 2 x kHostageAimMarginMax; a NaN or non-positive cone or distance counts as 0
// the first of nPoints aim points (the bot's preferred order) whose line from the muzzle to the point clears every capsule, and whose continuation past the point (kHostageBeyondTarget) clears them inside the aim cone
// (the capsule radius at that distance); -1 when none is clear. blockingHostage = the hostage that blocked the first point (-1 none)
int PickClearAimPoint( const float muzzle[3], const float ( *points )[3], int nPoints, float coneDeg, const float ( *hostageFeet )[3], const float *hostageHeights, int nh, int *blockingHostage = nullptr );
// grenades: a hostage within `radius` of the landing point
bool HostageNearBlast( const float landing[3], const float ( *hostageFeet )[3], int n, float radius );
}
