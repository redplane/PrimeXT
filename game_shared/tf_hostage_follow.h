/*
tf_hostage_follow.h - Tactical Force P15ct.7 (H96 to H104): the pure rules of a hostage that follows its rescuer strictly
The trail of the rescuer's own positions, the single file of the followers, the movement mode, the pace, the stuck ladder, the hand-over when the rescuer dies and the lag statistics.
Compiled into the client (self-test) and the server. No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_hostage_follow
{
constexpr float kUnitsPerMeter = 39.37f;
// H100: the file of followers (single file on the rescuer's trail, in the order they were called)
constexpr float kSlotFirst = 1.5f * kUnitsPerMeter;		// the first follower's place behind the rescuer, along his trail
constexpr float kSlotGap = 1.1f * kUnitsPerMeter;		// each next follower this much further back (no cap on followers, H20)
constexpr float kSlotTolerance = 0.3f * kUnitsPerMeter;	// within its place +/- this: it stands (when the rescuer stands)
// H99: the trail
constexpr float kTrailSpacing = 16.0f;				// a point every 16 u of the rescuer's movement (or at once when his state bits change)
constexpr int kTrailPoints = 512;				// a ring: 8192 u (208 m) of trail, more than the longest escort
constexpr float kTrailCut = 96.0f;				// two samples farther apart than this (a teleport, a respawn, a test's PutPlayer): the trail restarts at the new point
constexpr float kShortcutReach = 3.0f * kUnitsPerMeter;	// it may cut to a later trail point within this when the straight walk is clear
constexpr float kDirectReach = 6.0f * kUnitsPerMeter, kDirectRise = 18.0f;	// the rescuer this near, on its floor, with a clear straight walk: it walks straight to its place
// H101: the pace
constexpr float kCatchUpFactor = 1.15f;			// x tf_speed::kBaseMaxSpeed standing, x tf_speed::kMinCrouchSpeed crouched
constexpr float kCatchUpGain = 1.5f;				// u/s of extra speed per u of excess distance (a 1 m excess: +59 u/s, capped)
constexpr float kAheadFactor = 0.8f;				// ahead of its place (he turned back): it slows to this share of his speed and lets the gap open
constexpr float kMovingSpeed = 16.0f;				// his horizontal speed above this (u/s): he is moving
// H102: stuck
constexpr float kStallProgress = 16.0f, kStallTime = 1.0f;	// less than 16 u of progress in 1 s while it should move: stalled
constexpr float kSlideFor = 1.0f, kHopAfter = 3.0f;		// the recovery ladder: slide (1 s), then the graph to a point kGraphAhead further on (to 3 s in all), then the hop
constexpr float kGraphAhead = 3.0f * kUnitsPerMeter;
// P15ct.10: the ladder never ends. The rungs run in rounds: a round that brought no progress ends at its last rung (the hop, or the rejoin when there is no leader to hop to) and the next starts at once, so a hostage
// is never longer than kHopAfter without a new attempt. A rung that finds the hostage off its trail (the graph walk goes nowhere: a shelf, a pocket, off the graph beside a ledge) walks it back to the trail: the rejoin
constexpr float kRejoinReach = 6.0f * kUnitsPerMeter, kRejoinWideReach = 12.0f * kUnitsPerMeter;	// the trail point it rejoins at is within this (3D) of its feet; the third round and later look this far
constexpr int kRejoinBack = 3, kRejoinMaxTests = 12;		// the points before the one it heads for that are looked at (it may have skipped the one before a fall), at most this many straight-walk tests per try; never further back: a rejoin that drags a hostage back along the trail undoes the route walk that was getting it past a crate (cs_office `lead`)
constexpr float kRejoinMinFlat = 24.0f;			// a point nearer than this (flat) is one it has passed
constexpr float kRejoinBan = 8.0f;				// a point it rejoined at and was stuck again at (within this) is not the pick again
constexpr float kForceTrailFor = 4.0f;			// after a rejoin it walks the trail (leaps included) for this long, whatever the mode rules say
// H104: the hand-over
constexpr float kHandoverReach = 20.0f * kUnitsPerMeter;	// P15cx.7 (H179): the other member must be within 20 m of the hostage (feet to feet); task 76: 10 m
constexpr float kHandoverReach76 = 10.0f * kUnitsPerMeter;	// tf_dev_rescue_76
constexpr float kHandoverWindow = 2.0f;				// s after the rescuer's death (a teammate arriving just behind still gets it)

enum TrailFlag : unsigned char { kTrailDucked = 1, kTrailAir = 2, kTrailLadder = 4, kTrailWater = 8 };
struct TrailPoint { float pos[3]; float time; unsigned char flags; };

class Trail
{
public:
	Trail() { Clear(); }
	void Clear( void );
	// adds when the rescuer moved >= kTrailSpacing from the newest point or his flags changed; a sample farther than kTrailCut from the newest point clears the trail first (returns 2, the new point is the only one);
	// 1 = added, 0 = not added
	int Sample( const float feet[3], float time, unsigned char flags );
	int Count( void ) const { return m_count; }
	int Dropped( void ) const { return m_dropped; }			// points forgotten from the front so far (a ring that is full, DropBefore): a held index shifts by the change of this
	const TrailPoint &At( int i ) const;				// 0 = the oldest kept point, Count() - 1 = the newest (out of range: the nearest end; an empty trail: a zero point)
	float LengthFrom( int i, const float from[3] ) const;		// the walk from `from` to point i, then along the trail to the newest point (0 for an empty trail)
	float LengthFromPoint( int i ) const;				// along the trail from point i to the newest point
	int Nearest( const float p[3], int hint, float maxDist ) const;	// the trail point nearest p searching forward from hint (then the points before it); -1 none within maxDist
	int PointBehindHead( float along ) const;			// the oldest point whose trail distance to the newest point is <= along (its place); -1 empty
	void DropBefore( int i );					// forget the points before i
	bool SegmentFlagged( int from, int to, unsigned char mask ) const;	// any point in [from, to] carries a flag of mask
private:
	TrailPoint m_p[kTrailPoints];
	int m_first = 0, m_count = 0, m_dropped = 0;
	const TrailPoint &Raw( int i ) const { return m_p[( m_first + i ) % kTrailPoints]; }
};

float SlotDistance( int order );			// kSlotFirst + order x kSlotGap (order < 0 counts 0)
int FileOrder( const float *followStartTimes, int n, int me );	// its rank among the rescuer's followers by the time each started following (ties: the lower index first); 0 for a bad index

enum class Mode : unsigned char { Stand = 0, Direct, Trail, Graph, Count };
struct ModeIn
{
	float excess;			// its trail distance to the rescuer minus its SlotDistance (u; negative = ahead of its place)
	bool leaderMoving;		// his horizontal speed > kMovingSpeed
	bool directClear;		// the rescuer within kDirectReach and kDirectRise and the straight hull walk to its place is clear
	bool onTrail;			// a trail point within kShortcutReach of its feet with a clear straight walk to it
	bool nextSegmentWalkable;	// the trail from that point to its place carries nothing a hostage cannot walk (a ladder, water, a jump or drop beyond a step)
	bool trailCut;			// the trail restarted after its current point (a teleport) or is empty
};
// excess <= kSlotTolerance and !leaderMoving -> Stand; directClear -> Direct; onTrail && nextSegmentWalkable && !trailCut -> Trail; else Graph
Mode DecideMode( const ModeIn &in );
// the speed it moves at (u/s) when it moves: leaderSpeed + kCatchUpGain x max( excess, 0 ), at least the walk (kMinMaxSpeed; crouched kMinCrouchSpeed) when excess > kSlotTolerance,
// at most kCatchUpFactor x the run (crouched: x kMinCrouchSpeed); excess < -kSlotTolerance (ahead of its place) -> the leader's speed x kAheadFactor
float FollowSpeed( float leaderSpeed, float excess, bool ducked );
bool RunGait( float speed );				// speed > tf_speed::kRunThreshold
enum class Recover : unsigned char { None = 0, Slide, GraphAhead, Hop, Count };
bool RejoinEligible( float dist, float flat, float dz, bool air, bool banned, float reach, float maxDrop, float maxRise );	// a trail point it may rejoin at: not in the air, not banned, flat >= kRejoinMinFlat, dist <= reach, dz in [-maxDrop, +maxRise]
float RejoinReach( int round );			// kRejoinReach for rounds 0 and 1, kRejoinWideReach after
bool RejoinBanned( int idx, int bannedIdx, float now, float bannedUntil );	// idx within 2 of the point it was stuck at, before bannedUntil
Recover RecoverStep( float stalledFor );		// < kStallTime None; < kStallTime + kSlideFor Slide; < kHopAfter GraphAhead; else Hop
// H97, H98: the overrides of a hostage that follows its Special Force rescuer
bool StrictRescue( bool following, bool ledBySf );	// following && ledBySf
const char *ModeName( Mode m );				// "stand" "direct" "trail" "graph"
const char *RecoverName( Recover r );			// "none" "slide" "graph-ahead" "hop"

// H104: who gets the hostage when its rescuer dies, leaves or changes team
struct HandoverCand { float dist; bool lineOfSight; bool alive; bool specialForce; bool refusedByHostage; bool isOldLeader; };
// the nearest candidate that is alive, Special Force, not the old leader, not refused, with a line of sight, dist <= kHandoverReach (the edge is inside); ties go to the first; -1 none
int PickHandover( const HandoverCand *c, int n, float reach = kHandoverReach );

// the lag of a follow (the excess in metres while the rescuer moves), kept as a histogram for the 95th percentile
class LagStats
{
public:
	LagStats() { Clear(); }
	void Clear( void );
	void Add( float excessMetres );			// negative counts as 0
	int Count( void ) const { return m_n; }
	float Avg( void ) const { return m_n > 0 ? m_sum / (float)m_n : 0.0f; }
	float Max( void ) const { return m_max; }
	float P95( void ) const;			// the upper edge of the bucket holding the 95th percentile sample (0.25 m buckets), at most Max
private:
	static constexpr int kBuckets = 64;
	static constexpr float kBucketM = 0.25f;
	int m_bucket[kBuckets];
	int m_n = 0;
	float m_sum = 0.0f, m_max = 0.0f;
};
}
