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
// ================= P15cx.2 (H135 to H138, H149, H153, H154, H158): rescuers and attackers =================
constexpr int kLargeTeamFrom = 5;			// H135: 5 or more living Special Force players -> 2 rescuers
int RescuersWanted( int sfPlayersAlive );		// <= 0 -> 0; 1 to 4 -> 1; 5 or more -> 2
struct RescueSplit { int botRescuers; int attackers; };
// players = living Special Force (bots + humans), humanLeaders = humans leading at least one hostage now, bots = living Special Force bots.
// botRescuers = clamp( RescuersWanted( players ) - humanLeaders, 0, bots ); attackers = bots - botRescuers. A lone bot is the rescuer; with 2 or more players RescuersWanted is below the players, so one player is never a rescuer.
RescueSplit RescueRoles( int sfPlayersAlive, int humanLeaders, int sfBots );
// the bot rescuers dealt over the hostage groups: the group with the most living hostages first (ties: the lower index), one rescuer per group while they last, then every extra rescuer to the largest group (H136); returns the dealt count
int DealRescuers( const int *livingPerGroup, int groups, int rescuers, int *outPerGroup );

constexpr float kChaseOffRouteU = 15.0f * kUnitsPerMeter;	// H137: an attacker chases an enemy at most this far off its route
constexpr float kAheadOfRescuerU = 15.0f * kUnitsPerMeter;	// H137: on the way back an attacker keeps at least this far ahead of the rescuer ...
constexpr float kAheadHoldU = 30.0f * kUnitsPerMeter;		// ... and waits when it is farther ahead than this
constexpr float kRescuerAtZoneU = 10.0f * kUnitsPerMeter;	// H137: the rescuer with followers this near the zone frees the zone holders
enum class AttackPhase : unsigned char { Sweep = 0, SweepBack, HoldZone, Hunt };
struct AttackIn
{
	bool hostagesNeedRescue;	// some living hostage is not yet rescued and not dead
	bool routeEndIsZone;		// the end this attacker is walking toward is the zone end
	bool reachedEnd;		// within kClearEndU of that end
	float rescuerToZoneU;		// the nearest rescuer with followers: path distance to the zone (< 0 none)
	float aheadOfRescuerU;		// how far ahead of that rescuer along the route (< 0 unknown)
};
// no hostage needs rescue -> Hunt (and Hunt stays); Sweep until its end; at the zone end -> HoldZone, at the hostage end -> SweepBack (the caller then walks toward the zone end);
// SweepBack at the zone end -> HoldZone; HoldZone -> Hunt when the rescuer with followers is within kRescuerAtZoneU of the zone
AttackPhase AttackerPhase( const AttackIn &in, AttackPhase previous );
bool ChaseAllowed( float offRouteU, AttackPhase p );		// Hunt: always; else offRouteU <= kChaseOffRouteU
bool SweepBackHolds( float aheadOfRescuerU );			// the walk toward the zone waits while the attacker is farther ahead of the rescuer than kAheadHoldU (never when unknown, < 0)
const char *AttackPhaseName( AttackPhase p );			// "sweep" "sweep-back" "hold-zone" "hunt"; "" out of range

// ---- H149: the route board ----
constexpr float kClearEndU = 10.0f * kUnitsPerMeter, kWatchRadiusU = 15.0f * kUnitsPerMeter, kClearQuietS = 10.0f;
enum class RouteState : unsigned char { Unknown = 0, HalfClear, Clear, Unsafe };
struct RouteFacts { bool reachedZoneEnd; bool reachedMiddle; float sinceRebelNearS; };	// reached = a living attacker came within kClearEndU (latched for the round); sinceRebelNearS = seconds since a Rebel was seen or heard by a Special Force bot within kWatchRadiusU of the route (1e9 never)
// Unsafe when sinceRebelNearS < kClearQuietS; else Clear when reachedZoneEnd; else HalfClear when reachedMiddle; else Unknown
RouteState RouteStateFor( const RouteFacts &f );
const char *RouteStateName( RouteState s );			// "unknown" "half-clear" "clear" "unsafe"

// ---- H138 / H158: the rescuer's route ----
constexpr float kRescuerWaitMaxS = 20.0f;
constexpr float kValueTie = 0.05f;				// two routes whose values differ by at most this are equal: the shorter wins
struct RouteChoiceIn { int n; const RouteState *state; const float *lenU; const float *value; const int *attackersAlive; float waitedS; };	// value may be null (all equal)
// the best-valued Clear route (a tie within kValueTie: the shorter), else the best HalfClear route the same way, else -1 (wait in cover) while waitedS < kRescuerWaitMaxS, else the route with the most living attackers (ties: shorter); -1 for n <= 0
int PickRescueRoute( const RouteChoiceIn &in );
// at a junction with his route Unsafe and another Clear or HalfClear, the rescuer switches
bool RescuerSwitches( RouteState mine, RouteState other, bool atJunction );
// a rescuer on a route that is not Clear does not pass the route's middle (until it is Clear or kRescuerWaitMaxS of waiting is spent)
bool RescuerMayPassMiddle( RouteState mine, float waitedS );
float DistToPolyline( const float ( *pts )[3], int n, const float p[3] );	// 3D distance to the nearest segment; 1e30 for n < 1

// ================= P15cx.6 (H173 to H175, fixes 1 to 4): rescuers stay with the hostages, leave at once, guards cover them =================
// ---- H175: guards ----
int GuardsWanted( int sfPlayersAlive, int rescuers );		// P15cx.7 (H177): rescuers >= 2 -> 1 (when another player is left); 1 rescuer -> 1 only when players - 1 >= 2; else 0
int GuardsWanted76( int sfPlayersAlive, int rescuers );		// task 76: min( rescuers, players - rescuers ), never < 0 (tf_dev_rescue_76)
struct RoleSplit3 { int botRescuers; int guards; int attackers; int dropped; };	// dropped: 0 none, 1 attackers (no bot was left for one), 2 guards
// the bots of the plan: botRescuers as RescueRoles (H135, H136); guards = min( GuardsWanted( players, botRescuers + humanLeaders ), bots - botRescuers ); attackers = the rest.
// Few bots: attackers are dropped first, then guards; a rescuer never (a lone bot rescues)
RoleSplit3 RescueGuardRoles( int sfPlayersAlive, int humanLeaders, int sfBots, bool rescue76 = false );
// ---- P15cx.7 (H177 to H181) ----
constexpr float kCoverHoldS = 5.0f;
struct CoverCand { int followers; float routeToZoneU; bool assignedAtLive; };
// which rescuer the single guard covers: the one who leads followers; both: more followers, then the one farther from his zone; none leading: the one assigned at Live; a switch only after kCoverHoldS; -1 for n <= 0
int PickCoveredRescuer( const CoverCand *c, int n, int current, float sinceLastSwitchS );
// H178: false always; true only with rescue76 (task 76's 2 s stop within 15 m)
bool LeaderStopsForFight( bool rescue76, float enemyDistU, float sinceFightStartS );
// H180: the next group of a rescuer with no followers
struct GroupCand { int fetchable; bool claimedByOther; float pathU; };	// fetchable = hostages Held or Lost; pathU < 0 unknown
bool GroupDone( int livingNotFollowingAnybody );		// <= 0
int PickNextGroup( const GroupCand *c, int n );		// the nearest (pathU; a known path beats an unknown one) with fetchable > 0 and not claimed; -1 none
// H181
constexpr float kAt30NearU = 15.0f * kUnitsPerMeter, kAt30GainU = 5.0f * kUnitsPerMeter, kAt30GainWindowS = 5.0f;
enum class At30State : unsigned char { AtGroup = 0, Walking, Strayed };
At30State RescuerAt30( float groupDistU, float gainedLast5sU, bool strayedSinceLive );
const char *At30StateName( At30State s );		// "at-group" "walking" "strayed"
// ================= P15cx.8 (H182): the attackers clear the route, the rescuer follows behind them =================
constexpr float kFrontKeepS = 20.0f, kFrontLateralU = 8.0f * kUnitsPerMeter;		// C1
constexpr float kBehindFrontU = 8.0f * kUnitsPerMeter;					// C2: the rescuer stays this far behind the front
constexpr float kFrontHoldAheadU = 30.0f * kUnitsPerMeter, kFrontResumeU = 20.0f * kUnitsPerMeter;	// C2: a clearer holds beyond 30 m ahead of the rescuer and goes on within 20 m
constexpr float kGuardClearAheadU = 15.0f * kUnitsPerMeter;				// C4
constexpr float kStallS = 10.0f, kHumanOnlyWaitS = 20.0f;				// C5
struct FrontMark { float along; float ageS; bool alive; bool clearing; float lateralU; };
// C1: the greatest `along` of the marks that are alive, clearing, within kFrontLateralU of the route and younger than kFrontKeepS; -1 none
float FrontAlong( const FrontMark *m, int n );
enum class FollowMove : unsigned char { Walk = 0, Hold, GoAlone };
enum class GoAloneWhy : unsigned char { None = 0, LastAlive, NoBotTeammate };
struct FollowIn { float myAlong; float frontAlong; bool lastAlive; bool onlyHumansLeft; float humansAbsentS; };
// C2, C5: Walk while frontAlong - myAlong > kBehindFrontU; else Hold; GoAlone only for the two exceptions (last alive; only humans left and none within the band for kHumanOnlyWaitS)
FollowMove RescuerFollow( const FollowIn &in, GoAloneWhy *why = nullptr );
float FollowTargetAlong( float frontAlong );			// frontAlong - kBehindFrontU, never < 0
const char *GoAloneWhyName( GoAloneWhy w );			// "" "last-alive" "no-bot-teammate"
bool ClearerHolds( float aheadOfRescuerU, bool holding );	// holds beyond kFrontHoldAheadU ahead, goes on within kFrontResumeU (hysteresis: holding = the last state)
// C3: the attackers dealt over the leading rescuers: more followers first (tie: longer route), at least one each while attackers last; returns the count dealt
int DealClearers( const int *followers, const float *routeLenU, int leaders, int attackers, int *outPerLeader );
bool FrontStalled( float sinceFrontGainS );			// >= kStallS
enum class At30State2 : unsigned char { AtGroup = 0, Walking, Held, Strayed };
At30State2 RescuerAt30H182( float groupDistU, float gainedLast5sU, bool strayedSinceLive, bool heldBehindFront );
const char *At30State2Name( At30State2 s );		// "at-group" "walking" "held" "strayed"
constexpr float kGuardRingU = 8.0f * kUnitsPerMeter, kGuardAheadU = 5.0f * kUnitsPerMeter, kGuardFightU = 20.0f * kUnitsPerMeter, kGuardChaseU = 8.0f * kUnitsPerMeter, kGuardHitS = 2.0f;
enum class GuardMove : unsigned char { Cover = 0, Ahead, Return };
// collecting (leader not leading): Cover (a spot 4 to 8 m from the group toward the threat); leading: Ahead (kGuardAheadU ahead on his route); beyond kGuardRingU + kGuardChaseU from the group: Return
GuardMove GuardAction( bool leaderLeading, float distToGroupU );
const char *GuardMoveName( GuardMove m );		// "cover" "ahead" "return"
bool GuardMayFight( float enemyToGroupU, bool hitRecently );	// enemyToGroupU <= kGuardFightU || hitRecently
// the dead rescuer's successor: his guard (alive) first (guardAlive[i] true), else the nearest attacker (H136); returns the index in the list it came from, -1 none; *isGuard tells which list
int PickSuccessor( const bool *guardAlive, int nGuards, const float *attackerDistU, const bool *attackerAlive, int nAttackers, bool *isGuard );
// ---- H173: the rescuer's leash before he leads ----
constexpr float kRescuerLeashU = 15.0f * kUnitsPerMeter;	// an enemy within this of him or of the hostage group is fought
constexpr float kRescuerHitS = 2.0f;				// or one that hit him this recently
bool RescuerMayFight( float enemyToMeU, float enemyToGroupU, float sinceHitS, bool leading );	// leading: always (H111 governs the walk); else within the leash of him or the group, or hit within kRescuerHitS
bool RescuerMayThrow( bool leading );				// before he leads: no grenade throw
bool RescuerMustReturn( float toGroupU, bool leading );		// not leading and farther than kRescuerLeashU from the group
// ---- H174: no wait ----
// the best-valued route (H158 value; a tie within kValueTie: the shorter), Clear or not; an Unsafe route only when every route is Unsafe; -1 only for n <= 0
int PickRescueRouteNow( const RouteChoiceIn &in );
// while leading: switch at a junction when his route is Unsafe and another route is not Unsafe and its value is at least his (H174; H138's junction rule kept)
bool RescuerSwitchesNow( RouteState mine, RouteState other, float myValue, float otherValue, bool atJunction );

// ---- H153, H154: long halls and long rifles (Default only) ----
constexpr float kLongHallU = 40.0f * kUnitsPerMeter;		// H153 (human: "At least 40m")
constexpr float kHallStraightU = 150.0f;				// every route point of the stretch within this of the line between its ends
constexpr float kHallHoldMaxS = 8.0f;
bool StraightStretch( const float ( *pts )[3], int from, int to, float maxDevU );	// every point between within maxDevU of the segment pts[from] - pts[to]
bool IsLongHall( float clearLineU );				// >= kLongHallU
int LongRifleAttackers( int attackers );			// attackers >= 2 ? max( 1, attackers / 3 ) : 0
enum class HallMove : unsigned char { Walk = 0, Hold, Leave };
// a long-rifle attacker: at a hall's near end Hold (scoped) while heldS < kHallHoldMaxS and no other attacker has reached the far end, then Leave; not at a near end: Walk
HallMove LongRifleHallMove( bool atNearEnd, float heldS, bool otherAtFarEnd );
const char *HallMoveName( HallMove m );			// "walk" "hold" "leave"
// may this hostage round give role weapons: Default game play (not a Ghost match), a long hall on a route of the plan, not the old mode
bool RoleWeaponsApply( bool ghostMatch, bool anyLongHall, bool oldMode );
// ================= P15cx.11 (H185-H196): the escort walks out as one group =================
constexpr float kGroupNearU = 10.0f * kUnitsPerMeter, kFormMaxS = 15.0f;	// H191
// H191: the attackers dealt over the rescuers: the rescuer with the most hostages first, at least one each while attackers last, then one more in turn; returns the attackers dealt
int DealGroupAttackers( const int *hostagesPerRescuer, int rescuers, int attackers, int *outPerRescuer );
enum class GroupState : unsigned char { Gathering = 0, Forming, Moving };
// collect not ended: Gathering; ended: Moving when min( 2, alive ) attackers are within kGroupNearU or kFormMaxS passed since, else Forming; no attacker alive: Moving at once (the rescuer leads)
GroupState GroupStateFor( bool collectEnded, int attackersNear, int attackersAlive, float sinceCollectEndS );
const char *GroupStateName( GroupState s );		// "gathering" "forming" "moving"
// H190: the group's guide among its living attackers: the one nearest ahead of the first hostage along the route (none ahead: the nearest behind); -1 none
int PickGuide( const float *alongOfAttacker, const bool *alive, int n, float firstHostageAlong );
// H192
constexpr float kPointMinU = 6.0f * kUnitsPerMeter, kPointMaxU = 10.0f * kUnitsPerMeter, kPointCapU = 15.0f * kUnitsPerMeter;
constexpr float kRearMinU = 3.0f * kUnitsPerMeter, kRearMaxU = 5.0f * kUnitsPerMeter;
float PointTargetAlong( float guideAlong );		// guideAlong + 8 m
float RearTargetAlong( float lastHostageAlong );		// lastHostageAlong - 4 m (never < 0)
bool RearFacesBack( bool enemySeenAhead );		// true unless an enemy is seen ahead
// H193
constexpr float kGroupStopMaxS = 5.0f;
enum class GroupStopWhy : unsigned char { None = 0, Call, HostageLag, InZone, Forming, Stuck };
bool GroupStopAllowed( GroupStopWhy why, float stoppedS );	// a named reason: allowed (Stuck: never); none: at most kGroupStopMaxS
const char *GroupStopName( GroupStopWhy w );
enum class StuckAct : unsigned char { None = 0, Replan, Unstuck, SkipNode };
StuckAct LeaderStuck( float movedU, float windowS );		// < 0.5 m: 3 s Replan, 6 s Unstuck, 9 s and on SkipNode
// H194
constexpr float kAtSpawnU = 8.0f * kUnitsPerMeter;
bool At30AtSpawn( float distToStartU, bool forming );		// true = a failure: within 8 m of its start and not forming
// H196 (Ghost match, section 4b)
constexpr float kGhostRingU = 7.0f * kUnitsPerMeter, kGhostMinGapU = 1.5f * kUnitsPerMeter;
constexpr float kGhostSlowU = 9.0f * kUnitsPerMeter, kGhostStopU = 14.0f * kUnitsPerMeter, kGhostStopAfterS = 4.5f, kGhostHoldMaxS = 10.0f, kGhostFormS = 5.0f;		// H197 tuning: step 2 used 12 / 18 m, 4 s, 6 s (Special Force won 70 % after H198 / H199); step 4 (8 / 12 m, 4 s) gave 36 %, step 5: slow beyond 9 m, hold beyond 14 m for 4.5 s (the design values gave 64 % with two keepers)
bool GhostGroupMode( bool ghostMatch, bool hostageRound );
float GhostSectorFor( int memberIdx, int members, bool isRescuerLeading );	// offset in degrees from the travel direction (0 front, 180 rear)
enum class GhostPace : unsigned char { Walk = 0, Slow, Hold };
GhostPace GhostGroupPace( float farthestMemberU, float farthestSinceS, float heldS );	// beyond kGhostStopU for kGhostStopAfterS: Hold (at most kGhostHoldMaxS, then Walk); beyond kGhostSlowU: Slow
bool GhostMayChase( float distFromCentreU );
bool GhostMayHunt( bool hostageNeedsRescue );	// H199: a Special Force bot of a Ghost match never hunts a ghost while a hostage needs rescue

// the name of a route for the hint to human teammates: one route -> "main"; else the side of the route's middle seen from the group toward the zone: "left", "middle" (within 4 m of the line) or "right"
const char *RouteSide( const float groupCentre[3], const float zonePoint[3], const float routeMid[3], int routes );
}
