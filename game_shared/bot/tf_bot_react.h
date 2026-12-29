/*
tf_bot_react.h - Tactical Force P15bb.2: a bot answers an attack fast, also from behind (pure, engine-free, compiled into both DLLs)
Who counts as the attacker of a hit (a bullet, a known thrower's blast, nothing for the world or a teammate), the time budget per difficulty from the first
hit to the first aimed shot back, the choice between several attackers, and the small state machine of the reaction (turn toward the shot, fight when
he is seen, take cover when he stays hidden).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kAnswerDesire = 97.0f;		// above Defuse 95 / Retreat 96, below EscapeFromBomb 100
constexpr float kHiddenAfterTurn = 0.4f;	// s facing the point without a sighting -> cover
constexpr float kAnswerFaceTol = 10.0f;		// degrees
constexpr float kAnswerTick = 0.05f;		// s: the brain and perception interval while a reaction is active
constexpr float kAnswerSwitchGap = 0.5f;	// s between two attacker switches
constexpr float kDefuseKeepLeft = 1.0f;		// a defuser with this much or less left keeps defusing
constexpr float kAnswerWindowExtra = 3.0f;	// s: the window of a reaction is budget + this
constexpr float kAttackerRecent = 1.0f;		// s: an attacker that hit this recently counts as "current"

struct HitReactRow { float budget, turnRate, sightReaction; };	// seconds, degrees per second, seconds
const HitReactRow &HitRowFor( Difficulty d );		// easy 1.2 / 300 / 0.40, normal 0.8 / 450 / 0.25, hard 0.5 / 720 / 0.12, expert 0.5 / 900 / 0.08; an unknown value gives normal
// the longest answer for an attacker straight behind: tick + max( 180 / turn, ( 180 - fov / 2 ) / turn + tick + sightReaction )
float WorstCaseAnswer( const HitReactRow &r, float fovDeg, float tick );

// P15ct.1 (R6): a hard or expert bot that first sees an enemy within kFirstSightConeDeg of where it looks turns to it at its answer-a-hit rate for kFirstSightWindowS (until it has fired at him)
constexpr float kFirstSightConeDeg = 30.0f, kFirstSightWindowS = 1.0f;
float FirstSightTurnScale( Difficulty d, float firstAngleDeg, float sinceFirstSeen, bool firedAtIt );	// the look-rate factor (>= 1); easy and normal: 1

enum class HitKind : unsigned char { None = 0, Bullet, Blast };
struct HitFacts
{
	bool attackerIsPlayer, attackerAlive, attackerIsVictim, attackerHostile;
	bool inflictorIsPlayer;		// true: a bullet or a blow; false: a grenade or another object
	bool attackerKnown;		// the bot's memory holds a Seen / LastSeen entry for the attacker
};
HitKind AttributeHit( const HitFacts &f );

struct HitCand { int ent; bool seen; float damage1s; float lastHitAgo; float dist; };
// the attacker to turn to: -1 none. A Seen one wins; else the current one if he hit within kAttackerRecent; else the most damage in the last second; ties the nearer.
// A switch away from `current` needs sinceSwitch >= kAnswerSwitchGap (the current one is kept while it is a candidate).
int PickHitAttacker( const HitCand *c, int n, int current, float sinceSwitch );

enum class ReactPhase : unsigned char { Idle = 0, Turn, Engage };
struct ReactIn
{
	ReactPhase phase;
	bool newHit, attackerSeen, attackerGone;
	float viewErrDeg, facedUnseenFor, sinceStart, budget;
	bool blind, defuseAlmostDone;
};
struct ReactOut { ReactPhase phase; bool pushAnswer, pushFight, pushCover, end; };
ReactOut StepHitReact( const ReactIn &in );
const char *ReactPhaseName( ReactPhase p );		// "idle" "turn" "engage"
}
