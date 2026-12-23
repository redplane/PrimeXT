/*
tf_bot_dropped_bomb.h - Tactical Force P15cf.1: the rules of a dropped C4 (engine-free, compiled into both DLLs)
Who fetches it (the Rebels), when the fetch is given up, how many Special Force bots guard it, and how a guard spot is scored.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
constexpr float kFetchProgressU = 64.0f;		// the fetcher's path distance must shrink by this much ...
constexpr float kFetchNoProgressSeconds = 10.0f;	// ... within this many seconds, else the fetch is given up (stuck)
constexpr float kFetchMovedU = 128.0f;			// ... or the fetcher must have walked this far from where the clock started (a route's learned-danger cost can rise while he walks)
constexpr float kFetchMaxSeconds = 45.0f;		// the longest a fetch lasts from the drop (a reachable bomb is fetched long before, at 3.75 m/s)
constexpr float kEscortBombRadius = 400.0f;		// the other Rebels walk to the bomb and stop this close to it
constexpr int kDropGuardsSmallTeam = 3;			// a Special Force team of this many players or fewer sends one guard
constexpr int kDropGuardsSmall = 1;
constexpr int kDropGuardsLarge = 2;
constexpr float kGuardHysteresis = 0.75f;		// a guard keeps the post unless another is nearer by 25 %
constexpr float kGuardSearchU = 1180.0f;		// the guard spot lies within 30 m of the bomb ...
constexpr float kGuardMinU = 256.0f;			// ... and at least this far from it
constexpr float kGuardIdealU = 600.0f;			// 15 m: the best distance to watch from
constexpr int kGuardCandidates = 12;			// graph nodes traced per bot per update (the trace budget)
constexpr float kGuardNotCandidate = -1.0e9f;		// GuardSpotScore of a spot with no line of sight
constexpr float kDropGuardDesire = 82.0f;		// the guard's camp task: below FightEnemy (85), a Rebel who comes is fought

// min( the team size rule, the living Special Force bots ); 0 when either is 0 or less
int DropGuardCount( int sfTeamPlayers, int sfLivingBots );

enum class FetchGiveUp : unsigned char { None = 0, Unreachable, NoProgress, TooLong };
// noPathAnywhere: no Rebel bot has a path and the bomb has no reachable node; bestDistSince: seconds since the fetcher's path distance last shrank by kFetchProgressU (or he walked kFetchMovedU);
// sinceDrop: seconds since the drop began. Bad (NaN) numbers never give up.
FetchGiveUp ShouldGiveUpFetch( bool noPathAnywhere, float bestDistSince, float sinceDrop );
const char *FetchGiveUpName( FetchGiveUp g );		// "none" "unreachable" "no-progress" "too-long"

// the fetcher / a guard: dist[i] < 0 = no path (such a bot is passed over); straight[i] = the straight-line distance (may be null or hold NaN, which is ignored).
// keep = the index of the current holder (-1 none) who stays unless another is nearer by the hysteresis. All paths missing: the straight nearest, usedStraight = true.
// Returns the index, -1 none.
int PickNearest( const float *dist, const float *straight, int n, int keep, float hysteresis, bool &usedStraight );

struct GuardSpotIn
{
	bool los;		// a clear eye-height trace to the bomb
	bool cover;		// the spot is in cover (the nav-mesh rule on 8 eye traces, or the waypoint camp flag)
	float distToBomb;	// u
	bool claimedNear;	// a teammate already holds a camp spot within 128 u
};
// los false -> kGuardNotCandidate; cover +100; + 50 * ( 1 - | dist - kGuardIdealU | / kGuardIdealU ) clamped at 0; claimedNear -1000
float GuardSpotScore( const GuardSpotIn &in );
}
