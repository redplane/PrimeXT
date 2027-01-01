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
	bool ringBefore = false;	// P15cx.6 (fix 1): the hostage was in this bot's collect ring at the last think (the hysteresis of the ring)
};

// single-link clustering: two hostages are in one group when a chain of hostages at most kHostageGroupRadius apart joins them. groupOf[i] is the group of hostage i (0 .. count - 1,
// numbered by the lowest hostage index of the group); centres[g] the mean position. More groups than maxGroups: the extra ones are merged into the last group. Returns the group count.
int GroupHostages( const HostageView *h, int n, int *groupOf, float ( *centres )[3], int maxGroups );

enum class HostageTask : unsigned char { None = 0, GoTo, Call, LeadOut, Return, Hunt };
const char *HostageTaskName( HostageTask t );		// "none" "goto" "call" "lead" "return" "hunt"
// P15cx.6 (fix 1, fix 2, fix 3): the collect of a rescuer with followers, the call from where the walk stalls, the file of followers in a small zone
constexpr float kCollectEnterU = 8.0f * kHostageUnitsPerMeter, kCollectLeaveU = 10.0f * kHostageUnitsPerMeter;	// the ring, measured by path, with hysteresis: a hostage enters at 8 m and leaves at 10 m
constexpr float kCollectPathMaxU = 12.0f * kHostageUnitsPerMeter, kCollectPathFactor = 2.0f;	// a hostage whose path is longer than 12 m, or over 2 x its straight distance (plus kCollectPathSlackU), is never in the ring
constexpr float kCollectPathSlackU = 2.0f * kHostageUnitsPerMeter;	// a node to node path of a hostage a few metres away is a little longer than the straight line: this much is allowed on top of the factor
constexpr float kCollectCapS = 8.0f;			// collecting ends this long after the first follower: he leads out with whoever follows
constexpr float kGotoGiveUpNewS = 8.0f, kUnreachableForgetNewS = 30.0f;	// per hostage, a target switch never restarts them
constexpr float kStallGainU = 0.5f * kHostageUnitsPerMeter, kStallWindowS = 2.0f, kStallCallRangeU = 15.0f * kHostageUnitsPerMeter;	// a walk that gains less than this in this window, with the hostage in sight within this, is a stall: he calls from there
constexpr float kFileFirstU = 1.5f * kHostageUnitsPerMeter, kFileStepU = 1.1f * kHostageUnitsPerMeter, kThroughExtraU = 0.5f * kHostageUnitsPerMeter;	// the strict-follow file (H96 to H104): the first follower 1.5 m behind the leader, each next 1.1 m further
constexpr float kThroughWaitS = 3.0f;			// a leader that stands in a zone this long with a follower still outside it walks through
// the ring test: the path is known (>= 0), at most kCollectPathMaxU and at most kCollectPathFactor x the straight distance + kCollectPathSlackU, and at most kCollectEnterU (not in the ring before) or kCollectLeaveU (in it before)
bool InCollectRing( float pathU, float straightU, bool inRingBefore );
// a call from where he stands: the walk gained less than kStallGainU in the last kStallWindowS (windowS >= kStallWindowS), the hostage is in sight (a trace that counts bodies and followers) and within kStallCallRangeU
bool CallFromStall( float gainedU, float windowS, bool inSight, float straightU );
float FileLengthU( int followers );			// 1.5 m + 1.1 m x ( n - 1 ); n <= 0: 0
bool FileFitsZone( float zoneDepthAlongU, float leaderDepthU, int followers );	// FileLengthU( n ) <= the leader's depth inside the zone along his way in, which is at most the zone's depth along it
float WalkThroughPastEdgeU( int followers );		// how far past the zone's far edge the leader walks: FileLengthU + 0.5 m
struct HostageSelfIn { bool sf; int me; float pos[3]; int keepEnt = 0; bool strongKeep = false; int collectKeepEnt = 0; float sinceFirstFollowerS = -1.0f; bool newRules = false; };	// the bot: team Special Force, its player index, its feet, the hostage it walks to now (kept unless another is clearly nearer; strongKeep: kept while it is still a candidate, the first seconds after the choice); P15cx.6: the hostage he collects now, the seconds since his first follower (< 0 none), the new collect rule
struct HostageOut { HostageTask task; int targetEnt; int followers; unsigned char endWhy = 0; };	// endWhy: a LeadOut that ends collecting: 1 cap (kCollectCapS), 2 full (kMaxLeadFollowers), 3 none left in the ring (P15cx.6, newRules only)
// Special Force: followers (living, not rescued, following me) > 0 -> LeadOut, but a callable hostage within kCollectRange is called first (Call when inside the call range, else GoTo: the group is led out together);
// else a callable hostage (alive, not rescued, not following anybody, not refusing me, not locked for me)
// within callRange of the bot -> Call (the nearest; a hostage that was mine and fled counts first); else the nearest hostage by path (the straight distance when the path is unknown) that is
// alive, not rescued, not following, not refusing me and not unreachable -> Return when it was mine, else GoTo; none left -> Hunt. A Rebel: None.
HostageOut DecideHostageTask( const HostageSelfIn &s, const HostageView *h, int n, float callRange );
inline bool IsHostageRole( Role r ) { return r == Role::Rescue || r == Role::LeadOut || r == Role::GuardHostages || r == Role::HuntRescue || r == Role::HoldZone || r == Role::Attack || r == Role::Ambush || r == Role::GuardRescue; }
int DealGuards( const int *livingPerGroup, int groups, int bots, int *outPerGroup );	// D9.1: bots dealt over the groups by their living hostages: every group with a living hostage gets one first (while bots last), then the group with the most hostages per guard; returns the bots dealt
bool LeashAllowsChase( float targetDistFromCentre, float myDistFromCentre );	// D9.3: both within kGuardRadius + kGuardLeash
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
// ---- P15ct.4 (H87, H88), P15cv.5 (H127): the Rebel bots of a hostage round hold the rescue zones or hunt the hostages ----
// ---- P15cv.5 (H127): the Rebel hunter's goal, the shot at a hostage, what a bot knows of the hostages ----
// RebelHunterGoal: self-defence first (a Special Force player within 15 m, or one who hit or shot at the bot in the last 2 s: None, the normal fight picks him); then a hostage in sight is shot, then a leader in sight;
// then the nearest known hostage group the bot can reach is walked to; else Special Force is hunted.
constexpr float kSfThreatNearU = 15.0f * kHostageUnitsPerMeter;	// an SF player this near takes the shot before a hostage
constexpr float kSfThreatHitS = 2.0f;				// or one who hit or shot at the bot this recently
constexpr float kHostageHearU = 20.0f * kHostageUnitsPerMeter;	// a hostage's voice is heard this far (straight line, as gunfire is)
constexpr float kHostageSeeU = 50.0f * kHostageUnitsPerMeter;	// a hostage is looked for this far
constexpr float kGoneReachU = 3.0f * kHostageUnitsPerMeter;	// a hunter that stands within this of a known place and sees no hostage there marks it gone
constexpr float kGoneAfterS = 2.0f;
enum class RebelGoal : unsigned char { None = 0, ShootHostage, ShootLeader, KnownGroup, HuntSf };
struct RebelGoalIn { bool hostageSeen; bool leaderSeen; bool sfThreat; int knownGroups; bool groupReachable; bool ambusher = false; };	// P15cx.3: an ambusher never walks to a known group and never hunts (it waits at its spot)
RebelGoal RebelHunterGoal( const RebelGoalIn &in );
const char *RebelGoalName( RebelGoal g );		// "none" "shoot-hostage" "shoot-leader" "known-group" "hunt-sf"
bool RebelShootsHostage( bool holder, float distToHolderZoneCentre, bool hostageSeen, bool sfThreat );	// a holder: seen, no SF threat and the hostage inside the holder's area (its leash, kGuardRadius + kGuardLeash); a hunter: seen and no SF threat
bool HoldsFireFor( bool shooterIsRebel, tf_hostage_control::Control c );	// a Rebel shooter holds for no hostage (H127); a Special Force shooter for every living one
// what one bot knows of one hostage: where it last was (the start position, then only what it saw or heard)
struct IntelView { float pos[3]; bool gone; bool valid; };
// the known places grouped (GroupHostages' single link, kHostageGroupRadius) over the entries that are valid and not gone; centres[g] the mean; returns the group count (at most maxGroups)
int KnownGroups( const IntelView *in, int n, float ( *centres )[3], int *count, int maxGroups );
int ZoneHolderCount( int rebelBots, int zones );	// H87: n <= 0 -> 0; else max( ceil( n / 2 ), min( zones, n )) (zones <= 0: ceil( n / 2 ) only); one bot holds
int DealZones( const int *routesPerZone, int zones, int holders, int *outPerZone );	// every zone one holder first (the zone with the most routes first, ties to the lower index) while holders last, then the zone with the most routes per holder (a zone with no route counts as one); returns the holders dealt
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
