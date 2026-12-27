/*
tf_bot_flank_run.h - Tactical Force P15cm.7: the Special Force team plan toward one objective, a flank and a distraction (server side, tf_bot_flank_run.cpp)
One plan per round for the hostage group the team goes for (hostage rescue, H35) or the planted bomb (bomb defuse, H36). The pure rules are game_shared/bot/tf_bot_flank.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_flank.h"

namespace tf_bot_flank_server
{
enum class Role : unsigned char { None = 0, Flank, Distract, Wave1, Wave2 };
const char *RoleName( Role r );
enum class Objective : unsigned char { None = 0, Hostages, Bomb };

void Reset( void );			// a new level
void Frame( void );			// StartFrame, after tf_bot_team::Update: makes the plan, watches the push; 2 Hz
Role RoleOf( int slot );		// the plan role of that player slot (None when no plan or the bot has none)
int EarlyFetchMode( void );			// P15cm.7b: 2 the early fetch (always, in the real game), 1 without the run-past, 0 off; tf_dev_bot_early_fetch in the test build
bool EarlyFetchOpen( int round, float liveAge );	// P15cm.7b (H46): the early fetch of that round is open at that age (seconds since it went live): no plan yet, the bots go straight for the hostages
bool Active( void );			// a plan is held for this round and has not ended
bool Pushed( void );			// everybody goes in
Objective ObjectiveKind( void );
tf_bot_flank::PlanKind Kind( void );
int PlanId( void );			// grows with every plan made (a bot resets its hop counter when it changes)
bool ObjectivePoint( Vector &out );
bool HoldPoint( Vector &out );		// where the distractors hold
int HopCount( void );			// the hops of the second route (the last is its end near the objective)
bool HopPoint( int hop, Vector &out );
void NoteHolding( int slot );		// a distractor stands at the hold spot (the 20 s of holding start with the first)
bool WaveReleased( float now );		// the second wave may leave
float PlanAge( float now );
// the bot is bound to the plan now: a flanker has hops to walk, a distractor has not been pushed, a second-wave bot has not been released
bool Controls( int slot, float now );
#ifdef TF_DEV_TESTS
void DevForcePush( tf_bot_flank::PushWhy why );	// tf_test_bot_flank
void DevForgetPlan( void );				// the next Frame makes a new plan
int DevFlankersAlive( void );
void DevDraw( void );					// tf_dev_bot_flank_draw: the two routes as beams to the host
#endif
}
