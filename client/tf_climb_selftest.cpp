/*
tf_climb_selftest.cpp - tf_climb_selftest console command (Tactical Force P15ci.5d)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure climb plan (game_shared/nav/tf_nav_climb) on a synthetic world of boxes, and the learning store and the
decisions of the high-ground trips (game_shared/bot/tf_bot_learn, tf_bot_zombie AssignNearestHighSpots). tf_nav_selftest and tf_bot_selftest run it too.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#if defined( TF_DEV_TESTS ) || defined( TF_CLIMB_STANDALONE )

#ifndef TF_CLIMB_STANDALONE
#include "hud.h"
#include "utils.h"
#define SAY( ... ) gEngfuncs.Con_Printf( __VA_ARGS__ )
#else
#include <stdio.h>
#define SAY( ... ) printf( __VA_ARGS__ )
#endif
#include "nav/tf_nav_climb.h"
#include "nav/tf_nav_takeoff.h"
#include "bot/tf_bot_learn.h"
#include "bot/tf_bot_zombie.h"
#include <math.h>
#include <string.h>
#include <vector>

using namespace tf_nav;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; SAY( "PASS %s\n", name ); }
	else { g_failed++; SAY( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

// a world of solid boxes; the hull is a box (16 u each way, 36 u or 18 u up and down) swept as a point against the boxes grown by it
struct Box { float mn[3], mx[3]; };
class BoxWorld : public IJumpWorld
{
public:
	std::vector<Box> boxes;
	void Add( float x0, float y0, float z0, float x1, float y1, float z1 ) { Box b = { { x0, y0, z0 }, { x1, y1, z1 } }; boxes.push_back( b ); }
	JumpHit Trace( bool duck, const Vec3 &from, const Vec3 &to ) const override
	{
		const float half[3] = { 16.0f, 16.0f, duck ? 18.0f : 36.0f };
		const float f[3] = { from.x, from.y, from.z }, t[3] = { to.x, to.y, to.z };
		JumpHit best = { 1.0f, MakeVec3( 0, 0, 0 ), false };
		for( const Box &b : boxes )
		{
			float tEnter = 0.0f, tExit = 1.0f;
			int axis = -1;
			float sign = 0.0f;
			bool inside = true, miss = false;
			for( int a = 0; a < 3; a++ )
			{
				const float lo = b.mn[a] - half[a], hi = b.mx[a] + half[a];
				const float d = t[a] - f[a];
				if( f[a] <= lo || f[a] >= hi )
					inside = false;
				if( fabsf( d ) < 1e-9f )
				{
					if( f[a] <= lo || f[a] >= hi )
						miss = true;
					continue;
				}
				float t0 = ( lo - f[a] ) / d, t1 = ( hi - f[a] ) / d;
				float s = -1.0f;
				if( t0 > t1 ) { const float x = t0; t0 = t1; t1 = x; s = 1.0f; }
				if( t0 > tEnter ) { tEnter = t0; axis = a; sign = s; }
				if( t1 < tExit ) tExit = t1;
			}
			if( inside )
			{
				JumpHit h = { 0.0f, MakeVec3( 0, 0, 0 ), true };
				return h;
			}
			if( miss || tEnter > tExit || axis < 0 || tEnter >= best.fraction )
				continue;
			best.fraction = tEnter;
			best.normal = MakeVec3( axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f, axis == 2 ? sign : 0.0f );
		}
		return best;
	}
};

BoxWorld *Ledge( float topZ, float faceX )
{
	BoxWorld *w = new BoxWorld();
	w->Add( -2000, -2000, -100, 2000, 2000, 0 );		// the floor
	w->Add( faceX, -2000, 0, 2000, 2000, topZ );		// the ledge: a face at x = faceX, flat on top
	return w;
}

void TestSimulateJump( void )
{
	BoxWorld *w = Ledge( 61.0f, 40.0f );
	const Vec3 dir = MakeVec3( 1, 0, 0 );
	JumpResult r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 90.0f, true, 800.0f, 60 );
	Check( r.landed && Near( r.landFeet.z, 61.0f, 1.0f ) && r.landFeet.x > 24.0f, "P15ci.5d SimulateJump: a crouch-jump at 90 u/s from 24 u before the face lands on the 61 u ledge" );
	r = SimulateJump( *w, MakeVec3( 20, 0, 0.5f ), dir, 90.0f, true, 800.0f, 60 );
	Check( r.hitFace && ( !r.landed || r.landFeet.z < 5.0f ), "P15ci.5d SimulateJump: from 4 u before the face the hull hits the face and falls back to the floor" );
	r = SimulateJump( *w, MakeVec3( -40, 0, 0.5f ), dir, 90.0f, true, 800.0f, 60 );
	Check( r.hitFace && ( !r.landed || r.landFeet.z < 5.0f ), "P15ci.5d SimulateJump: from 64 u before the face it falls short" );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 90.0f, false, 800.0f, 60 );
	Check( !r.landed || r.landFeet.z < 5.0f, "P15ci.5d SimulateJump: a standing jump (45 u apex) never lands on the 61 u ledge" );
	delete w;
	w = Ledge( 41.0f, 40.0f );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 90.0f, false, 800.0f, 60 );
	Check( r.landed && Near( r.landFeet.z, 41.0f, 1.0f ), "P15ci.5d SimulateJump: a standing jump lands on a 41 u ledge" );
	delete w;
	w = Ledge( 46.0f, 40.0f );
	bool any = false;
	for( float x = -80.0f; x <= 20.0f; x += 2.0f )
	{
		r = SimulateJump( *w, MakeVec3( x, 0, 0.5f ), dir, 90.0f, false, 800.0f, 60 );
		any = any || ( r.landed && r.landFeet.z > 40.0f );
	}
	Check( !any, "P15ci.5d SimulateJump: a standing jump never lands on a 46 u ledge, from any take-off point" );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 0.0f, false, 800.0f, 60 );
	Check( r.landed && Near( r.landFeet.z, 0.0f, 0.1f ) && Near( r.landFeet.x, 0.0f, 0.1f ), "P15ci.5d SimulateJump: zero speed lands on the start floor, straight down" );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), MakeVec3( 0, 0, 0 ), 90.0f, false, 800.0f, 60 );
	Check( !r.landed, "P15ci.5d SimulateJump: a zero direction is not a flight" );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), MakeVec3( NAN, 0, 0 ), 90.0f, false, 800.0f, 60 );
	Check( !r.landed, "P15ci.5d SimulateJump: a NaN direction is not a flight" );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 90.0f, false, 800.0f, 0 );
	Check( !r.landed && r.frames == 0, "P15ci.5d SimulateJump: maxFrames 0 flies nothing" );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 90.0f, false, 800.0f, 5 );
	Check( !r.landed && r.frames == 5, "P15ci.5d SimulateJump: still in the air at maxFrames is not landed" );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, -5.0f, false, 800.0f, 60 );
	Check( !r.landed, "P15ci.5d SimulateJump: a negative speed is refused" );
	Vec3 trail[8];
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 90.0f, false, 800.0f, 8, trail, 8 );
	Check( trail[0].z > 36.5f && trail[3].z > trail[0].z && trail[3].x > trail[0].x, "P15ci.5d SimulateJump: the trail rises and advances" );
	delete w;
	w = new BoxWorld();
	w->Add( -2000, -2000, -100, 2000, 2000, 0 );
	r = SimulateJump( *w, MakeVec3( 0, 0, 0.5f ), dir, 90.0f, true, 800.0f, 80 );
	Check( r.landed && !r.hitFace, "P15ci.5d SimulateJump: an open floor lands with no face hit" );
	delete w;
}

void TestPlanClimb( void )
{
	// a 61 u ledge (crouch-jump) with a wall along the link's own line: the facade case
	BoxWorld *w = Ledge( 61.0f, 40.0f );
	w->Add( -2000, -24, 0, 2000, -8, 200 );
	const Vec3 from = MakeVec3( -60, 0, 0 ), to = MakeVec3( 60, 0, 61 );
	const ClimbPlan p = PlanClimb( *w, from, to, true, 800.0f, 147.5f );
	Check( p.valid && p.farU - p.nearU >= 8.0f && p.crouch, "P15ci.5d PlanClimb: a 61 u ledge has a crouch-jump window of at least 8 u" );
	Check( p.valid && p.ownLineU < p.farU - p.nearU && ( p.ownLineU >= kOwnLineOkU || PlanNeeded( p )), "P15ci.5d PlanNeeded: with a wall along the link's own line the plan is needed unless that line lands as well" );
	Check( p.valid && p.speedU > 0.0f && p.speedU <= 135.0f && Near( p.dir.x, 1.0f, 0.01f ) && Near( p.perp.y, 1.0f, 0.01f ), "P15ci.5d PlanClimb: the line runs toward the far node" );
	if( p.valid )
	{
		const Vec3 in = PlanPoint( p, ( p.nearU + p.farU ) * 0.5f );
		const JumpResult r = SimulateJump( *w, MakeVec3( in.x, in.y, in.z + 0.5f ), p.dir, p.speedU, true, 800.0f, 60 );
		Check( r.landed && Near( r.landFeet.z, 61.0f, 8.0f ), "P15ci.5d PlanClimb: a take-off from the middle of the window lands on the far floor" );
		const Vec3 out = PlanPoint( p, p.nearU - 14.0f );
		const JumpResult r2 = SimulateJump( *w, MakeVec3( out.x, out.y, out.z + 0.5f ), p.dir, p.speedU, true, 800.0f, 60 );
		Check( !( r2.landed && Near( r2.landFeet.z, 61.0f, 8.0f )), "P15ci.5d PlanClimb: a take-off 14 u past the window does not" );
		Check( Near( PlanAlong( p, PlanPoint( p, 30.0f )), 30.0f, 0.01f ) && Near( PlanLateral( p, MakeVec3( p.lineFar.x, p.lineFar.y + 5.0f, 0 )), 5.0f * p.perp.y, 0.01f ), "P15ci.5d PlanClimb: along and lateral measure on the plan line" );
	}
	delete w;
	w = Ledge( 61.0f, 40.0f );
	const ClimbPlan q = PlanClimb( *w, from, to, true, 800.0f, 147.5f );
	Check( q.valid && Near( q.offsetU, 0.0f ), "P15ci.5d PlanClimb: with nothing at the side the link's own line is chosen (the smallest offset wins a tie)" );
	Check( q.valid && q.ownLineU >= kOwnLineOkU && !PlanNeeded( q ), "P15ci.5d PlanNeeded: a ledge the link's own line lands on needs no run-up from the executor" );
	ClimbPlan standing = q;
	standing.crouch = false;
	standing.ownLineU = 0.0f;
	ClimbPlan invalid = standing;
	invalid.valid = false;
	Check( !PlanNeeded( standing ) && !PlanNeeded( invalid ), "P15ci.5d PlanNeeded: a standing jump link and an invalid plan never need it" );
	const ClimbPlan slow = PlanClimb( *w, from, to, true, 800.0f, 70.0f );
	Check( slow.valid && slow.speedU <= 70.0f, "P15ci.5d PlanClimb: the approach speed never exceeds the bot's run speed" );
	const ClimbPlan crawl = PlanClimb( *w, from, to, true, 800.0f, 40.0f );
	Check( !crawl.valid || crawl.speedU <= 40.0f, "P15ci.5d PlanClimb: a bot slower than the slowest plan speed plans at its own speed" );
	delete w;
	w = Ledge( 70.0f, 40.0f );
	const ClimbPlan hi = PlanClimb( *w, from, MakeVec3( 60, 0, 70 ), true, 800.0f, 147.5f );
	Check( !hi.valid, "P15ci.5d PlanClimb: a 70 u ledge is out of the crouch-jump reach: invalid" );
	delete w;
	w = Ledge( 61.0f, 40.0f );
	w->Add( -140, -10, 0, -100, 10, 60 );
	const ClimbPlan b = PlanClimb( *w, from, to, true, 800.0f, 147.5f );
	bool clear = true;
	if( b.valid )
		for( float a = b.nearU; a <= b.farU + kRunUpU; a += 2.0f )
		{
			const Vec3 pt = PlanPoint( b, a );
			clear = clear && !w->Solid( false, MakeVec3( pt.x, pt.y, pt.z + 36.5f ));
		}
	Check( b.valid && clear, "P15ci.5d PlanClimb: the run-up of the plan is clear of a prop (no take-off from behind a bollard)" );
	delete w;
	BoxWorld e;
	Check( !PlanClimb( e, from, to, true, 800.0f, 147.5f ).valid, "P15ci.5d PlanClimb: an empty world has no floor to take off from" );
	w = Ledge( 61.0f, 40.0f );
	Check( !PlanClimb( *w, MakeVec3( 0, 0, 0 ), MakeVec3( 0, 0, 61 ), true, 800.0f, 147.5f ).valid, "P15ci.5d PlanClimb: a link straight up (no horizontal direction) has no plan" );
	Check( !PlanClimb( *w, from, to, true, 0.0f, 147.5f ).valid && !PlanClimb( *w, from, to, true, 800.0f, 0.0f ).valid && !PlanClimb( *w, MakeVec3( NAN, 0, 0 ), to, true, 800.0f, 147.5f ).valid, "P15ci.5d PlanClimb: no gravity, no speed or a NaN floor is refused" );
	PlanBuilder pb;
	pb.Begin( w, from, to, true, 800.0f, 147.5f );
	int steps = 0;
	while( !pb.Step() && steps < 100 )
		steps++;
	Check( steps + 1 == kPlanOffsets && pb.Done() && pb.Flights() > 0, "P15ci.5d PlanBuilder: one lateral offset per step, 13 steps in all" );
	delete w;
}

void TestTakeoffWindow( void )
{
	ClimbPlan p = {};
	p.valid = true;
	p.nearU = 40.0f;
	p.farU = 60.0f;
	p.speedU = 90.0f;
	Check( TakeoffInWindow( p, 50.0f, 0.0f, 90.0f ) && TakeoffInWindow( p, 40.0f, 0.0f, 90.0f ) && TakeoffInWindow( p, 60.0f, 0.0f, 90.0f ), "P15ci.5d TakeoffInWindow: inside the window and at both ends yes" );
	Check( !TakeoffInWindow( p, 39.9f, 0.0f, 90.0f ) && !TakeoffInWindow( p, 60.1f, 0.0f, 90.0f ), "P15ci.5d TakeoffInWindow: just outside either end no" );
	Check( TakeoffInWindow( p, 50.0f, 4.0f, 90.0f ) && TakeoffInWindow( p, 50.0f, -4.0f, 90.0f ) && !TakeoffInWindow( p, 50.0f, 4.1f, 90.0f ) && !TakeoffInWindow( p, 50.0f, -4.1f, 90.0f ), "P15ci.5d TakeoffInWindow: 4 u off the line yes, 4.1 u no" );
	Check( TakeoffInWindow( p, 50.0f, 0.0f, 103.0f ) && !TakeoffInWindow( p, 50.0f, 0.0f, 104.0f ) && !TakeoffInWindow( p, 50.0f, 0.0f, 76.0f ) && TakeoffInWindow( p, 50.0f, 0.0f, 77.0f ), "P15ci.5d TakeoffInWindow: the speed within 15 % of the plan speed" );
	Check( !TakeoffInWindow( p, NAN, 0.0f, 90.0f ) && !TakeoffInWindow( p, 50.0f, NAN, 90.0f ) && !TakeoffInWindow( p, 50.0f, 0.0f, NAN ), "P15ci.5d TakeoffInWindow: NaN never" );
	p.valid = false;
	Check( !TakeoffInWindow( p, 50.0f, 0.0f, 90.0f ), "P15ci.5d TakeoffInWindow: an invalid plan never" );
}

void TestClassifyTry( void )
{
	Check( ClassifyTry( 61.0f, 0.0f, 61.0f, 10.0f, true, true ) == TryResult::Landed && ClassifyTry( 53.0f, 0.0f, 61.0f, 48.0f, true, true ) == TryResult::Landed, "P15ci.5d ClassifyTry: on the far floor within 8 u and 48 u across is landed" );
	Check( ClassifyTry( 61.0f, 0.0f, 61.0f, 49.0f, true, true ) != TryResult::Landed && ClassifyTry( 61.0f, 0.0f, 61.0f, 10.0f, false, true ) != TryResult::Landed, "P15ci.5d ClassifyTry: too far across, or not on the ground, is not landed" );
	Check( ClassifyTry( 39.0f, 0.0f, 61.0f, 20.0f, true, true ) == TryResult::Wedge && ClassifyTry( 52.0f, 0.0f, 61.0f, 20.0f, false, true ) == TryResult::Wedge, "P15ci.5d ClassifyTry: resting or hanging between the floors is a wedge" );
	Check( ClassifyTry( 5.0f, 0.0f, 61.0f, 40.0f, true, true ) == TryResult::Short && ClassifyTry( 18.0f, 0.0f, 61.0f, 40.0f, true, true ) == TryResult::Short, "P15ci.5d ClassifyTry: on the near floor (or the 18 u step above it) is short" );
	Check( ClassifyTry( 0.0f, 0.0f, 61.0f, 40.0f, true, false ) == TryResult::Overrun, "P15ci.5d ClassifyTry: no take-off is an overrun" );
	Check( ClassifyTry( NAN, 0.0f, 61.0f, 40.0f, true, true ) == TryResult::Short, "P15ci.5d ClassifyTry: a NaN height is short, never landed" );
	Check( !strcmp( TryResultName( TryResult::Landed ), "landed" ) && !strcmp( TryResultName( TryResult::Wedge ), "wedge" ) && !strcmp( TryResultName( TryResult::Short ), "short" ) && !strcmp( TryResultName( TryResult::Overrun ), "overrun" ), "P15ci.5d ClassifyTry: the result names" );
	Check( TightLink( 30.1f, true ) && !TightLink( 30.0f, true ) && !TightLink( 61.0f, false ) && !TightLink( NAN, true ), "P15ci.5d TightLink: a jump link rising more than 30 u" );
}

using namespace tf_bot_learn;

LinkKey K( int a )
{
	return MakeLinkKey( FloorKey( (float)a, 2.0f, 3.0f ), FloorKey( (float)a + 40.0f, 2.0f, 70.0f ));
}

TripKey TK( int d, Phase ph = Phase::Countdown )
{
	TripKey k = {};
	k.origin = StartCell( 100.0f, 200.0f, 10.0f );
	k.dest = FloorKey( (float)d, 5.0f, 150.0f );
	k.phase = ph;
	k.originKind = 0;
	return k;
}

void TestLearnLinkEstimate( void )
{
	Store s;
	LinkEstimate e = s.Link( K( 1 ));
	Check( Near( e.pTry, 0.75f ) && Near( e.pWithinTries, 1.0f - 0.25f * 0.25f * 0.25f ) && Near( e.timeS, 2.0f ) && !e.closed, "P15ci.5d learn link: no record is the prior (75 %, 3 tries, 2 s)" );
	for( int i = 0; i < 10; i++ )
		s.AddTry( K( 1 ), i != 4, 0.6f, 5 );
	e = s.Link( K( 1 ));
	Check( Near( e.pTry, ( 9.0f + 3.0f ) / ( 10.0f + 4.0f ), 0.001f ) && e.pTry > 0.85f && e.pTry < 0.87f, "P15ci.5d learn link: 10 tries, 9 ok: about 86 %" );
	for( int i = 0; i < 100; i++ )
		s.AddTry( K( 2 ), true, 0.6f, 5 );
	float w = 0, wOk = 0;
	int reps = 0;
	Check( s.LinkRecord( K( 2 ), w, wOk, reps ) && Near( w, kWeightCap, 0.001f ) && Near( wOk, kWeightCap, 0.001f ), "P15ci.5d learn link: the weight is capped at 20 however many tries are added" );
	for( int i = 0; i < 40; i++ )
		s.AddTry( K( 2 ), false, 0.6f, 6 );
	Check( s.Link( K( 2 )).pTry < 0.6f, "P15ci.5d learn link: new evidence still moves a capped record" );
	Store c;
	for( int i = 0; i < 6; i++ )
		c.AddTry( K( 3 ), false, 1.0f, i % 2 ? 7 : 8 );
	Check( c.Link( K( 3 )).closed, "P15ci.5d learn link: 6 failures by 2 bots close the link" );
	Store one;
	for( int i = 0; i < 6; i++ )
		one.AddTry( K( 3 ), false, 1.0f, 7 );
	Check( !one.Link( K( 3 )).closed, "P15ci.5d learn link: 6 failures by one bot do not close it" );
	Store few;
	for( int i = 0; i < 5; i++ )
		few.AddTry( K( 3 ), false, 1.0f, i % 2 ? 7 : 8 );
	Check( !few.Link( K( 3 )).closed, "P15ci.5d learn link: 5 failures are too few" );
	c.Advance( 179.0 );
	const bool still = c.Link( K( 3 )).closed;
	c.Advance( 2.0 );
	Check( still && !c.Link( K( 3 )).closed, "P15ci.5d learn link: a closed link is offered again after 180 s of play" );
	c.AddTry( K( 3 ), false, 1.0f, 7 );
	Check( c.Link( K( 3 )).closed, "P15ci.5d learn link: a failed try after the reopening closes it again" );
	Store ok;
	for( int i = 0; i < 4; i++ ) ok.AddTry( K( 4 ), true, 1.0f, 9 );
	ok.AddLink( K( 4 ), 5.0f );
	ok.AddLink( K( 4 ), 3.0f );
	const LinkEstimate t = ok.Link( K( 4 ));
	Check( Near( t.timeS, ( 4.0f * 2.0f + 2.0f ) / 3.0f, 0.001f ), "P15ci.5d learn link: the climb time blends the prior (2 s, weight 1) with the records" );
	Store none;
	const float prior = LinkExtraCostU( none.Link( K( 99 )), 147.5f );
	Check( prior > 0.0f && prior < 10.0f, "P15ci.5d learn link: the extra cost of an unknown link is small and positive (the prior's retries)" );
	Store bad;
	for( int i = 0; i < 10; i++ ) bad.AddTry( K( 5 ), i < 5, 1.0f, 3 );
	Check( LinkExtraCostU( bad.Link( K( 5 )), 147.5f ) > prior, "P15ci.5d learn link: the cost grows as the success falls" );
	LinkEstimate closed = { 0.1f, 0.2f, 2.0f, true };
	LinkEstimate odd = { NAN, NAN, 2.0f, false };
	Check( Near( LinkExtraCostU( closed, 147.5f ), kClosedCostU ) && LinkExtraCostU( odd, 147.5f ) == 0.0f, "P15ci.5d learn link: a closed link costs the closed cost, a NaN estimate nothing" );
	LinkEstimate fast = { 0.99f, 0.99f, 0.5f, false };
	Check( LinkExtraCostU( fast, 147.5f ) == 0.0f, "P15ci.5d learn link: the extra cost is never negative" );
	Store nan;
	nan.AddTry( K( 6 ), true, NAN, 1 );
	nan.AddLink( K( 6 ), NAN );
	nan.AddLink( K( 6 ), -1.0f );
	Check( nan.Link( K( 6 )).timeS == 2.0f, "P15ci.5d learn link: NaN and negative times are ignored" );
}

void TestLearnDecay( void )
{
	Store s;
	s.SetHalfLife( 100.0f );
	for( int i = 0; i < 8; i++ )
		s.AddTry( K( 1 ), true, 1.0f, 3 );
	float w = 0, wOk = 0;
	int reps = 0;
	s.Advance( 100.0 );
	Check( s.LinkRecord( K( 1 ), w, wOk, reps ) && Near( w, 4.0f, 0.01f ), "P15ci.5d learn decay: the weight halves after one half-life of play" );
	s.Advance( 100.0 );
	s.LinkRecord( K( 1 ), w, wOk, reps );
	Check( Near( w, 2.0f, 0.01f ), "P15ci.5d learn decay: and again" );
	s.Advance( -50.0 );
	s.Advance( NAN );
	s.Advance( INFINITY );
	s.LinkRecord( K( 1 ), w, wOk, reps );
	Check( Near( w, 2.0f, 0.01f ) && Near( (float)s.Now(), 200.0f, 0.01f ), "P15ci.5d learn decay: a negative, NaN or infinite time step is ignored" );
	s.Advance( 100.0 * 12.0 );
	std::vector<uint8_t> bytes = s.Serialize( "m", 1, 2 );
	Store back;
	const char *why = nullptr;
	Check( back.Parse( bytes.data(), bytes.size(), "m", 1, 2, &why ) && back.LinkCount() == 0, "P15ci.5d learn decay: a record under 0.05 is forgotten (left out of the file)" );
	Store d;
	d.SetHalfLife( 100.0f );
	d.AddTrip( TK( 10 ), TripResult::Arrived, 1000.0f );
	d.Advance( 100.0 );
	TripRecView v;
	Check( d.Trip( TK( 10 ), v ) && Near( v.w, 0.5f, 0.01f ) && Near( v.meanRunU, 1000.0f, 0.1f ), "P15ci.5d learn decay: a trip record fades too, its mean stays" );
	Store walk;
	walk.SetHalfLife( 100.0f );
	for( int i = 0; i < 10; i++ )
		walk.AddWalk( 30.0f, 20.0f );
	const float f1 = walk.WalkFactor();
	walk.Advance( 1000.0 );
	Check( f1 > 1.3f && f1 < 1.5f && walk.WalkFactor() < 1.1f, "P15ci.5d learn decay: the walking factor is 1 with no record, about the observed ratio with many, and fades back" );
	Store w2;
	w2.AddWalk( 1000.0f, 1.0f );
	w2.AddWalk( NAN, 1.0f );
	w2.AddWalk( 1.0f, 0.0f );
	Check( w2.WalkFactor() < 1.6f, "P15ci.5d learn decay: a wild ratio is clamped to 3, NaN and zero ignored" );
	Store w3;
	for( int i = 0; i < 40; i++ )
		w3.AddWalk( 1.0f, 100.0f );
	Check( Near( w3.WalkFactor(), kWalkFactorMin, 0.001f ), "P15ci.5d learn decay: the walking factor never goes below 0.8" );
	Store w4;
	for( int i = 0; i < 40; i++ )
		w4.AddWalk( 300.0f, 100.0f );
	Check( Near( w4.WalkFactor(), kWalkFactorMax, 0.001f ), "P15ci.5d learn decay: nor above 1.5" );
}

void TestLearnFile( void )
{
	Store s;
	for( int i = 0; i < 5; i++ )
	{
		s.AddTry( K( i ), i != 2, 0.4f + 0.1f * i, 3 + i );
		s.AddLink( K( i ), 3.0f + i );
	}
	s.AddTrip( TK( 10 ), TripResult::Arrived, 1500.0f );
	s.AddTrip( TK( 10 ), TripResult::Arrived, 1700.0f );
	s.AddTrip( TK( 10 ), TripResult::Infected, 0.0f );
	s.AddTrip( TK( 11, Phase::Live ), TripResult::GaveUp, 0.0f );
	s.AddWalk( 24.0f, 20.0f );
	s.Advance( 321.0 );
	const uint64_t H = 0x1122334455667788ull;
	const std::vector<uint8_t> a = s.Serialize( "cs_italy_cz", 4096u, H ), b = s.Serialize( "cs_italy_cz", 4096u, H );
	Check( a == b && a.size() == Store::kHeaderBytes + 5 * Store::kLinkBytes + 2 * Store::kTripBytes + Store::kWalkBytes + Store::kChecksumBytes, "P15ci.5d learn file: the same bytes twice, the size is the counts' size" );
	Store r;
	const char *why = nullptr;
	const bool parsed = r.Parse( a.data(), a.size(), "cs_italy_cz", 4096u, H, &why );
	Check( parsed && r.LinkCount() == 5 && r.TripCount() == 2 && Near( (float)r.Now(), 321.0f, 0.01f ), "P15ci.5d learn file: a round trip keeps the counts and the play clock" );
	TripRecView v1, v2;
	s.Trip( TK( 10 ), v1 );
	r.Trip( TK( 10 ), v2 );
	Check( Near( v1.w, v2.w, 0.001f ) && Near( v1.wOk, v2.wOk, 0.001f ) && Near( v1.meanRunU, v2.meanRunU, 0.01f ) && Near( v1.sdRunU, v2.sdRunU, 0.01f ) && Near( s.Link( K( 2 )).pTry, r.Link( K( 2 )).pTry, 0.001f ) && Near( s.WalkFactor(), r.WalkFactor(), 0.001f ), "P15ci.5d learn file: the records read back the same" );
	Check( r.Serialize( "cs_italy_cz", 4096u, H ) == a, "P15ci.5d learn file: write, read, write is the same file" );
	Store t;
	Check( !t.Parse( a.data(), a.size(), "de_dust2_cz", 4096u, H, &why ) && !strcmp( why, "mapname" ), "P15ci.5d learn file: a foreign map name is discarded" );
	Check( !t.Parse( a.data(), a.size(), "cs_italy_cz", 4097u, H, &why ) && !strcmp( why, "bspsize" ), "P15ci.5d learn file: another BSP size is discarded" );
	Check( !t.Parse( a.data(), a.size(), "cs_italy_cz", 4096u, H + 1, &why ) && !strcmp( why, "bsphash" ), "P15ci.5d learn file: another BSP hash is discarded" );
	std::vector<uint8_t> m = a;
	m[8] = 2;
	Check( !t.Parse( m.data(), m.size(), "cs_italy_cz", 4096u, H, &why ) && ( !strcmp( why, "fileversion" ) || !strcmp( why, "checksum" )), "P15ci.5d learn file: another file version is discarded" );
	m = a;
	m[12] = 2;
	Check( !t.Parse( m.data(), m.size(), "cs_italy_cz", 4096u, H, &why ) && ( !strcmp( why, "model" ) || !strcmp( why, "checksum" )), "P15ci.5d learn file: an older learning model is discarded" );
	m = a;
	m[0] = 'X';
	Check( !t.Parse( m.data(), m.size(), "cs_italy_cz", 4096u, H, &why ) && !strcmp( why, "magic" ), "P15ci.5d learn file: a bad magic is discarded" );
	m = a;
	m[Store::kHeaderBytes - 12] = 0xff;
	m[Store::kHeaderBytes - 11] = 0xff;
	m[Store::kHeaderBytes - 10] = 0xff;
	m[Store::kHeaderBytes - 9] = 0x7f;		// the link count
	Check( !t.Parse( m.data(), m.size(), "cs_italy_cz", 4096u, H, &why ) && !strcmp( why, "counts" ), "P15ci.5d learn file: a count over the caps is refused before anything is allocated" );
	bool allRefused = true;
	for( size_t n = 0; n < a.size(); n++ )
		allRefused = allRefused && !t.Parse( a.data(), n, "cs_italy_cz", 4096u, H, &why );
	Check( allRefused, "P15ci.5d learn file: every truncation is refused" );
	size_t flips = 0, refused = 0;
	for( size_t i = 0; i < a.size(); i++ )
		for( int bit = 0; bit < 8; bit++ )
		{
			m = a;
			m[i] ^= (uint8_t)( 1 << bit );
			flips++;
			Store u;
			if( !u.Parse( m.data(), m.size(), "cs_italy_cz", 4096u, H, &why ))
				refused++;
		}
	Check( flips == refused, "P15ci.5d learn file: every single-bit flip is refused" );
	m = a;
	m.push_back( 0 );
	Check( !t.Parse( m.data(), m.size(), "cs_italy_cz", 4096u, H, &why ), "P15ci.5d learn file: a trailing byte is refused" );
	Check( !t.Parse( nullptr, 100, "cs_italy_cz", 4096u, 1ull, &why ) && !t.Parse( a.data(), 0, "cs_italy_cz", 4096u, 1ull, &why ), "P15ci.5d learn file: null or empty data is refused" );
	m = a;
	const size_t at = Store::kHeaderBytes + 12;		// the first link record's first weight
	m[at] = 0; m[at + 1] = 0; m[at + 2] = 0xc0; m[at + 3] = 0x7f;		// a NaN
	const uint64_t sum = Store::Fnv1a64( m.data(), m.size() - Store::kChecksumBytes );
	for( int i = 0; i < 8; i++ )
		m[m.size() - 8 + i] = (uint8_t)( sum >> ( 8 * i ));
	Check( !t.Parse( m.data(), m.size(), "cs_italy_cz", 4096u, H, &why ) && !strcmp( why, "nonfinite" ), "P15ci.5d learn file: a NaN weight under a good checksum is refused" );
	Check( t.LinkCount() == 0 && t.TripCount() == 0, "P15ci.5d learn file: a refused parse leaves the store untouched" );
	Store e;
	const std::vector<uint8_t> eb = e.Serialize( "x", 1, 2 );
	Store e2;
	Check( e2.Parse( eb.data(), eb.size(), "x", 1, 2, &why ) && e2.LinkCount() == 0 && Near( e2.WalkFactor(), 1.0f ), "P15ci.5d learn file: an empty store round-trips" );
}

void TestEstimateTrip( void )
{
	const TripEstimate m = EstimateTrip( 1180.0f, 147.5f, 1.0f, nullptr, 0, Phase::Countdown, nullptr );
	Check( Near( m.T, 10.0f, 0.01f ) && Near( m.T80, 12.0f, 0.01f ) && Near( m.P, 1.0f ) && !m.fromRecord, "P15ci.5d estimate: the route at 80 % of the run speed, T80 = 1.2 x T, no record" );
	LinkEstimate l = { 0.75f, 0.984375f, 2.0f, false };
	const TripEstimate withLink = EstimateTrip( 1180.0f, 147.5f, 1.0f, &l, 1, Phase::Countdown, nullptr );
	Check( Near( withLink.T, 12.0f, 0.01f ) && Near( withLink.P, 0.984375f, 0.001f ), "P15ci.5d estimate: a climb link adds its time and multiplies its chance" );
	const TripEstimate live = EstimateTrip( 1180.0f, 147.5f, 1.0f, nullptr, 0, Phase::Live, nullptr );
	Check( Near( live.P, kLivePriorP ), "P15ci.5d estimate: the live phase starts at 0.8 (the zombies)" );
	const TripEstimate slow = EstimateTrip( 1180.0f, 73.75f, 1.0f, nullptr, 0, Phase::Countdown, nullptr );
	Check( Near( slow.T, 20.0f, 0.01f ), "P15ci.5d estimate: a bot half as fast expects twice the time" );
	const TripEstimate walky = EstimateTrip( 1180.0f, 147.5f, 1.5f, nullptr, 0, Phase::Countdown, nullptr );
	Check( Near( walky.T, 15.0f, 0.01f ), "P15ci.5d estimate: the map's walking factor scales the route time" );
	TripRecView none = { 0.0f, 0.0f, 0.0f, 0.0f };
	Check( !EstimateTrip( 1180.0f, 147.5f, 1.0f, nullptr, 0, Phase::Countdown, &none ).fromRecord, "P15ci.5d estimate: a record of weight 0 is the model" );
	TripRecView rec = { 20.0f, 20.0f, 20.0f * 147.5f, 2.0f * 147.5f };
	const TripEstimate full = EstimateTrip( 1180.0f, 147.5f, 1.0f, nullptr, 0, Phase::Countdown, &rec );
	Check( full.fromRecord && full.T > 18.0f && full.T < 20.0f && full.T80 > full.T && full.P > 0.97f, "P15ci.5d estimate: a heavy record pulls the time toward the record, T80 above T" );
	TripRecView half = { 6.0f, 3.0f, 15.0f * 147.5f, 1.0f * 147.5f };
	const TripEstimate mixed = EstimateTrip( 1180.0f, 147.5f, 1.0f, nullptr, 0, Phase::Countdown, &half );
	Check( mixed.P > 0.55f && mixed.P < 0.7f, "P15ci.5d estimate: half the trips arriving is a chance near 60 %" );
	const TripEstimate sp = EstimateTrip( 1180.0f, 73.75f, 1.0f, nullptr, 0, Phase::Countdown, &rec );
	Check( sp.T > full.T, "P15ci.5d estimate: the record is in run units, a slower bot expects a longer trip" );
	Check( EstimateTrip( NAN, 147.5f, 1.0f, nullptr, 0, Phase::Countdown, nullptr ).T80 > 1e8f && EstimateTrip( 1000.0f, 0.0f, 1.0f, nullptr, 0, Phase::Countdown, nullptr ).T80 > 1e8f && EstimateTrip( -5.0f, 147.5f, 1.0f, nullptr, 0, Phase::Countdown, nullptr ).T80 > 1e8f && EstimateTrip( 1000.0f, 147.5f, 0.0f, nullptr, 0, Phase::Countdown, nullptr ).T80 > 1e8f, "P15ci.5d estimate: NaN, no speed, a negative route or no walking factor is never usable" );
	Store s;
	for( int i = 0; i < 6; i++ )
		s.AddTrip( TK( 1 ), TripResult::Arrived, 1500.0f + 50.0f * i );
	s.AddTrip( TK( 1 ), TripResult::Killed, 0.0f );
	TripRecView got;
	Check( s.Trip( TK( 1 ), got ) && Near( got.w, 7.0f ) && Near( got.wOk, 6.0f ) && Near( got.meanRunU, 1625.0f, 0.5f ) && got.sdRunU > 80.0f && got.sdRunU < 90.0f, "P15ci.5d estimate: the store keeps the arrivals' mean and spread, and counts a kill as a trip that did not arrive" );
	s.AddTrip( TK( 1 ), TripResult::RoundEnd, 0.0f );
	s.AddTrip( TK( 2 ), TripResult::Arrived, NAN );
	Check( s.Trip( TK( 1 ), got ) && Near( got.w, 7.0f ) && !s.Trip( TK( 2 ), got ) && !s.Trip( TK( 3 ), got ), "P15ci.5d estimate: a round end is no record, a NaN arrival is refused, no record is none" );
	Check( !s.Trip( TK( 1, Phase::Live ), got ), "P15ci.5d estimate: the live phase is learned apart from the countdown" );
}

void TestGoUpgradeGiveUp( void )
{
	Check( GoNow( 0.6f, 10.0f, 10.0f ) && !GoNow( 0.59f, 10.0f, 10.0f ) && !GoNow( 0.6f, 10.1f, 10.0f ) && GoNow( 1.0f, 0.0f, 0.0f ), "P15ci.5d GoNow: a chance of 60 % and a time that fits" );
	Check( !GoNow( NAN, 1.0f, 10.0f ) && !GoNow( 1.0f, NAN, 10.0f ) && !GoNow( 1.0f, 1.0f, NAN ), "P15ci.5d GoNow: NaN never" );
	Check( UpgradeLive( 0.6f, 20.0f, 15.0f ) && !UpgradeLive( 0.6f, 20.0f, 14.9f ) && !UpgradeLive( 0.6f, 20.1f, 15.0f ) && !UpgradeLive( 0.59f, 20.0f, 15.0f ), "P15ci.5d UpgradeLive: 15 s of quiet, a trip of at most 20 s, a chance of 60 %" );
	Check( !UpgradeLive( NAN, 1.0f, 20.0f ) && !UpgradeLive( 1.0f, NAN, 20.0f ) && !UpgradeLive( 1.0f, 1.0f, NAN ), "P15ci.5d UpgradeLive: NaN never" );
	Check( !GiveUp( 15.0f, 10.0f, 0 ) && GiveUp( 15.1f, 10.0f, 0 ) && !GiveUp( 1.0f, 10.0f, 2 ) && GiveUp( 1.0f, 10.0f, 3 ), "P15ci.5d GiveUp: after T80 + 5 s, or at the third try of a link" );
	Check( !GiveUp( NAN, 10.0f, 0 ) && !GiveUp( 100.0f, NAN, 0 ) && GiveUp( NAN, NAN, 3 ), "P15ci.5d GiveUp: NaN times never give up (the tries still do)" );
	const Key3 c = StartCell( 600.0f, -1.0f, 10.0f );
	Check( c.x == 1 && c.y == -1 && c.z == 0 && StartCell( 511.9f, 0, 0 ).x == 0 && StartCell( NAN, 0, 0 ).x == 0, "P15ci.5d StartCell: the 512 u cell, negative below zero, NaN is cell 0" );
}

void TestNearestHighAssignment( void )
{
	using namespace tf_bot;
	const GroupPos cand[3] = { { 0, 0, 0 }, { 1000, 0, 0 }, { 2000, 0, 0 } };
	const float score[3] = { 14.0f, 8.0f, 6.0f };
	const float av[4] = { 25.0f, 25.0f, 25.0f, 25.0f };
	const float cost[12] = { 20.0f, 8.0f, 5.0f, 20.0f, 9.0f, 6.0f, 20.0f, 7.0f, 5.5f, 20.0f, 30.0f, 26.0f };
	int spot[4] = { -1, -1, -1, -1 };
	int n = AssignNearestHighSpots( cost, 4, 3, cand, score, av, 4, 6.0f * kUnitsPerMeter, nullptr, 0, spot );
	Check( n == 4 && spot[0] == 2 && spot[1] == 2 && spot[2] == 2 && spot[3] == 0, "P15ci.5d nearest assignment: the nearest spot first even when a better one is reachable (pass B)" );
	int s2[4] = { -1, -1, -1, -1 };
	n = AssignNearestHighSpots( cost, 4, 3, cand, score, av, 2, 6.0f * kUnitsPerMeter, nullptr, 0, s2 );
	Check( s2[0] == 2 && s2[2] == 2 && s2[1] == 1 && s2[3] == 0 && n == 4, "P15ci.5d nearest assignment: at most maxPerSpot, the cheapest bots first, then the next nearest spot" );
	const GroupPos close[3] = { { 0, 0, 0 }, { 1000, 0, 0 }, { 1100, 0, 0 } };
	int s3[4] = { -1, -1, -1, -1 };
	n = AssignNearestHighSpots( cost, 4, 3, close, score, av, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s3 );
	Check( s3[0] == 2 && s3[3] == 0, "P15ci.5d nearest assignment: a spot within the separation of the one given is not used" );
	int s4[4] = { -1, -1, -1, -1 };
	const GroupPos taken[1] = { { 2000, 100, 0 } };
	n = AssignNearestHighSpots( cost, 4, 3, cand, score, av, 4, 6.0f * kUnitsPerMeter, taken, 1, s4 );
	Check( s4[0] != 2 && s4[1] != 2 && s4[2] != 2, "P15ci.5d nearest assignment: a taken spot keeps its separation" );
	const float tight[4] = { 4.0f, 4.0f, 4.0f, 4.0f };
	int s5[4] = { -1, -1, -1, -1 };
	n = AssignNearestHighSpots( cost, 4, 3, cand, score, tight, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s5 );
	Check( n == 0 && s5[0] == -1 && s5[3] == -1, "P15ci.5d nearest assignment: a pair over the time available is left -1" );
	const float tie[6] = { 5.0f, 5.0f, 99.0f, 99.0f, 99.0f, 99.0f };
	const GroupPos two[2] = { { 0, 0, 0 }, { 1000, 0, 0 } };
	const float sc2[2] = { 3.0f, 9.0f };
	const float av1[3] = { 9.0f, 9.0f, 9.0f };
	int s6[3] = { -1, -1, -1 };
	n = AssignNearestHighSpots( tie, 3, 2, two, sc2, av1, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s6 );
	Check( s6[0] == 1 && n == 1, "P15ci.5d nearest assignment: equal times are broken by the spot's score" );
	int s7[4] = { -1, 0, -1, -1 };
	n = AssignNearestHighSpots( cost, 4, 3, cand, score, av, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s7 );
	Check( s7[1] == 0 && s7[0] == 2, "P15ci.5d nearest assignment: an earlier assignment is kept and its spot not offered again" );
	int s8[4] = { -1, -1, -1, -1 };
	Check( AssignNearestHighSpots( nullptr, 4, 3, cand, score, av, 4, 100.0f, nullptr, 0, s8 ) == 0 && AssignNearestHighSpots( cost, 0, 3, cand, score, av, 4, 100.0f, nullptr, 0, s8 ) == 0 && AssignNearestHighSpots( cost, 4, 0, cand, score, av, 4, 100.0f, nullptr, 0, s8 ) == 0 && AssignNearestHighSpots( cost, 4, 3, cand, score, av, 0, 100.0f, nullptr, 0, s8 ) == 0 && AssignNearestHighSpots( cost, 4, 3, cand, score, av, 4, 100.0f, nullptr, 0, nullptr ) == 0, "P15ci.5d nearest assignment: null or zero inputs return 0" );
	const float nanScore[3] = { NAN, -1.0f, 3.0f };
	int s9[4] = { -1, -1, -1, -1 };
	n = AssignNearestHighSpots( cost, 4, 3, cand, nanScore, av, 4, 100.0f, nullptr, 0, s9 );
	Check( s9[0] == 2 && s9[3] == -1, "P15ci.5d nearest assignment: a NaN or negative score is never used" );
}

void RunAll( void )
{
	g_passed = g_failed = 0;
	TestSimulateJump();
	TestPlanClimb();
	TestTakeoffWindow();
	TestClassifyTry();
	TestLearnLinkEstimate();
	TestLearnDecay();
	TestLearnFile();
	TestEstimateTrip();
	TestGoUpgradeGiveUp();
	TestNearestHighAssignment();
}
}

#ifdef TF_CLIMB_STANDALONE
int main( void )
{
	RunAll();
	printf( "tf_climb_selftest: %d passed, %d failed\n", g_passed, g_failed );
	return g_failed ? 1 : 0;
}
#else
void TF_Climb_SelfTest( int &passed, int &failed )
{
	RunAll();
	passed = g_passed;
	failed = g_failed;
}

namespace
{
void ClimbSelfTest_f( void )
{
	int p, f;
	TF_Climb_SelfTest( p, f );
	gEngfuncs.Con_Printf( "tf_climb_selftest: %d passed, %d failed\n", p, f );
}
}

void TF_Climb_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_climb_selftest", ClimbSelfTest_f );
}
#endif

#endif
