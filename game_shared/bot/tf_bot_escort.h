/*
tf_bot_escort.h - Tactical Force P15ct.5: the Special Force escort of a hostage round (engine-free, pure; compiled into both DLLs)
H89, H110 to H112: one leader per hostage group, escorts that walk 6-12 m ahead of him on his route, flankers on the other routes that push in when the leader is near the zone,
the rule that a hostage needs rescue (so nobody hunts), and the re-fetch of a hostage nobody leads.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_hostage_control.h"

namespace tf_bot_escort
{
constexpr float kUnitsPerMeter = 39.37f;
constexpr float kAheadMinU = 6.0f * kUnitsPerMeter, kAheadMaxU = 12.0f * kUnitsPerMeter;	// H89: an escort walks 6-12 m ahead of the leader on his route
constexpr float kAheadAimU = 9.0f * kUnitsPerMeter;						// the point it walks to
constexpr float kFlankPushU = 30.0f * kUnitsPerMeter;						// H89: flankers push when the leader is within 30 m of the zone
constexpr float kFlankLead = 0.20f;								// a flanker keeps its route progress at most this share ahead of the leader's
constexpr float kFlankWaitMaxS = 20.0f;							// a flanker that has waited this long on its route pushes anyway
constexpr float kLeadFightMaxStopS = 2.0f;							// H111: a leader stops at most this long to aim at an enemy ...
constexpr float kLeadFightStopDist = 15.0f * kUnitsPerMeter;					// ... that is within this
constexpr float kLeadRouteLeash = 3.0f * kUnitsPerMeter;					// H111: a leader never leaves his route by more than this to fight
constexpr float kCoverRunWithin = 5.0f * kUnitsPerMeter;					// H112: the cover of a hostage that runs alone stays within this of it
constexpr float kRefetchEveryS = 0.5f;							// H112: the fetchers are named this often

struct Split { int leaders; int escorts; int flankers; };
// bots <= 0 -> 0 / 0 / 0; leaders = min( bots, groups ) (groups <= 0 counts 1); rest = bots - leaders; flankers = rest / 3 (floor), escorts = rest - flankers (H110). routes is the routes of the first group (informational:
// with one route the flankers still exist and push at once).
Split EscortRoles( int bots, int groups, int routes );
// the escorts dealt over the leaders: every leader one first while escorts last, then the leader with the most hostages per escort (ties to the lower index); returns the escorts dealt
int DealEscorts( const int *hostagesPerLeader, int leaders, int escorts, int *outPerLeader );

enum class EscortMove : unsigned char { Advance = 0, Hold };
// along = the path distance from the leader along his route to the escort's projection (negative = behind him); leaderStopped = the leader waits for a straggler or stands.
// Hold when leaderStopped and along >= kAheadMinU, or along > kAheadMaxU; else Advance (toward leaderAlong + kAheadAimU)
EscortMove EscortAction( float alongAheadOfLeader, bool leaderStopped );

enum class FlankMove : unsigned char { Advance = 0, Wait, Push };
enum class PushWhy : unsigned char { None = 0, OneRoute, LeaderNear, Waited };
// Push when routes <= 1, leaderToZone <= kFlankPushU (< 0 = unknown: not near), or waited >= kFlankWaitMaxS; Wait when myProgress > leaderProgress + kFlankLead; else Advance. A NaN progress counts 0.
FlankMove FlankerPace( float myProgress, float leaderProgress, float leaderToZoneU, int routes, float waited, PushWhy *why = nullptr );
const char *PushWhyName( PushWhy w );	// "" "one-route" "leader-near" "waited"

// the path distance from the start of a polyline to the point of it nearest p (projection on each segment); 0 for n < 2
float AlongPolyline( const float ( *pts )[3], int n, const float p[3] );
float PolylineLength( const float ( *pts )[3], int n );
// the point of the polyline at path distance d from its start (clamped to its ends); false for n < 1
bool PointAlongPolyline( const float ( *pts )[3], int n, float d, float out[3] );

// H110: a hostage needs rescue while it is alive, not rescued and not led by a Special Force member (Held, Going home, Led by a Rebel, Lost, Escaping alone)
bool NeedsRescue( tf_hostage_control::Control c );
struct FetchCand { float routeLen; bool alive; bool hasFollowers; bool sameGroup; bool isEscortOrFlanker; };
// H112: the fetcher of a hostage: the nearest living candidate with no followers; same-group escorts and flankers first, then any other candidate; ties to the lower index; -1 none
int PickFetcher( const FetchCand *c, int n );
const char *EscortMoveName( EscortMove m );	// "advance" "hold"
const char *FlankMoveName( FlankMove m );	// "advance" "wait" "push"
}
