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
}
