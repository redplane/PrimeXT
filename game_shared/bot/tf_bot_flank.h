/*
tf_bot_flank.h - Tactical Force P15cm.7: the Special Force flank / distract plan toward one objective (engine-free, pure; compiled into both DLLs)
One objective (the hostage group the team goes for in a hostage rescue round, the planted bomb's site when Special Force retakes it, H35, H36), one main
route and, when the map has one, a second route whose last 15 m share no link with the main one. 1/3 to 1/2 of the bots flank by the second route, the rest
press the main route and distract (hold at the last cover before the objective, fire at what they see); everybody pushes in when the flankers are near the
objective, when one flanker is down, or after the hold has lasted 20 s. With no second route the team goes in two waves on the main route.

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
constexpr int kMaxTail = 64;					// links kept of a route tail

struct Link { int from, to; };					// undirected: (a,b) == (b,a)
// the links of the last kTailLength of a route given as node ids and node floor points (the objective end); a link is in when the length behind it, counted from
// the objective, is below kTailLength (so the link that crosses the 15 m mark is in). A route of one node has no links. Returns the count written (at most cap).
int TailLinks( const int *nodes, const float ( *points )[3], int n, Link *out, int cap );
bool SameLink( const Link &a, const Link &b );
bool TailsDistinct( const Link *a, int na, const Link *b, int nb );	// both tails non-empty and no shared undirected link
bool IsFlank( bool found, float mainLen, float secondLen, bool tailsDistinct );	// found && tailsDistinct && secondLen <= kMaxDetour * mainLen

enum class PlanKind : unsigned char { None = 0, Flank, Waves };
struct Split { PlanKind kind; int flankers; int distractors; int wave1; int wave2; };
// bots < 2 -> None (one bot goes straight); flank -> flankers = clamp( round( bots * ( kFlankShareMin + roll * ( kFlankShareMax - kFlankShareMin ))), 1, bots - 1 ), distractors the rest;
// else Waves: wave1 = ceil( bots / 2 ), wave2 the rest (flankers 0, distractors 0)
Split DecideSplit( int bots, bool flank, float roll );
// which bots flank: the ones whose path to the second route's start is shortest relative to the main route's start (toSecond - toMain, ranked, ties to the lower index);
// a negative distance counts as very far. outFlanker[i] = 1 for a flanker
void AssignRoles( const float *toSecond, const float *toMain, int bots, int flankers, unsigned char *outFlanker );

enum class PushWhy : unsigned char { None = 0, Arrived, Timeout, FlankerDown, EnemyAtObjective };
// flankersPlanned <= 0 -> None. First reason that holds: a flanker down (alive < planned) -> FlankerDown; a flanker fighting at the objective -> EnemyAtObjective;
// the nearest living flanker within kArriveDist of the objective -> Arrived; holdAge >= kPushTimeout -> Timeout (holdAge: seconds since the first distractor stands at the hold spot, < 0 = none yet);
// planAge >= kHardCap -> Timeout too
PushWhy ShouldPush( float holdAge, float planAge, int flankersPlanned, int flankersAlive, float nearestFlankerToObjective, bool flankerFightingAtObjective );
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
const char *PlanKindName( PlanKind k );		// "none", "flank", "waves"
const char *PushWhyName( PushWhy w );		// "", "arrived", "timeout", "flanker-down", "enemy-at-objective"
}
