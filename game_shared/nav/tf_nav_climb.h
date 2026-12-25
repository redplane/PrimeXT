/*
tf_nav_climb.h - Tactical Force P15ci.5d: the climb plan of a tight jump link (engine-free)
A tight link (a jump or crouch-jump rising more than 30 u: the cs_italy_cz barrel under the balcony) is not taken from wherever the link starts. The server flies
the hull through the world (SimulateJump, 60 Hz, gravity, the jump speed, the duck in the air) for take-off points along parallel lines and keeps the line, the
approach speed and the take-off window that land on the far node most widely (PlanClimb). A climbing bot runs up on that line and takes off inside the window.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_nav_types.h"

namespace tf_nav
{
constexpr float kPlanSpeeds[3] = { 60.0f, 90.0f, 135.0f };
constexpr float kTightRiseU = 30.0f, kRunUpU = 40.0f, kClimbEngageU = 160.0f, kQueueBackU = 72.0f;
constexpr float kPlanLateralMaxU = 24.0f, kPlanLateralStepU = 4.0f, kPlanAlongStepU = 2.0f, kPlanAlongMaxU = 96.0f;
constexpr float kLandTolZ = 8.0f, kLandTolXY = 48.0f, kTakeoffLateralTolU = 4.0f, kTakeoffSpeedTol = 0.15f;
constexpr float kJumpSpeedU = 268.328f, kDuckLiftU = 18.0f, kHullHalfU = 36.0f, kMinWindowU = 4.0f;
constexpr int kPlanOffsets = 13;		// 0, -4, +4 ... -24, +24

// A hull trace through the world (the server answers with UTIL_TraceHull of the standing hull or of the 36 u duck hull): how far along from -> to the hull gets (1 = all the way), the plane it
// stopped at (a unit normal; zero when nothing was hit) and whether it started inside the world
struct JumpHit { float fraction; Vec3 normal; bool startSolid; };
class IJumpWorld
{
public:
	virtual ~IJumpWorld() {}
	virtual JumpHit Trace( bool duckHull, const Vec3 &from, const Vec3 &to ) const = 0;
	bool Solid( bool duckHull, const Vec3 &origin ) const { return Trace( duckHull, origin, origin ).startSolid; }		// is the hull at this origin inside the world
};
constexpr float kGroundNormalZ = 0.7f;		// a plane this flat or flatter is ground (pmove); a steeper one is slid along

struct JumpResult { bool landed; Vec3 landFeet; int frames; bool hitFace; };
// One flight: the feet on the start floor, the horizontal speed along dir (a unit vector in the floor plane). crouch: the duck from the first frame in the air (the feet rise 18 u,
// the origin stays). A face stops the horizontal speed; a down move into solid is the landing (found to 1/16 u). Not landed: bad input, maxFrames reached, or a fall of 160 u.
JumpResult SimulateJump( const IJumpWorld &w, const Vec3 &takeoffFeet, const Vec3 &dir, float speedU, bool crouch, float gravity, int maxFrames, Vec3 *trail = nullptr, int trailMax = 0 );		// trail: the hull origin after every frame

bool TightLink( float riseU, bool jumpLink );		// a jump link rising more than kTightRiseU

struct ClimbPlan
{
	bool valid;
	Vec3 lineFar, dir, perp;		// the line's point at the far node (units before the far node: along 0), its unit direction of travel and the unit side
	float offsetU, speedU, nearU, farU;	// the side offset of the line, the approach speed, the take-off window in units before the far node (nearU < farU)
	float ownLineU;			// the widest take-off window on the link's own line (offset 0): a plain take-off there lands, so the follower needs no run-up from the executor
	bool crouch;
};
// the point of the line `alongU` units before the far node
Vec3 PlanPoint( const ClimbPlan &p, float alongU );
float PlanAlong( const ClimbPlan &p, const Vec3 &pos );		// units before the far node along the line (negative: past it)
float PlanLateral( const ClimbPlan &p, const Vec3 &pos );		// the side distance from the line

// The plan is built one lateral offset at a time (a server frame does one); the whole in a loop is PlanClimb.
class PlanBuilder
{
public:
	void Begin( const IJumpWorld *w, const Vec3 &fromFloor, const Vec3 &toFloor, bool crouch, float gravity, float maxSpeed );
	bool Step( void );				// one lateral offset; true when finished
	bool Done( void ) const { return m_step >= kPlanOffsets || !m_ok; }
	const ClimbPlan &Result( void ) const { return m_best; }
	int Flights( void ) const { return m_flights; }
private:
	const IJumpWorld *m_w = nullptr;
	Vec3 m_from = {}, m_to = {};
	bool m_crouch = false, m_ok = false;
	float m_gravity = 800.0f, m_maxSpeed = 0.0f;
	int m_step = 0, m_flights = 0;
	float m_bestWidth = 0.0f, m_ownWidth = 0.0f;
	ClimbPlan m_best = {};
	Vec3 m_dir = {}, m_perp = {};
};
// the widest window over the offsets x speeds x take-off points (ties: the smaller |offset|, then the lower speed); maxSpeed caps the speeds
ClimbPlan PlanClimb( const IJumpWorld &w, const Vec3 &fromFloor, const Vec3 &toFloor, bool crouch, float gravity, float maxSpeed );

// the take-off test of a running climber: along (units before the far node), lateral (off the line) and speed (along the line)
// the executor is for the crouch-jump links the follower cannot do alone: a standing jump (rise up to 41 u) is forgiving, and a crouch-jump whose own line has a take-off window of kOwnLineOkU lands from there
constexpr float kOwnLineOkU = 16.0f;
bool PlanNeeded( const ClimbPlan &p );
bool TakeoffInWindow( const ClimbPlan &p, float alongU, float lateralU, float speedU );

enum class TryResult : unsigned char { Landed = 0, Short, Wedge, Overrun };
// the end of a try: landed on the far floor; hanging or resting between the floors (a wedge); landed low (short); never took off (overrun)
TryResult ClassifyTry( float feetZ, float nearFloorZ, float farFloorZ, float acrossToFarU, bool onGround, bool tookOff );
const char *TryResultName( TryResult r );
}
