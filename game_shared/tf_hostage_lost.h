/*
tf_hostage_lost.h - Tactical Force P15cq.5: a hostage whose Special Force leader died or left (the Lost control state), H70 to H72, H76
Pure rules, compiled into the client, server and menu DLL (no engine calls), so the client self-test checks them: which plan a trait follows (the coward runs about, the brave and the neutral take cover
near where the leader died) and when a Rebel sends it home (a coward: within 5 m, or in its sight within 10 m; a neutral: in its sight within 10 m; a brave: aims a gun at it for long enough; every trait: Use).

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
constexpr float kCowardRebelNear = 5.0f * 39.37f, kCowardRebelSeen = 10.0f * 39.37f, kNeutralRebelSeen = 10.0f * 39.37f;
constexpr float kPickBudget = 3.0f;						// no run goal found within 3 s: it cowers where it stands
constexpr int kCowardTriesPerThink = 8;						// candidates tried per think

enum class LostPlan : unsigned char { CoverNearDeath = 0, RandomRuns };
LostPlan LostPlanFor( tf_hostage_rules::Trait t );			// Coward -> RandomRuns; Neutral, Brave and anything out of range -> CoverNearDeath
const char *LostPlanName( LostPlan p );					// "cover" "runs"; "" out of range
bool RunLengthOk( float pathLen );					// kCowardRunMin <= pathLen <= kCowardRunMax (edges inside)

// the nearest Rebel's facts: dist = eye to eye, seen = he is in its sight (SeesFor: line of sight, not a ghost, within 25 m), aimedLongEnough = the H11 aim rule (StepAim) for him, used = he pressed Use within 2 m
struct RebelNear { float dist; bool seen; bool aimedLongEnough; bool used; };
const char *GoHomeWhy( tf_hostage_rules::Trait t, const RebelNear &r );	// "used" (every trait), "near" (coward), "seen" (coward, neutral), "aim" (brave); nullptr = it stays
bool GoesHome( tf_hostage_rules::Trait t, const RebelNear &r );		// GoHomeWhy != nullptr
// P15ct.8 (H105 to H109): a hostage that follows nobody runs to a rescue zone when the way is safe (replaces the P15cq.6 line-of-sight reach, H73)
constexpr float kScatterMin = 5.0f * 39.37f, kScatterMax = 10.0f * 39.37f, kTowardShooterChance = 0.25f;	// a scared coward's random spots, and the chance a pick leans toward the shooter
constexpr float kRunReachBrave = 80.0f * 39.37f, kRunReachNeutral = 50.0f * 39.37f, kRunReachCoward = 30.0f * 39.37f;	// H105: the hostage route to a zone, by trait
float RunReach( tf_hostage_rules::Trait t );				// Brave 80 m, Neutral 50 m, Coward 30 m; out of range 50 m
constexpr float kQuietRadius = 15.0f * 39.37f, kQuietBrave = 3.0f, kQuietNeutral = 5.0f, kQuietCoward = 8.0f;	// H107 (a): no shot, impact or blast within 15 m for 3 / 5 / 8 s
constexpr float kRebelHeard = 8.0f * 39.37f, kRouteRebelRadius = 10.0f * 39.37f, kZoneRebelRadius = 12.0f * 39.37f, kRouteSampleStep = 2.0f * 39.37f;	// H107 (b), (c), (d)
constexpr float kWaitForSf = 20.0f * 39.37f, kRoundStartHold = 10.0f, kRunRebelSeen = 15.0f * 39.37f;	// H106, H109, H108
float QuietWindow( tf_hostage_rules::Trait t );				// 3 / 5 / 8 s; out of range 5 s
struct SafetyIn
{
	float sinceFight;	// seconds since the last shot, impact or blast within kQuietRadius (a large number = never)
	float sinceRebelSeen;	// seconds since it last saw a living Rebel (the H9 rule: line of sight, 25 m, a ghost is never seen)
	float nearestRebel;	// u, any living Rebel (ghosts included)
	bool routeWatched;	// (c) a living Rebel within kRouteRebelRadius of a route sample with a line of sight to it
	bool zoneHeld;		// (d) a living Rebel within kZoneRebelRadius of the zone goal with a line of sight to it
};
// sinceFight >= the trait's window, sinceRebelSeen >= the window, nearestRebel > kRebelHeard (8.01 m is safe), no watched route, no held zone
bool Safe( tf_hostage_rules::Trait t, const SafetyIn &s );
// the first failing check in the order "fight" "rebel-seen" "rebel-near" "route" "zone"; nullptr when safe
const char *UnsafeWhy( tf_hostage_rules::Trait t, const SafetyIn &s );
struct RunIn
{
	tf_hostage_rules::Trait trait;
	tf_hostage_control::Control control;
	bool following, blinded;
	bool sfSeenNear;	// a living Special Force member it sees within kWaitForSf
	float liveFor;		// seconds since the round went Live
	float routeLen;		// the hostage route to the nearest reachable zone goal (u); < 0 = none
	bool safe;		// Safe( ... )
};
// H105, H106, H109: control Held or Lost (cowering too), following nobody, not blinded, no Special Force member seen near, liveFor >= kRoundStartHold, 0 <= routeLen <= RunReach( trait ), safe.
// A hostage led by Special Force (following or stopped by its rescuer), going home, led by a Rebel, escaping alone, rescued or dead never runs (the control state says it)
bool MayRun( const RunIn &in );
enum class ZoneRunReaction : unsigned char { Continue = 0, TakeCover, CowardScatter };
// no fight near the hostage or the zone: Continue; a fight: a brave or neutral takes cover, a coward scatters
ZoneRunReaction ZoneRunReactionFor( tf_hostage_rules::Trait t, bool fightNearSelf, bool fightNearZone );
// H108: the run's reaction with the Rebel it sees within kRunRebelSeen and the route / zone checks added to the two fights (any one true = TakeCover / CowardScatter)
ZoneRunReaction RunReaction( tf_hostage_rules::Trait t, bool fightNearSelf, bool fightNearZone, bool rebelSeenNear, bool routeOrZoneHeld );
const char *ZoneRunReactionName( ZoneRunReaction r );			// "continue" "cover" "scatter"; "" out of range
bool CowardPicksTowardShooter( float roll );				// roll in [0,1): true when roll < kTowardShooterChance
}
