/*
tf_bot_mission.h - Tactical Force P15o phase C: the bomb-defuse decision tables of design 6.3 as one pure function (engine-free)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/basecode.cpp (SetConditions, RunTask, OutOfBombTimer, IsBombDefusing) and
navigate.cpp (FindGoal, DE branch) @4c364fb. SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by HsK-Dev Blog;
Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team. MIT notice: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_dropped_bomb.h"

namespace tf_bot
{
constexpr float kRushLeft = 40.0f;		// round seconds left: the carrier plants at the nearest zone point (human, D-C3)
constexpr float kEscapeExtra = 3.0f;		// SyPB OutOfBombTimer: seconds of margin after the path time out of the blast radius
constexpr float kFightFirstDist = 800.0f;	// a defuser fights first when an enemy is this close and the bomb has time (design S3)
constexpr float kFightFirstSlack = 5.0f;
constexpr float kCarryRunDesire = 88.0f;	// the carrier on his way keeps running past a far enemy (above FightEnemy 85, below a fight when hit); an enemy within kFightFirstDist is fought
constexpr float kPlantFightDist = 600.0f;	// inside the zone the carrier fights only an enemy he SEES this close, or when he is hit (R1 commit, Q-B12 revision)
constexpr float kFetchHysteresis = 0.75f;	// R2: another Rebel must be nearer by 25 % to take the fetch over
constexpr float kPlanHysteresis = 0.70f;	// the team plan changes when the new carrier is nearer to the other site by 30 %
constexpr float kPlantDesireLowered = 80.0f;	// below FightEnemy (85): the carrier fights an enemy who is close and the plant is not nearly done

struct SelfState
{
	Team team;
	bool alive, carriesC4, inZone, enemySeen;
	float enemyDist;
	Personality pers;
	int defendSite;		// SF: the site the team dealt to this bot, -1 = hunt
	float plantLeft;	// seconds until the plant completes (0 when not arming)
	bool arming;
	bool hit;		// damaged in the last second
	float defuseLeft = 10.0f;	// SF: seconds of defusing still needed (10 until the defuse started: a defuse in progress is not given up while it can still finish)
	bool shieldCarrier = false;	// P15bb.6: this bot holds the ballistic shield: it leads, never guards, covers, defends or camps
};

struct TeamState
{
	int sites;			// the number of usable sites (0 = classic behaviour)
	int planSite;			// Rebel: the site the team goes to, -1 = none yet
	bool c4Dropped;			// the C4 lies on the floor (known to Rebels)
	bool iAmFetcher;		// I am the one nearest to the dropped C4 (with the hysteresis)
	bool carrierIsBot;
	bool iAmDefuser;		// SF: the nearest living SF bot by path (the first defuser); the second covers and takes over when he dies
	float travelToBomb;		// SF: seconds to walk to the bomb
	bool iAmDropGuard = false;	// P15cf.1: SF: one of the guards of a dropped C4 the team knows (tf_bot_team picks them)
	bool dropGivenUp = false;	// P15cf.1: Rebel: the fetch of a dropped C4 was abandoned (unreachable, no progress, too long): the Rebels play their normal roles
};

// task: the task to push (TaskId::Normal = nothing); desire 0 = the default of the task. site = the site the task concerns (-1 none).
struct Order { Role role; TaskId task; int site; float desire; bool pressAttack, pressUse, wantC4; bool toBomb = false; };	// P15cf.1: toBomb = an Escort that walks to the dropped C4, not to the plan site

// The one decision. knownBomb / bombPosKnown come from the bot's own knowledge (the visibility rule), bombLeft from the public clock.
// No mission order in Freeze, Ended, Idle or without a mission; a Special Force bot never wants the C4.
Order Decide( const MissionFacts &f, const SelfState &s, const TeamState &t, BombKind knownBomb, bool bombPosKnown, float bombLeft, float escapeTime );

float EscapeTime( float pathToSafe, float speed );	// path time out of the blast radius + kEscapeExtra; speed <= 0 -> a large time
bool ReplanOnDefenders( int atPlan, int atOther );	// Q-B12: the Rebel plan moves when 2+ more Special Force stand at the planned site
bool RelocateAfterAborts( int aborts );		// three aborted plants at one spot: another node of the site
int RotateCount( int defendersOfOtherSites );	// S1: half of the other sites' defenders rotate to the site the carrier nears
bool DefuseFeasible( float bombLeft, float travel, float defuseTime );	// the defuse can finish before the blast (with 1 s of margin)
// is `me` one of the k nearest (ties go to the lower index)? dist < 0 = does not count
bool AmongNearest( const float *dist, int n, int me, int k );
// R2: should this bot (myDist) fetch the dropped C4 given the best other Rebel? `fetching` = it already does
bool ShouldFetch( float myDist, float bestOtherDist, bool fetching );
// the plan: change from curDist (to the current site) to otherDist (to the other site) only when it is nearer by 30 %
bool ShouldReplan( float curDist, float otherDist );
}
