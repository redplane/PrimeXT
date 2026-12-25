/*
tf_nav_climb.cpp - Tactical Force P15ci.5d: the climb plan of a tight jump link (see tf_nav_climb.h)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_climb.h"
#include <math.h>

namespace tf_nav
{
namespace
{
bool Finite( float v ) { return v == v && v - v == 0.0f; }
bool FiniteVec( const Vec3 &v ) { return Finite( v.x ) && Finite( v.y ) && Finite( v.z ); }
}

JumpResult SimulateJump( const IJumpWorld &w, const Vec3 &takeoffFeet, const Vec3 &dir, float speedU, bool crouch, float gravity, int maxFrames, Vec3 *trail, int trailMax )
{
	JumpResult r = { false, takeoffFeet, 0, false };
	if( maxFrames <= 0 || !FiniteVec( takeoffFeet ) || !FiniteVec( dir ) || !Finite( speedU ) || speedU < 0.0f || !Finite( gravity ) || gravity <= 0.0f )
		return r;
	const float len = sqrtf( dir.x * dir.x + dir.y * dir.y );
	if( len < 1e-4f )
		return r;
	const float dt = 1.0f / 60.0f;
	Vec3 o = MakeVec3( takeoffFeet.x, takeoffFeet.y, takeoffFeet.z + kHullHalfU );
	Vec3 v = MakeVec3( dir.x / len * speedU, dir.y / len * speedU, kJumpSpeedU );
	bool duck = false;
	for( int f = 0; f < maxFrames; f++ )
	{
		r.frames = f + 1;
		if( crouch )
			duck = true;		// the duck in the air: the hull gets shorter around the same origin, the feet rise
		v.z -= 0.5f * gravity * dt;
		// pmove's PM_FlyMove: up to four bumps, the velocity clipped along every plane hit (a crease of two planes is slid along their line)
		float left = dt;
		Vec3 planes[5];
		int nPlanes = 0;
		const Vec3 original = v;
		for( int bump = 0; bump < 4 && left > 0.0f; bump++ )
		{
			if( v.x == 0.0f && v.y == 0.0f && v.z == 0.0f )
				break;
			const Vec3 end = MakeVec3( o.x + v.x * left, o.y + v.y * left, o.z + v.z * left );
			const JumpHit h = w.Trace( duck, o, end );
			if( h.startSolid )
			{
				v = MakeVec3( 0.0f, 0.0f, 0.0f );		// inside the world: stuck
				break;
			}
			if( h.fraction > 0.0f )
				o = MakeVec3( o.x + ( end.x - o.x ) * h.fraction, o.y + ( end.y - o.y ) * h.fraction, o.z + ( end.z - o.z ) * h.fraction );
			if( h.fraction >= 1.0f )
				break;
			left *= 1.0f - h.fraction;
			r.hitFace = r.hitFace || h.normal.z < kGroundNormalZ;
			if( h.normal.z >= kGroundNormalZ && v.z <= 0.0f )
			{
				r.landed = true;
				r.landFeet = MakeVec3( o.x, o.y, o.z - ( duck ? kHullHalfU - kDuckLiftU : kHullHalfU ));
				if( trail && f < trailMax )
					trail[f] = o;
				return r;
			}
			if( nPlanes < 5 )
				planes[nPlanes++] = h.normal;
			// nudge off the plane, clip the velocity along the planes met so far
			o = MakeVec3( o.x + h.normal.x * 0.03125f, o.y + h.normal.y * 0.03125f, o.z + h.normal.z * 0.03125f );
			int i = 0;
			for( ; i < nPlanes; i++ )
			{
				const float back = original.x * planes[i].x + original.y * planes[i].y + original.z * planes[i].z;
				Vec3 c = MakeVec3( original.x - planes[i].x * back, original.y - planes[i].y * back, original.z - planes[i].z * back );
				int j = 0;
				for( ; j < nPlanes; j++ )
					if( j != i && c.x * planes[j].x + c.y * planes[j].y + c.z * planes[j].z < -0.001f )
						break;
				if( j == nPlanes )
				{
					v = c;
					break;
				}
			}
			if( i == nPlanes )
			{
				if( nPlanes == 2 )
				{
					// a crease: along the line of the two planes
					Vec3 d = MakeVec3( planes[0].y * planes[1].z - planes[0].z * planes[1].y, planes[0].z * planes[1].x - planes[0].x * planes[1].z, planes[0].x * planes[1].y - planes[0].y * planes[1].x );
					const float dl = original.x * d.x + original.y * d.y + original.z * d.z;
					v = MakeVec3( d.x * dl, d.y * dl, d.z * dl );
				}
				else
				{
					v = MakeVec3( 0.0f, 0.0f, 0.0f );
					break;
				}
			}
			if( v.x * original.x + v.y * original.y + v.z * original.z <= 0.0f )
			{
				v = MakeVec3( 0.0f, 0.0f, 0.0f );		// turned back against the first direction: stopped
				break;
			}
		}
		v.z -= 0.5f * gravity * dt;
		if( trail && f < trailMax )
			trail[f] = o;
		if( o.z < takeoffFeet.z - 160.0f )
			return r;
	}
	return r;
}

bool TightLink( float riseU, bool jumpLink )
{
	return jumpLink && Finite( riseU ) && riseU > kTightRiseU;
}

Vec3 PlanPoint( const ClimbPlan &p, float alongU )
{
	return MakeVec3( p.lineFar.x - p.dir.x * alongU, p.lineFar.y - p.dir.y * alongU, p.lineFar.z );
}

float PlanAlong( const ClimbPlan &p, const Vec3 &pos )
{
	return ( p.lineFar.x - pos.x ) * p.dir.x + ( p.lineFar.y - pos.y ) * p.dir.y;
}

float PlanLateral( const ClimbPlan &p, const Vec3 &pos )
{
	return ( pos.x - p.lineFar.x ) * p.perp.x + ( pos.y - p.lineFar.y ) * p.perp.y;
}

void PlanBuilder::Begin( const IJumpWorld *w, const Vec3 &fromFloor, const Vec3 &toFloor, bool crouch, float gravity, float maxSpeed )
{
	m_w = w;
	m_from = fromFloor;
	m_to = toFloor;
	m_crouch = crouch;
	m_gravity = gravity;
	m_maxSpeed = maxSpeed;
	m_step = 0;
	m_flights = 0;
	m_bestWidth = 0.0f;
	m_ownWidth = 0.0f;
	m_best = ClimbPlan();
	m_best.valid = false;
	m_ok = w && FiniteVec( fromFloor ) && FiniteVec( toFloor ) && Finite( gravity ) && gravity > 0.0f && Finite( maxSpeed ) && maxSpeed > 0.0f;
	if( !m_ok )
		return;
	float dx = toFloor.x - fromFloor.x, dy = toFloor.y - fromFloor.y;
	const float len = sqrtf( dx * dx + dy * dy );
	if( len < 1.0f )
	{
		m_ok = false;
		return;
	}
	m_dir = MakeVec3( dx / len, dy / len, 0.0f );
	m_perp = MakeVec3( -m_dir.y, m_dir.x, 0.0f );
}

bool PlanBuilder::Step( void )
{
	if( Done())
		return true;
	// the offsets in the order 0, -4, +4, -8, +8 ...: the first of equal windows is the one nearest the link's own line
	const int k = m_step++;
	const float off = k == 0 ? 0.0f : ( ( k + 1 ) / 2 ) * kPlanLateralStepU * ( ( k & 1 ) ? -1.0f : 1.0f );
	float speeds[3];
	int nSp = 0;
	for( int s = 0; s < 3; s++ )
		if( kPlanSpeeds[s] <= m_maxSpeed )
			speeds[nSp++] = kPlanSpeeds[s];
	if( nSp == 0 )
		speeds[nSp++] = m_maxSpeed;
	constexpr int nAlong = (int)( kPlanAlongMaxU / kPlanAlongStepU ) + 1;
	constexpr int nRunUp = (int)( kRunUpU / kPlanAlongStepU );
	// the run-up: the hull must be able to stand and walk along the line (a prop or a corner in the way ends the run-up there), the ground within a step below
	bool walk[nAlong + nRunUp + 1];
	for( int a = 0; a <= nAlong + nRunUp; a++ )
	{
		const float aU = (float)a * kPlanAlongStepU;
		const Vec3 o = MakeVec3( m_to.x + m_perp.x * off - m_dir.x * aU, m_to.y + m_perp.y * off - m_dir.y * aU, m_from.z + kHullHalfU + 0.5f );
		walk[a] = !m_w->Solid( false, o ) && m_w->Solid( false, MakeVec3( o.x, o.y, o.z - kStandOffset / 2.0f - 2.0f ));
	}
	for( int s = 0; s < nSp; s++ )
	{
		int runStart = -1;
		for( int a = 0; a <= nAlong; a++ )
		{
			bool ok = false;
			float aU = (float)a * kPlanAlongStepU;
			if( a < nAlong )
			{
				const Vec3 feet = MakeVec3( m_to.x + m_perp.x * off - m_dir.x * aU, m_to.y + m_perp.y * off - m_dir.y * aU, m_from.z );
				const Vec3 o = MakeVec3( feet.x, feet.y, feet.z + kHullHalfU + 0.5f );
				bool runUpClear = true;
				for( int j = a; j <= a + nRunUp && runUpClear; j++ )
					runUpClear = walk[j];
				if( runUpClear && !m_w->Solid( false, o ) && m_w->Solid( false, MakeVec3( o.x, o.y, o.z - 2.0f )))
				{
					m_flights++;
					const JumpResult jr = SimulateJump( *m_w, MakeVec3( feet.x, feet.y, feet.z + 0.5f ), m_dir, speeds[s], m_crouch, m_gravity, 60 );
					ok = jr.landed && fabsf( jr.landFeet.z - m_to.z ) <= kLandTolZ && Dist2( jr.landFeet, m_to ) <= kLandTolXY;
				}
			}
			if( ok && runStart < 0 )
				runStart = a;
			if( !ok && runStart >= 0 )
			{
				const int runEnd = a - 1;
				const float width = (float)( runEnd - runStart ) * kPlanAlongStepU;
				if( k == 0 && width > m_ownWidth )
					m_ownWidth = width;
				if( width >= kMinWindowU && width > m_bestWidth )
				{
					m_bestWidth = width;
					m_best.valid = true;
					m_best.lineFar = MakeVec3( m_to.x + m_perp.x * off, m_to.y + m_perp.y * off, m_from.z );
					m_best.dir = m_dir;
					m_best.perp = m_perp;
					m_best.offsetU = off;
					m_best.speedU = speeds[s];
					m_best.nearU = (float)runStart * kPlanAlongStepU;
					m_best.farU = (float)runEnd * kPlanAlongStepU;
					m_best.crouch = m_crouch;
				}
				runStart = -1;
			}
		}
	}
	m_best.ownLineU = m_ownWidth;
	return Done();
}

bool PlanNeeded( const ClimbPlan &p )
{
	return p.valid && p.crouch && p.ownLineU < kOwnLineOkU;
}

ClimbPlan PlanClimb( const IJumpWorld &w, const Vec3 &fromFloor, const Vec3 &toFloor, bool crouch, float gravity, float maxSpeed )
{
	PlanBuilder b;
	b.Begin( &w, fromFloor, toFloor, crouch, gravity, maxSpeed );
	while( !b.Step())
		;
	return b.Result();
}

bool TakeoffInWindow( const ClimbPlan &p, float alongU, float lateralU, float speedU )
{
	if( !p.valid || !Finite( alongU ) || !Finite( lateralU ) || !Finite( speedU ))
		return false;
	return alongU >= p.nearU && alongU <= p.farU && fabsf( lateralU ) <= kTakeoffLateralTolU && fabsf( speedU - p.speedU ) <= kTakeoffSpeedTol * p.speedU;
}

TryResult ClassifyTry( float feetZ, float nearFloorZ, float farFloorZ, float acrossToFarU, bool onGround, bool tookOff )
{
	if( !tookOff )
		return TryResult::Overrun;
	if( Finite( feetZ ) && Finite( farFloorZ ) && Finite( acrossToFarU ) && onGround && fabsf( feetZ - farFloorZ ) <= kLandTolZ && acrossToFarU <= kLandTolXY )
		return TryResult::Landed;
	if( Finite( feetZ ) && Finite( nearFloorZ ) && Finite( farFloorZ ) && feetZ > nearFloorZ + kDuckLiftU && feetZ < farFloorZ - kLandTolZ )
		return TryResult::Wedge;
	return TryResult::Short;
}

const char *TryResultName( TryResult r )
{
	switch( r )
	{
	case TryResult::Landed: return "landed";
	case TryResult::Short: return "short";
	case TryResult::Wedge: return "wedge";
	case TryResult::Overrun: return "overrun";
	}
	return "?";
}
}
