/*
tf_bot_flank_run.h - Tactical Force P15cm.7, P15cq.10: the Special Force team plan toward one objective, up to three routes (server side, tf_bot_flank_run.cpp)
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
enum class Role : unsigned char { None = 0, Route, Wave1, Wave2 };
const char *RoleName( Role r );
enum class Objective : unsigned char { None = 0, Hostages, Bomb };

void Reset( void );			// a new level
void Frame( void );			// StartFrame, after tf_bot_team::Update: makes the plan, watches the push; 2 Hz
Role RoleOf( int slot );		// the plan role of that player slot (None when no plan or the bot has none)
int RouteOf( int slot );		// the route (0 based) of a Route bot, else -1
int RouteCount( void );			// the routes of the plan (0 none, 1 for waves)
bool Active( void );			// a plan is held for this round and has not ended
bool Pushed( void );			// everybody goes in
Objective ObjectiveKind( void );
tf_bot_flank::PlanKind Kind( void );
int PlanId( void );			// grows with every plan made (a bot resets its hop counter when it changes)
bool ObjectivePoint( Vector &out );
bool HoldPoint( int slot, Vector &out );	// where the group of that bot holds
int HoldHop( int slot );		// the hop of the bot's route that is its hold spot (-1 none)
int NearestHop( int slot, const Vector &feet );	// where a bot joins its route: the route's hop nearest to it, at most the hold hop
int HopCount( int slot );		// the hops of the bot's route (the last is its end near the objective)
bool HopPoint( int slot, int hop, Vector &out );
void NoteHolding( int slot );		// a bot stands at its hold spot (a group is in place when all its living bots do)
bool WaveReleased( float now );		// the second wave may leave
float PlanAge( float now );
// the bot is bound to the plan now: a route bot has hops to walk, a second-wave bot has not been released
bool Controls( int slot, float now );
#ifdef TF_DEV_TESTS
void DevForcePush( tf_bot_flank::PushWhy why );	// tf_test_bot_flank
void DevForgetPlan( void );				// the next Frame makes a new plan
void DevDraw( void );					// tf_dev_bot_flank_draw: the routes as beams to the host
#endif
}
