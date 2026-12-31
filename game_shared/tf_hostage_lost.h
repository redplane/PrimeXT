/*
tf_hostage_lost.h - Tactical Force P15cq.5, P15cv.2: a hostage whose Special Force leader died or left (the Lost control state), H70 to H72, H125
Pure rules, compiled into the client, server and menu DLL (no engine calls), so the client self-test checks them: which plan a trait follows (the coward runs about, the brave and the neutral take cover
near where the leader died); it then waits for Special Force (P15cv.2: the Rebels cannot send it home any more) or runs to a zone when it is safe.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_hostage_rules.h"
#include "tf_hostage_control.h"

namespace tf_hostage_lost
{
constexpr float kLostCoverRadius = 15.0f * 39.37f;				// the cover is within 15 m of where the leader died
constexpr float kCowardRunMin = 8.0f * 39.37f, kCowardRunMax = 20.0f * 39.37f;	// a coward's run: 8 to 20 m of path
constexpr int kCowardRuns = 3;							// then it cowers
constexpr float kPickBudget = 3.0f;						// no run goal found within 3 s: it cowers where it stands
constexpr int kCowardTriesPerThink = 8;						// candidates tried per think

enum class LostPlan : unsigned char { CoverNearDeath = 0, RandomRuns };
LostPlan LostPlanFor( tf_hostage_rules::Trait t );			// Coward -> RandomRuns; Neutral, Brave and anything out of range -> CoverNearDeath
const char *LostPlanName( LostPlan p );					// "cover" "runs"; "" out of range
bool RunLengthOk( float pathLen );					// kCowardRunMin <= pathLen <= kCowardRunMax (edges inside)

// P15cx.1 (H144 to H147): a hostage that SEES a rescue zone within 50 m runs to it when it is safe (replaces the P15ct.8 route reach, H105 to H109)
constexpr float kScatterMin = 5.0f * 39.37f, kScatterMax = 10.0f * 39.37f, kTowardShooterChance = 0.25f;	// a scared coward's random spots, and the chance a pick leans toward the shooter
constexpr float kSeeReach = 50.0f * 39.37f;				// H144: straight line from its eyes to the nearest point of the zone (every trait alike, H145)
constexpr float kRouteCap = 75.0f * 39.37f;				// H144: the hostage route to that zone
constexpr float kRejoinRadius = 10.0f * 39.37f;				// H146: a run-ahead that ends without the rescue goes back to its leader when he is this near and in sight
constexpr float kQuietRadius = 15.0f * 39.37f, kQuietBrave = 3.0f, kQuietNeutral = 5.0f, kQuietCoward = 8.0f;	// H147: no shot, impact or blast within 15 m for 3 / 5 / 8 s
constexpr float kRebelHeard = 8.0f * 39.37f, kRouteRebelRadius = 10.0f * 39.37f, kRouteSampleStep = 2.0f * 39.37f, kRunRebelSeen = 15.0f * 39.37f;	// H147, H108
float QuietWindow( tf_hostage_rules::Trait t );				// 3 / 5 / 8 s; out of range 5 s
bool ZoneInReach( bool lineOfSight, float straightU );			// lineOfSight && 0 <= straightU <= kSeeReach (NaN false)
bool RouteWithinCap( float routeU );					// 0 <= routeU <= kRouteCap (< 0 = no route, NaN false)
struct SafetyIn
{
	float sinceFight;	// seconds since the last shot, impact or blast within kQuietRadius (a large number = never)
	float sinceRebelSeen;	// seconds since it last saw a living Rebel (the H9 rule: line of sight, 25 m, a ghost is never seen)
	float nearestRebel;	// u, any living Rebel (ghosts included)
	bool routeWatched;	// a living Rebel within kRouteRebelRadius of a route sample (the route ends in the zone) with a line of sight to it
};
// sinceFight >= the trait's window, sinceRebelSeen >= the window, nearestRebel > kRebelHeard (8.01 m is safe), no watched route
bool Safe( tf_hostage_rules::Trait t, const SafetyIn &s );
// the first failing check in the order "fight" "rebel-seen" "rebel-near" "route"; nullptr when safe
const char *UnsafeWhy( tf_hostage_rules::Trait t, const SafetyIn &s );
struct RunIn
{
	tf_hostage_rules::Trait trait;
	tf_hostage_control::Control control;	// Held, Lost or Led by Special Force may run; Escaping alone, Rescued, Dead never
	bool cowerWalking;			// a coward on its way to cover does not start yet
	bool blinded;
	bool lineOfSight;			// a clear line from its eyes to a sampled point of the zone
	float straightU;			// eyes to the nearest point of the zone (u)
	float routeU;				// the hostage route to the zone (u); < 0 = none
	bool safe;				// Safe( ... )
};
enum class HoldWhy : unsigned char { None = 0, Control, Blinded, NotSeen, Far, NoRoute, RouteLong, Fight, RebelSeen, RebelNear, Route, Count };
// the first reason in the enum order; the safety reason is `unsafeWhy` (UnsafeWhy's text) when !in.safe ("fight" when null); None = may run
HoldWhy HoldWhyFor( const RunIn &in, const char *unsafeWhy );
bool MayRun( const RunIn &in );						// HoldWhyFor( in, nullptr ) == None
const char *HoldWhyName( HoldWhy w );					// "" "control" "blinded" "not-seen" "far" "no-route" "route-long" "fight" "rebel-seen" "rebel-near" "route"; "" out of range
// H146: a run that started from Led by Special Force and ended without the rescue
enum class AfterRunAhead : unsigned char { Rejoin = 0, Lost };
AfterRunAhead AfterRunAheadFor( bool leaderAliveSf, float leaderDistU, bool leaderSeen );	// Rejoin when alive on Special Force, within kRejoinRadius (edge inside) and in sight; else Lost
bool RunAheadFragTo( bool leaderConnected, bool leaderOnSf );		// H146: the rescue frag goes to the leader it left while he is connected and on Special Force
enum class ZoneRunReaction : unsigned char { Continue = 0, TakeCover, CowardScatter };
// no fight near the hostage or the zone: Continue; a fight: a brave or neutral takes cover, a coward scatters
ZoneRunReaction ZoneRunReactionFor( tf_hostage_rules::Trait t, bool fightNearSelf, bool fightNearZone );
// H108: the run's reaction with the Rebel it sees within kRunRebelSeen and the route / zone checks added to the two fights (any one true = TakeCover / CowardScatter)
ZoneRunReaction RunReaction( tf_hostage_rules::Trait t, bool fightNearSelf, bool fightNearZone, bool rebelSeenNear, bool routeOrZoneHeld );
const char *ZoneRunReactionName( ZoneRunReaction r );			// "continue" "cover" "scatter"; "" out of range
bool CowardPicksTowardShooter( float roll );				// roll in [0,1): true when roll < kTowardShooterChance
}
