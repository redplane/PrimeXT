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
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_escort_routes.h"

namespace tf_bot_flank_server
{
enum class Role : unsigned char { None = 0, Route, Wave1, Wave2, Leader, Escort, Flanker, Rescuer, Attacker, Guard };	// P15ct.5: Leader, Escort and Flanker are the roles of the escort plan of a hostage round
const char *RoleName( Role r );
enum class Objective : unsigned char { None = 0, Hostages, Bomb, Escort };	// P15ct.5: Escort = a hostage round (the plan goes from the hostages to the zone); Hostages = the P15cq.10 routes to the hostages (only with tf_dev_rebel_old / tf_dev_sf_old)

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
// ---- P15ct.5 (H89, H110 to H112): the escort plan of a hostage round ----
bool Escorting( void );			// an escort plan is held and has not ended
int GroupOfSlot( int slot );		// the hostage group (tf_bot_escort_routes) the bot works for, -1 none
int FlankRouteOf( int slot );		// the escort route (0 based) of a Flanker, -1 none
int LeaderOf( int group );		// the Special Force bot that leads most of the group's hostages, else its caller, else a fetcher of it (a player slot, 0 none)
bool CallerFor( int slot, int &group );	// the bot is the caller (no followers yet) of a group
int FetchFor( int slot );		// the hostage entity this bot was told to fetch (call and lead), 0 none
int CoverFor( int slot );		// the hostage entity that runs alone to a zone and this bot covers (H112), 0 none
// ---- P15cx.2 (H135 to H138, H149 to H154, H158): the rescue plan (rescuers and attackers) of a hostage round ----
bool RescueOn( void );			// the rescue plan is the Special Force plan of a hostage round (the real game always; the test build unless tf_dev_sf_old 1 or tf_dev_sf_escort 1)
bool Rescuing( void );			// a rescue plan is held and has not ended
bool GroupOn( void );			// P15cx.11: the rescue plan walks out as one group (false with tf_dev_rescue_86 1)
struct GroupInfo { int rescuer; int state; int guide; bool isGuide; bool lagHold; float guideAlong, firstAlong, lastAlong, rescuerAlong; int route, group; int members, memberIdx; };
bool GroupInfoOf( int slot, GroupInfo &out );	// an attacker (his rescuer's group) or a rescuer; false: none
void NoteCollectEnded( int rescuerSlot );	// the rescuer's collect ended: he walks out with his followers
bool EscapeStuck( int slot );		// P15cx.11 (H193): a guide or rescuer that stood still for 9 s gives up the lead or takes another route
bool GhostCentre( Vector &out );	// H196 G4: the centre of the living Special Force bots of a Ghost match group
int GhostPaceNow( void );		// H196 G5: 0 walk, 1 slow, 2 hold (a Ghost match group)
bool IsRescuer( int slot );
int AttackGroupOf( int slot );		// the hostage group of the route an attacker sweeps, -1 none (Hunt from the start)
int AttackRouteOf( int slot );		// the candidate route (0 based, tf_bot_escort_routes) an attacker sweeps, -1 none
bool SweepToZone( int slot );		// the attacker starts at the hostage end and sweeps toward the zone (false: it starts at the zone end)
bool HostagesNeedRescue( void );	// some living hostage is not rescued yet (false: every Special Force bot hunts)
bool LongRifle( int slot );		// the attacker was given a sniper or marksman rifle for the long halls
int RescuerRoute( int slot );		// a rescuer's chosen candidate route (>= 0), -1 = wait in cover (none clear yet), -2 = not a rescuer or no route to choose
float RescuerWaited( int slot );	// the seconds this rescuer has waited for a clear route
tf_bot_escort::RouteState RouteStateOf( int group, int route );
float RescuerToZone( int group );	// the nearest rescuer with followers of that group: his straight distance to the zone (-1 none)
bool RescuerAlong( int group, int route, float &along );		// a rescuer with followers within 10 m of that route: his progress along it (u from the hostage end)
const char *RoleNameOf( int slot );	// "rescuer" "attacker" "leader" ... for the log lines
// ---- P15cx.6 (H173 to H175): guards, the rescuers' anchor, the old mode ----
bool RescueOld( void );			// tf_dev_rescue_old 1 (test build only): tasks 69 to 72 as merged (no guards, no leash, the 20 s wait, the old collect); the real game is always false
bool GuardsOn( void );			// Rescuing() and not RescueOld(): the new rescue rules (fixes 1 to 3, H173, H174, H175) are on
bool IsGuard( int slot );
int GuardOf( int slot );		// the rescuer (player slot) this guard covers, 0 none
// ---- P15cx.8 (H182): the attackers clear the route, the rescuer follows behind them ----
bool FollowOn( void );				// GuardsOn() and not tf_dev_rescue_83 / tf_dev_rescue_76 (the test cvars always false in the real game)
float FrontOf( int rescuerSlot );		// the cleared front along his route in u from the hostage end (-1 none)
int ClearForOf( int slot );			// the rescuer (player slot) this attacker or guard clears for, 0 none
void NoteHeld( int rescuerSlot, bool held, float now );	// the rescuer holds behind the front (the at30 state `held`)
bool HeldBehind( int rescuerSlot );
int ClearerCount( int rescuerSlot );	// the living Special Force players who can clear for a rescuer: attackers, guards, humans (not the rescuers)
void SfCounts( int slot, int &otherBots, int &humans );	// the living Special Force bots other than `slot` and the living Special Force humans
bool RescuerGroupDist( int slot, const Vector &feet, float &dist );	// the distance to the nearest hostage of his group that nobody leads or that he leads (false: none)
bool RescuerAnchor( int slot, Vector &out );	// the place a rescuer stays near before he leads: the centre of the living hostages of his group that nobody leads (false: none)
bool GuardAnchor( int guardSlot, Vector &out, bool &leading, int &rescuerSlot );	// the group the guard covers: the rescuer's place while he leads, else the centre of his group's hostages
#ifdef TF_DEV_TESTS
bool SfOld( void );			// tf_dev_sf_old 1: the Special Force bots of a hostage round play as before P15ct.5 (the "before" of the before / after evidence)
#endif
#ifdef TF_DEV_TESTS
void DevForcePush( tf_bot_flank::PushWhy why );	// tf_test_bot_flank
void DevForgetPlan( void );
void DevForceRouteState( int state );	// P15cx.6 (tf_test_bot_hostage route-force): every route on the board takes this tf_bot_escort::RouteState (-1 = the real facts)
void DevSeedRecord( int group, int cand, float used, float rescued, float lost );	// tf_dev_route_learn_seed: the record of a candidate route (the plan of the next round reads it)
void DevPrintRecords( void );		// tf_dev_route_learn_print: every candidate's record, value and score
bool DevRoute( int slot, int &group, int &cand );				// the next Frame makes a new plan
void DevDraw( void );					// tf_dev_bot_flank_draw: the routes as beams to the host
#endif
}
