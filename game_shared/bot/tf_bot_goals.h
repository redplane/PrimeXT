/*
tf_bot_goals.h - Tactical Force P15o: where a bot walks next (engine-free). Phase A: the roam goal and the pause; phase C adds the mission picks.
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/navigate.cpp (Bot::FindGoal, base mode) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
// a node a bot may walk to (the server gives the ones in the bot's own connected part of the graph)
struct RoamCandidate { int node; float dist; bool goalFlag, campFlag; };
constexpr float kRoamMinDist = 512.0f;
// A goal for the Normal task. Nodes closer than kRoamMinDist and the current node are skipped (when none is left, any node but the current one);
// goal and camp nodes weigh more (Normal 2 / 2, Rusher goal 3 camp 1, Careful camp 3 goal 1, a plain node 1). roll in [0,1). -1 when nothing is left.
int PickRoamNode( const RoamCandidate *c, int n, int current, Personality p, float roll );
// How long the bot stands at the goal before it picks the next one, seconds. camp: the goal is a camp node.
float PauseTime( bool camp, Personality p, float roll );

// ---- phase C: the mission picks (SyPB FindGoal DE branch, FindDefendWaypoint, ChooseBombWaypoint without a position) ----
struct Candidate { int node; float pathDist; bool campFlag, sniperFlag, teamT, teamCt, used, lineToTarget; };
// The site a Rebel team attacks: the least path distance + 0..128 of random per site (Normal), the nearest (Rusher), a random reachable site (Careful).
// pathDistToSite[i] < 0 = unreachable. -1 when none is reachable.
int PickAttackSite( const float *pathDistToSite, int sites, Personality p, float roll );
// A node to stand on: not used by a teammate, flags of the team (a Counter-only node is never a Rebel camp, a Terrorist-only node never a Special Force camp),
// sniper nodes only with a scoped weapon, camp-flagged first. PickDefendNode also wants a clear line to the target (any eligible node when none has one).
int PickDefendNode( const Candidate *c, int n, Team team, bool scoped, float roll );
int PickCampNode( const Candidate *c, int n, Team team, bool scoped, float roll );
// The nearest site the team has not searched; all searched -> the nearest of all (start over). -1 when no site is reachable.
int PickSearchSite( const float *pathDistToSite, int sites, unsigned searchedMask );
// 0 back-off, 1 camp, 2 forward, 3 goal (SyPB FindGoal tactics) by personality
int PickRoamTactic( Personality p, float r0, float r1, float r2, float r3 );
}
