/*
tf_bot_grenade.h - Tactical Force P15ba.10: bots carry and throw explosive grenades and flashbangs (pure, engine-free, compiled into both DLLs)
The decision (which grenade, if any, at an opportunity), the safety rules (never hurt self or team), the aim (the view pitch that makes the real throw land on a
point, from the grenade's own physics in tf_grenade), the spam rule (a team spot table) and the round give counts. The traces, the memory and the task are the server's
(server/bot/tf_bot_grenade_run.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kThrowCooldown = 8.0f, kTeamSpotTime = 4.0f, kTeamSpotRadius = 300.0f;
constexpr float kFragSafetyMargin = 32.0f, kThrowShortFraction = 0.15f, kLandTolerance = 48.0f, kFlashCandRadius = 300.0f;
constexpr float kRoutePassDist = 400.0f, kRouteLookAhead = 600.0f, kGroupRadius = 150.0f, kPushDesire = 89.0f, kMinPushTime = 1.5f;
constexpr float kThrowAbortSeenDist = 300.0f;	// an enemy in view this near during the pin pull aborts the throw
constexpr int kTeamSpotMax = 32;
constexpr float kFlatFloorNormalZ = 0.98f;	// the flight must first meet a flat floor (about 11 degrees at most): on a slope the grenade rolls away from the aim
constexpr float kImpactSafeFraction = 0.75f;	// a frag may first land no nearer the thrower than this fraction of its blast radius (the roll after the first bounce is never exactly known)
constexpr float kPlanSpotHold = 3.0f;		// a planned throw holds its spot this long before the release (then kTeamSpotTime from the release)

float ThrowWill( Difficulty d );		// Easy 0.3, Normal 0.6, Hard 0.85, Expert 1.0
enum class Opportunity : unsigned char { None = 0, Hunt, Route, Duel, Group, Shield };
const char *OpportunityName( Opportunity o );	// "none" "hunt" "route" "duel" "group" "shield"
enum class GrenadeKind : unsigned char { None = 0, Frag, Flash };
const char *GrenadeKindName( GrenadeKind k );	// "none" "frag" "flash"

struct GrenadeIn
{
	bool live, frozen, blind, busyTask;
	Opportunity opp;
	bool willRoll;					// the once-per-opportunity roll won
	bool hasFrag, fragLanding, fragCooldown;	// fragLanding: a valid frag landing was found (FragSafe); fragCooldown: still cooling down (own or team spot)
	bool hasFlash, flashLanding, flashCooldown;
	bool willPush;					// the opportunity is followed by a push (Hunt, Route, Duel, Shield)
};
GrenadeKind DecideGrenade( const GrenadeIn &in );	// None when a gate fails; a flash before a frag when a push follows; a group is always a frag

// D4: the frag lands where the bot's eye and every teammate are outside blastRadius + kFragSafetyMargin (a NaN distance is unsafe)
bool FragSafe( float botToLanding, float blastRadius, const float *teammateToLanding, int nTeam );

// D3: a flash landing, the traces done by the caller
struct FlashCand { bool botEyeBlocked; float botEyeDist; bool enemyEyeClear; bool teammateClearWithin; bool reachable; float toEnemy; };
int PickFlashLanding( const FlashCand *c, int n, float flashRadius );	// -1 none; the valid one nearest the enemy

// D5: the real throw's flight. eyeHeight = the eye above the feet (the release point is eye + 16 u along the launch direction); view pitch: engine sign (negative = up)
bool GrenadeViewPitch( int grenadeWeaponId, float eyeHeight, float horiz, float dz, float &pitchOut );	// the low arc to a point horiz away (flat) and dz above the eye; false beyond reach
int GrenadeArc( int grenadeWeaponId, float eyeHeight, const Vec3 &eye, float viewPitch, float viewYaw, Vec3 *out, int max );	// points 0.05 s apart from the release point (no bounce)
Vec3 AimPointFor( const Vec3 &from, const Vec3 &landing );	// the landing pulled kThrowShortFraction of the horizontal distance toward `from` (the roll after the bounce)

// D7: the team spot table
struct TeamSpot { Vec3 pos; float until; };
bool SpotTaken( const TeamSpot *spots, int n, const Vec3 &p, float now );

// D1: what a bot carries at a round start: the target counts (frag, flash)
struct GrenadeCounts { int frag, flash; };
GrenadeCounts BotGrenadeCounts( bool bannedFrag, bool meleeOnly, bool isVip, const int held[2], const int maxCarry[2] );
}
