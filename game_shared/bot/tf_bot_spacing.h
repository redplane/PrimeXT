/*
tf_bot_spacing.h - Tactical Force P15bb.5: hard and expert bots keep apart in a fight (pure, engine-free, compiled into both DLLs)
When spacing applies (a fight, or an enemy known nearby), how far apart teammates stay (157 u = 4 m, relaxed to bodies only in a narrow place or on a crouch,
jump, ladder, swim or drop link), what a walking bot does about a teammate too close (wait for him, or step aside) and which way a standing, fighting bot slides.
The server (tf_bot_spacing_run.cpp) feeds these functions with the world; nothing here reads the engine.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kSpacingDist = 157.0f;		// 4 m
constexpr float kSpacingNarrow = 40.0f;		// bodies only
constexpr float kNarrowWidth = 128.0f;		// free width below this relaxes the radius
constexpr float kSpacingUrgent = 96.0f;		// a fighting bot this close may slide again after 0.75 s instead of 2 s
constexpr float kSpacingOverlap = 48.0f;		// bodies nearly touching: the only gap that slides during a shot or a burst pause (P15bb.5 measurement: sliding mid-fight cost the hit share)
constexpr float kSpacingEnemyNear = 1500.0f;	// an enemy known within this makes spacing apply
constexpr float kSpacingKnownFresh = 5.0f;	// ... when the note is newer than this
constexpr float kSpacingWaitMax = 1.0f;		// the longest a walking bot waits on one mate
constexpr float kSpacingSlideGap = 2.0f;		// at most one slide per this
constexpr float kSpacingSlideMax = 128.0f;	// the longest slide
constexpr float kSpacingFightSeen = 2.0f;	// a sighting this recent is a fight
constexpr float kSpacingFightHit = 3.0f;		// a hit this recent is a fight

bool SpacerDifficulty( Difficulty d );		// hard, expert
struct SpacingActiveIn
{
	Difficulty d;
	bool fightTask;		// FightEnemy is the current task
	float sinceSeen, sinceHit;	// seconds since the last sighting / hit
	bool knownNear;		// an enemy known by a non-Server source, fresh and near
	bool exemptTask;		// plant, defuse, escape, throw, retreat, pickup, answer-hit
	bool onLadderOrSwim;
};
bool SpacingActive( const SpacingActiveIn &in );
// link styles are the tf_nav::MoveStyle numbers: 0 walk, 1 run, 2 crouch, 3 jump, 4 ladder, 5 swim, 6 drop
float SpacingRadius( float freeWidth, int linkStyle );

struct Mate { Vec3 pos; int ent; bool exempt; bool spacer; bool waiting = false; };		// spacer: a hard or expert bot running the rule itself
struct SpacingWalkIn { Vec3 self; float walkYaw; int selfEnt; float radius; const Mate *mates; int n; const float *waitedFor; bool selfLeads; };
struct SpacingWalkOut { bool waitFwd; int waitOn; float lateral; };		// lateral in [-1, 1], left negative; waitOn: the mate's index in `mates`, -1 none
SpacingWalkOut SpacingWalk( const SpacingWalkIn &in );
// the slide of a standing, fighting bot: true when somebody (not exempt) is within the radius; dirOut: unit vector perpendicular to the aim, needOut: distance to the radius (0..kSpacingSlideMax)
bool SpacingSlide( const Vec3 &self, const Vec3 &aimDir, float radius, const Mate *mates, int n, Vec3 &dirOut, float &needOut );
// the nearest non-exempt mate within the radius (horizontal), -1 none
int NearestTooClose( const Vec3 &self, float radius, const Mate *mates, int n );
}
