/*
tf_bot_flank.h - Tactical Force P15cm.7: the Special Force flank / distract plan toward one objective (engine-free, pure; compiled into both DLLs)
P15cq.10 (H68): One objective (the hostage group the team goes for in a hostage rescue round, the planted bomb's site when Special Force retakes it, H35, H36), up to
kMaxRoutes (3) routes to it: route 1 is the bots' usual one, every other is a search with the links of the kept routes costing more; a route is kept when it is at most
kMaxDetour x route 1 and its last 15 m share at most 25 % of their length with every kept route. The bots are dealt over the routes (at least one per route, the counts
differ by at most 1: no route is crowded); every group walks its route to its own hold spot and the groups push in together when every group is in place, 20 s after the first
group arrived, or a group is down. With one route only the team goes in two waves.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot_flank
{
constexpr float kUnitsPerMeter = 39.37f;
constexpr float kTailLength = 15.0f * kUnitsPerMeter;		// H35: the last 15 m of each route
constexpr float kUsedLinkFactor = 4.0f;				// a link of the main route costs 4 x its length in the second search
constexpr float kMaxDetour = 2.5f;				// the second route longer than 2.5 x the main one is not a flank
constexpr float kFlankShareMin = 1.0f / 3.0f, kFlankShareMax = 0.5f;
constexpr float kArriveDist = 10.0f * kUnitsPerMeter;		// the flankers are in place within 10 m of the objective
constexpr float kPushTimeout = 20.0f;				// H35: seconds of holding (see ShouldPush: counted from the first distractor in position)
constexpr float kHardCap = 150.0f;				// P15cm.7 deviation: the plan ends this long after it was made whatever happened (nobody holds for ever)
constexpr float kWaveGap = 4.0f;				// the second wave leaves 4 s after the first
constexpr float kHoldBefore = 12.0f * kUnitsPerMeter;		// distractors hold at the last cover at least 12 m before the objective
constexpr float kFlankExtraTimeBomb = 5.0f;			// bomb: the flank must still leave this margin after DefuseFeasible
constexpr float kHopLength = 12.0f * kUnitsPerMeter;		// a flanker walks the second route in hops of about this length (each hop is a short walk the usual way)
constexpr float kFlankTravelSlack = 1.3f;			// P15cm.7b (H47): a flanker walks about this much longer than the straight run (hops, doors, fights)
constexpr float kHostageMaxDetour = 4.0f;			// P15cx.2 (H151): in a hostage round the other routes may be up to 4 x route 1 (the bomb retake keeps kMaxDetour)
constexpr float kHostageRelaxedShare = 0.5f;		// P15cx.3 (H151, H158): a hostage map whose search found only 1 route under the 25 % middle rule (cs_italy: every candidate shared 37-78 %) is searched again allowing 50 %; the bomb retake never relaxes
constexpr int kMaxCandidates = 5;				// P15cx.2 (H158): up to five candidate routes per hostage group
constexpr int kMaxRoutes = 3;					// P15cq.10 (H68): up to three routes to the objective
constexpr float kMaxSharedShare = 0.25f;			// two routes are distinct when their last 15 m share at most this part of the length (both ways)
constexpr float kHoldSeenWindow = 1.5f;			// P15cq.11: a bot was seen holding at its hold spot this recently (seconds)
constexpr float kInPlaceRadius = 8.0f * kUnitsPerMeter;		// P15cq.11: a bot within this distance of its hold spot (a fight on the way or at the hold stopped its walk) counts as in place
constexpr float kInPlaceHeight = 80.0f;			// ... and within this height of it
constexpr int kMaxTail = 64;					// links kept of a route tail

struct Link { int from, to; };					// undirected: (a,b) == (b,a)
// the links of the last kTailLength of a route given as node ids and node floor points (the objective end); a link is in when the length behind it, counted from
// the objective, is below kTailLength (so the link that crosses the 15 m mark is in). A route of one node has no links. Returns the count written (at most cap).
int TailLinks( const int *nodes, const float ( *points )[3], int n, Link *out, int cap, float *outLen = nullptr );	// outLen (may be null): the length of each written link
bool SameLink( const Link &a, const Link &b );
bool TailsDistinct( const Link *a, int na, const Link *b, int nb );	// both tails non-empty and no shared undirected link
// P15cq.10 (H68, D10.2): the length of route a's tail on links that route b's tail also holds, divided by a's tail length (lenA = the length of each of a's na links). 1 when a is empty.
float SharedTailShare( const Link *a, int na, const float *lenA, const Link *b, int nb );
// both tails non-empty and the share is at most kMaxSharedShare in both directions (TailsDistinct is the strict case: no shared link at all)
bool RoutesDistinct( const Link *a, int na, const float *lenA, const Link *b, int nb, const float *lenB, float maxShare = kMaxSharedShare );	// P15cx.3: maxShare (kHostageRelaxedShare for a hostage map that has one route under the strict rule)
// a candidate route is kept when it is at most kMaxDetour x route 1 (len <= kMaxDetour * mainLen) and distinct from every route kept so far
bool KeepRoute( float mainLen, float len, bool distinctFromAllKept, float maxDetour = kMaxDetour );	// P15cx.2: maxDetour (kHostageMaxDetour for the hostage escort routes)
// P15cx.2 (H158): the links of a route without its first and its last kTailLength (the middle), in route order; the points are node floors, nodes the ids. A route shorter than 2 x kTailLength has none (0 returned).
int MiddleLinks( const int *nodes, const float ( *points )[3], int n, Link *out, int cap, float *outLen );
// both middles non-empty and each shares at most kMaxSharedShare of its length with the other (routes may share the way out of the hostage spot and into the zone)
bool RoutesDistinctMiddle( const Link *a, int na, const float *lenA, const Link *b, int nb, const float *lenB, float maxShare = kMaxSharedShare );

enum class PlanKind : unsigned char { None = 0, Flank, Waves, Routes };		// Flank is kept for the name of older log lines; a new plan is Routes or Waves
struct Split { PlanKind kind; int routes; int wave1; int wave2; };
// bots < 2 -> None (one bot goes straight); 2 or more routes kept -> Routes (routes = min( routes, kMaxRoutes )); else Waves: wave1 = ceil( bots / 2 ), wave2 the rest
Split DecideSplit( int bots, int routes );
// D10.3: the bots dealt over the routes: min( bots, routes ) routes are used (the shortest first), each gets one bot, the others go round the used routes from the shortest, so the counts differ by at most 1;
// a dropped route gets 0. outCount has `routes` entries
void DealRoutes( int bots, int routes, const float *routeLen, int *outCount );
// each bot to a route by the smallest added walk to that route's start (toStart[bot][route], negative = very far), greedy by the largest regret (second best - best), respecting count[route] (the deal),
// a tie to the lower index; outRoute[bot] = the route
void AssignToRoutes( const float ( *toStart )[kMaxRoutes], int bots, int routes, const int *count, unsigned char *outRoute );
// which bots flank: the ones whose path to the second route's start is shortest relative to the main route's start (toSecond - toMain, ranked, ties to the lower index);
// a negative distance counts as very far. outFlanker[i] = 1 for a flanker
void AssignRoles( const float *toSecond, const float *toMain, int bots, int flankers, unsigned char *outFlanker );

enum class PushWhy : unsigned char { None = 0, Arrived, Timeout, FlankerDown, EnemyAtObjective, AllInPlace, GroupDown };
// flankersPlanned <= 0 -> None. First reason that holds: a flanker down (alive < planned) -> FlankerDown; a flanker fighting at the objective -> EnemyAtObjective;
// the nearest living flanker within kArriveDist of the objective -> Arrived; holdAge >= kPushTimeout -> Timeout (holdAge: seconds since the first distractor stands at the hold spot, < 0 = none yet);
// planAge >= kHardCap -> Timeout too
PushWhy ShouldPush( float holdAge, float planAge, int flankersPlanned, int flankersAlive, float nearestFlankerToObjective, bool flankerFightingAtObjective );
// P15cq.10 (D10.5): the joint push of the route groups. holdAge[r] = seconds since route r's group was in place at its hold (-1 = not yet), groupAlive[r] = the group has a living bot (a route
// with no bot dealt is passed alive and in place); planAge = seconds since the plan was made. First reason that holds: a group lost its last bot -> GroupDown; every group in place -> AllInPlace;
// the first group in place for kPushTimeout s (the largest holdAge) or planAge >= kHardCap -> Timeout; else None. routes <= 0 -> None
PushWhy ShouldPushRoutes( const float *holdAge, const bool *groupAlive, int routes, float planAge );
// P15cq.11: a living route bot counts as in place at its hold spot when it was seen holding within kHoldSeenWindow s (sinceHoldSeen), or it stands within kInPlaceRadius (flat) and kInPlaceHeight of
// the hold spot (flat2D, dz = feet minus hold height): a fight on the way, or at the hold, no longer keeps a group from counting as in place. A negative distance = unknown (not in place by distance)
bool BotInPlace( float sinceHoldSeen, float flat2D, float dz );
// bomb defuse (H36): the flank is used only when DefuseFeasible( bombLeft, flankTravel + kFlankExtraTimeBomb, defuseTime )
bool FlankFitsBomb( float bombLeft, float flankTravel, float defuseTime );
// P15cm.7b (H47): a planted-bomb retake flanks only when the flankers can still arrive and the bomb can still be defused: bombLeft > flankTravel x kFlankTravelSlack + holdTravel (the walk of the nearest bot at
// the hold spot to the bomb: the bomb-clock push ends the hold when that bot could just defuse in time) + kFlankExtraTimeBomb + defuseTime + 1 (DefuseFeasible). Times in seconds.
bool FlankArrivesInTime( float bombLeft, float flankTravel, float holdTravel, float defuseTime );
// the hop nodes of a route (indices into the node list): every node where the length since the last hop reaches kHopLength, and always the last node; returns the count (at most cap)
int HopIndices( const float ( *points )[3], int n, int *out, int cap );
// the index of the node of a route where a distractor holds: the last node at least kHoldBefore (straight line) from the objective (the last node of the list); -1 for an empty route.
// `isCover[i]` (may be null) marks a camp / cover node: the nearest such node within 6 m of that index and still at least kHoldBefore from the objective is preferred
int HoldIndex( const float ( *points )[3], const unsigned char *isCover, int n );
const char *PlanKindName( PlanKind k );		// "none", "flank", "waves", "routes"
const char *PushWhyName( PushWhy w );		// "", "arrived", "timeout", "flanker-down", "enemy-at-objective", "all-in-place", "group-down"
}
