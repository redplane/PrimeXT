/*
tf_bot_climb_run.cpp - Tactical Force P15ci.5d: the careful climber's take-off from the planned run-up (CTfBot::ClimbStep)
A careful climber (a zombie bot, or a human bot of a Zombie match) on a tight jump link whose climb plan is valid (tf_nav_climb_server.h) does not jump from wherever the link
starts: it queues for the link (one climber at a time), walks to the run-up point, turns to the plan line, runs up on it at the plan speed and jumps inside the take-off window.
A try that fails (landed short, wedged on the barrel's bevel, ran past the window) is learned and tried again from the run-up point, up to kClimbTries per link and trip.
See TACTICAL_FORCE.md "Bots in a Zombie match: the climb plan (P15ci.5d)".
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "tf_zombie_server.h"
#include "weapons/tf_speed.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_climb_server.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_climb.h"
#include "bot/tf_bot_steer.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr float kClaimRadiusU = tf_nav::kQueueBackU + 24.0f;		// within this of the run-up point a bot asks for the link (and stands still while it waits)
constexpr float kLaneBlockU = 36.0f, kLandBlockU = 56.0f, kLaneHalfU = 44.0f, kByFollowerClaimS = 8.0f, kSideSpeedMaxU = 10.0f, kWaitFarU = 110.0f, kWaitRunUpU = 56.0f;
constexpr float kClearFarS = 6.0f, kAfterLandingS = 5.0f;
constexpr float kTakeoffMidFrac = 0.6f;		// P15cp.3: a zombie bot takes off in the nearer 60 % of the window (at the far edge the crouch-jump wedged on the barrel bevel)
constexpr float kSettleSpeedU = 20.0f, kSettleLateralU = 3.0f, kCreepSpeedU = 40.0f;		// P15cp.3: the run-up starts from a stand on the line (the approach's own momentum threw the run 10 to 20 u off it)
constexpr float kAtRunUpU = 10.0f, kAlignYawDeg = 10.0f, kAirMaxS = 2.0f, kBackS = 0.8f, kAvoidLinkS = 60.0f, kResetTriesS = 60.0f;
Vector V3( const tf_nav::Vec3 &v ) { return Vector( v.x, v.y, v.z ); }
float YawOf( float dx, float dy ) { return atan2f( dy, dx ) * kRad2Deg; }
}

// ---- P15cp.3: a zombie bot's failed jump link is tried again soon ----
bool CTfBot::ZombieJumpLink( int from, int to ) const
{
	if( !m_za.on || tf_bot_climb::P3Legacy())
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !g.Valid( from ))
		return false;
	const tf_nav::Node &n = g.At( from );
	for( int s = 0; s < n.linkCount; s++ )
		if( n.links[s].to == to )
			return ( n.links[s].flags & ( tf_nav::kLinkJump | tf_nav::kLinkDouble | tf_nav::kLinkCrouchJump )) != 0;
	return false;
}

float CTfBot::ZombieAvoidS( int from, int to, float todayS )
{
	if( !ZombieJumpLink( from, to ))
		return todayS;
	const float now = gpGlobals->time;
	m_zLinkFail[m_zLinkFailNext] = { from, to, now };
	m_zLinkFailNext = ( m_zLinkFailNext + 1 ) % 8;
	int fails = 0;
	for( int i = 0; i < 8; i++ )
		if( m_zLinkFail[i].from == from && m_zLinkFail[i].to == to && now - m_zLinkFail[i].at <= tf_bot_climb::kZombieClimbFailWindowS )
			fails++;
	const float s = tf_bot_climb::ZombieLinkAvoidS( true, fails, todayS );
	ALERT( at_console, "TFCLIMB retry bot=%d from=%d to=%d fails=%d avoid=%.0fs was=%.0fs\n", m_index, from, to, fails, s, todayS < 1.0e8f ? todayS : -1.0f );
	return s;
}

void CTfBot::ClimbEnd( CBasePlayer *pl, bool keepTries )
{
	if( m_climb.from >= 0 && m_climb.claimed )
		tf_nav_climb::Release( m_climb.from, m_climb.to, pl ? pl->entindex() : m_index, gpGlobals->time );
	const int tf = m_climb.triesFrom, tt = m_climb.triesTo, tries = m_climb.tries;
	const float ta = m_climb.triesAt;
	m_climb = ClimbRun();
	if( keepTries )
	{
		m_climb.triesFrom = tf;
		m_climb.triesTo = tt;
		m_climb.tries = tries;
		m_climb.triesAt = ta;
	}
}

void CTfBot::ClimbMove( CBasePlayer *pl, const Vector &target, float speed, float lookYaw, bool back, unsigned short buttons, float dt )
{
	( void )back;
	ClimbMoveImpl( pl, target, speed, lookYaw, buttons, dt );
}

void CTfBot::ClimbMoveImpl( CBasePlayer *pl, const Vector &target, float speed, float lookYaw, unsigned short buttons, float dt )
{
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const float dx = target.x - feet.x, dy = target.y - feet.y;
	float moveYaw = YawOf( dx, dy );
	if( dx * dx + dy * dy < 1.0f )
		moveYaw = lookYaw;
	m_viewYaw = TurnToward( m_viewYaw, lookYaw, RowFor( m_difficulty ).turnRate * 1.5f, dt );
	m_viewPitch = TurnToward( m_viewPitch, 0.0f, RowFor( m_difficulty ).turnRate, dt );
	float fwd = 0.0f, side = 0.0f;
	if( speed > 0.0f )
		MoveFromDirection( m_viewYaw, moveYaw, speed, fwd, side );		// a target behind the bot is a backward step: the view stays on the line
	m_capFree = true;
	Send( pl, fwd, side, 0.0f, buttons, dt );
}

bool CTfBot::ClimbStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( m_climbHoldFrom >= 0 )
	{
		// after a landing the link stays shut for the next climber until this bot has left the farFl floor (it would land on the bot): up in the air of the next link, 80 u away, or 6 s
		const tf_nav::Graph &hg = tf_nav_world::Graph();
		const Vector hfeet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
		const tf_nav::Vec3 farFl = hg.Valid( m_climbHoldTo ) ? hg.At( m_climbHoldTo ).floor : tf_nav::MakeVec3( 0, 0, 0 );
		if( !hg.Valid( m_climbHoldTo ) || hfeet.z > farFl.z + 24.0f || tf_nav::Dist2( tf_nav_world::FromVector( hfeet ), farFl ) > 80.0f || now > m_climbHoldUntil || !pl->IsAlive())
		{
			tf_nav_climb::Release( m_climbHoldFrom, m_climbHoldTo, pl->entindex(), now, 0.5f );
			m_climbHoldFrom = -1;
		}
		else
			tf_nav_climb::Claim( m_climbHoldFrom, m_climbHoldTo, pl->entindex(), now );
	}
	if( !ClimbCareful() || !tf_nav_climb::PlanOn() || !m_follower.Active() || ( !FBitSet( pl->pev->flags, FL_ONGROUND ) && m_climb.state == 0 ))
	{
		if( m_climb.state != 0 )
			ClimbEnd( pl, true );
		return false;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const bool onGround = FBitSet( pl->pev->flags, FL_ONGROUND ) != 0;
	int win[4];
	const int nWin = m_follower.RemainingWindow( win, 4 );
	int from = -1, to = -1;
	const tf_nav::ClimbPlan *plan = nullptr;
	if( m_climb.state != 0 )
	{
		from = m_climb.from;
		to = m_climb.to;
		bool inPath = false;
		for( int i = 0; i < nWin; i++ )
			inPath = inPath || win[i] == to;
		plan = tf_nav_climb::Plan( from, to );
		if( !inPath || !plan )
		{
			ClimbEnd( pl, true );		// the path changed under it (a re-plan, a new goal)
			return false;
		}
	}
	else
	{
		int cf[2], ct[2], nc = 0;
		int pf = -1, pt = -1;
		if( m_follower.CurrentLink( pf, pt ))
		{
			cf[nc] = pf;
			ct[nc++] = pt;
		}
		if( nWin >= 2 )
		{
			cf[nc] = win[0];
			ct[nc++] = win[1];
		}
		for( int c = 0; c < nc && !plan; c++ )
		{
			const tf_nav::ClimbPlan *p = tf_nav_climb::Plan( cf[c], ct[c] );
			if( !p || !tf_nav::PlanNeeded( *p ) || m_blacklist.Blocked( cf[c], ct[c], now ))
				continue;
			const tf_nav::Vec3 R = tf_nav::PlanPoint( *p, p->farU + tf_nav::kRunUpU );
			const float dR = tf_nav::Dist2( tf_nav_world::FromVector( feet ), R );
			// a bot that has just landed from a link of its own climb (the moulding after the barrel: a 28 u link whose window is behind it) is left to the follower, as before
			if( dR <= tf_nav::kClimbEngageU && fabsf( feet.z - g.At( cf[c] ).floor.z ) <= 32.0f && now - m_climbLandedAt > kAfterLandingS )
			{
				plan = p;
				from = cf[c];
				to = ct[c];
			}
		}
		if( !plan )
			return false;
		const int tf = m_climb.triesFrom, tt = m_climb.triesTo, tries = m_climb.tries;
		const float ta = m_climb.triesAt;
		m_climb = ClimbRun();
		m_climb.triesFrom = tf;
		m_climb.triesTo = tt;
		m_climb.tries = tries;
		m_climb.triesAt = ta;
		if( tf != from || tt != to || now - ta > kResetTriesS )
		{
			m_climb.tries = 0;
			m_climb.triesFrom = from;
			m_climb.triesTo = to;
		}
		m_climb.from = from;
		m_climb.to = to;
		m_climb.state = 1;
		m_climb.startedAt = m_climb.stateAt = now;
		m_climb.lastAt = now;
	}
	// time bookkeeping: the time spent in the executor outside the queue counts against kClimbLinkMaxS
	float step = now - m_climb.lastAt;
	if( step < 0.0f || step > 0.25f )
		step = 0.0f;
	m_climb.lastAt = now;
	if( !m_climb.queued )
	{
		m_climb.activeS += step;
		if( m_zTrip.active )
			m_zTrip.climbS += step;
	}
	const tf_nav::Vec3 nearF = g.At( from ).floor, farF = g.At( to ).floor;
	const float maxSpeed = pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed;
	tf_nav::ClimbPlan ep = *plan;
	if( ep.speedU > maxSpeed )
		ep.speedU = maxSpeed;
	const tf_nav::Vec3 fv = tf_nav_world::FromVector( feet );
	const float along = tf_nav::PlanAlong( ep, fv ), lateral = tf_nav::PlanLateral( ep, fv );
	const float speedAlong = pl->pev->velocity.x * ep.dir.x + pl->pev->velocity.y * ep.dir.y;
	const float dirYaw = YawOf( ep.dir.x, ep.dir.y );
	const tf_nav::Vec3 R3 = tf_nav::PlanPoint( ep, ep.farU + tf_nav::kRunUpU );
	const Vector R = V3( R3 );
	const float dR = ( Vector( R.x, R.y, 0.0f ) - Vector( feet.x, feet.y, 0.0f )).Length();
	const int ent = pl->entindex();
	const tf_bot_learn::LinkKey lk = tf_nav_climb::KeyOf( from, to );
	const float acrossFar = tf_nav::Dist2( fv, farF );

	// landed on the far floor by any means (a jump from elsewhere, a bump up): the link is done
	if( onGround && m_climb.state != 4 && fabsf( feet.z - farF.z ) <= tf_nav::kLandTolZ && acrossFar <= tf_nav::kLandTolXY )
	{
		if( m_climb.linkFirstAt >= 0.0f && tf_nav_climb::Active())
			tf_nav_climb::Learn().AddLink( lk, now - m_climb.linkFirstAt );
		m_climbLandedAt = now;
		ALERT( at_console, "TFCLIMB done bot=%d from=%d to=%d tries=%d s=%.1f how=other\n", m_index, from, to, m_climb.tries, now - m_climb.startedAt );
		m_follower.SkipPast( to, now );
		m_climb.tries = 0;
		ClimbEnd( pl, false );
		return false;
	}
	// below the near floor: fell off the route, the follower decides
	if( feet.z < nearF.z - 40.0f && m_climb.state != 4 )
	{
		ALERT( at_console, "TFCLIMB fell bot=%d from=%d to=%d tries=%d s=%.1f at=(%.0f %.0f %.0f)\n", m_index, from, to, m_climb.tries, now - m_climb.startedAt, feet.x, feet.y, feet.z );
		ClimbEnd( pl, true );
		return false;
	}
	// too long on this link (the kerb jammed, no way to the run-up point): give it up for a while
	if( m_climb.activeS > tf_bot_learn::kClimbLinkMaxS && m_climb.state != 4 )
		m_climb.tries = tf_bot_learn::kClimbTries;
	if( m_climb.tries >= tf_bot_learn::kClimbTries && m_climb.state != 4 )
	{
		ALERT( at_console, "TFCLIMB giveup bot=%d from=%d to=%d tries=%d s=%.1f\n", m_index, from, to, m_climb.tries, now - m_climb.startedAt );
		m_blacklist.Add( from, to, now + ZombieAvoidS( from, to, kAvoidLinkS ));		// P15cp.3: a zombie bot tries a jump link again in 3 s
		if( m_zTrip.active && m_climb.tries > m_zTrip.triesMax )
			m_zTrip.triesMax = m_climb.tries;
		m_climb.tries = 0;
		m_climb.triesAt = -100.0f;
		ClimbEnd( pl, false );
		m_follower.Clear();
		m_state = Roam::NeedGoal;
		m_retryAt = now + 0.5f;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return true;
	}

#ifdef TF_DEV_TESTS
	if( now - m_climb.logAt >= 0.5f )
	{
		m_climb.logAt = now;
		ALERT( at_console, "TFCLIMB step bot=%d link=%d->%d state=%d tries=%d along=%.0f lat=%.0f speed=%.0f dR=%.0f queued=%d active=%.1f\n", m_index, from, to, m_climb.state, m_climb.tries, along, lateral, speedAlong, dR, m_climb.queued ? 1 : 0, m_climb.activeS );
	}
#endif
	switch( m_climb.state )
	{
	case 1:		// ask for the link; wait in line, or (with the turn) approach the run-up point
	{
		const bool granted = tf_nav_climb::Claim( from, to, ent, now );		// every frame: asking is also how a bot keeps its place in the queue
		m_climb.claimed = granted;
		if( !granted )
		{
			m_climb.byFollower = false;
			if( !m_climb.queued )
			{
				m_climb.queued = true;
				m_climb.queuedAt = now;
			}
			// the waiting place: where the bot stands, unless that is in the climber's lane (step out sideways), within kWaitFarU of the far floor (where the climber lands) or within kWaitRunUpU of the run-up point (step away)
			const float dFar = tf_nav::Dist2( fv, farF );
			if( along > -30.0f && along < ep.farU + tf_nav::kRunUpU + 30.0f && fabsf( lateral ) < kLaneHalfU )
			{
				const float side = lateral >= 0.0f ? 1.0f : -1.0f;
				ClimbMove( pl, Vector( feet.x + ep.perp.x * side * 48.0f, feet.y + ep.perp.y * side * 48.0f, feet.z ), maxSpeed * 0.7f, YawOf( R.x - feet.x, R.y - feet.y ), false, 0, dt );
			}
			else if( dFar < kWaitFarU || dR < kWaitRunUpU )
			{
				const float fx = feet.x - farF.x, fy = feet.y - farF.y, fl = sqrtf( fx * fx + fy * fy );
				const float ux = fl > 1.0f ? fx / fl : 1.0f, uy = fl > 1.0f ? fy / fl : 0.0f;
				ClimbMove( pl, Vector( feet.x + ux * 48.0f, feet.y + uy * 48.0f, feet.z ), maxSpeed * 0.7f, YawOf( R.x - feet.x, R.y - feet.y ), false, 0, dt );
			}
			else
				ClimbMove( pl, R, 0.0f, YawOf( R.x - feet.x, R.y - feet.y ), false, 0, dt );
			return true;
		}
		if( m_climb.queued )
		{
			ALERT( at_console, "TFCLIMB queue bot=%d link=%d->%d waited=%.1f\n", m_index, from, to, now - m_climb.queuedAt );
			m_climb.queued = false;
		}
		// the turn is this bot's: straight to the run-up point when the hull gets there; else the follower walks the waypoint route (its stuck nudges included) until the bot stands at the link's start node
		if( !m_climb.byFollower && dR > 24.0f )
		{
			TraceResult ap;
			UTIL_TraceHull( pl->pev->origin, Vector( R.x, R.y, pl->pev->origin.z ), ignore_monsters, human_hull, pl->edict(), &ap );
			if( ap.flFraction < 1.0f )
			{
				m_climb.byFollower = true;
				m_climb.byFollowerAt = now;
			}
		}
		if( m_climb.byFollower && tf_nav::Dist2( fv, nearF ) < 40.0f )
			m_climb.byFollower = false;
		if( m_climb.byFollower )
		{
			m_climb.activeS -= step;		// the follower's walk is not the executor's time (its own stuck and no-progress watches run)
			if( m_zTrip.active )
				m_zTrip.climbS -= step;
			if( now - m_climb.byFollowerAt > kByFollowerClaimS )
			{
				// stuck on the way for long: the turn goes to the next bot, this one asks again from the back
				tf_nav_climb::Release( from, to, ent, now, 0.0f );
				m_climb.claimed = false;
				m_climb.byFollower = false;
			}
			return false;		// StepWalk turns the follower's jump of this link into a walk while the executor holds the link (m_climb.state != 0)
		}

		if( dR <= kAtRunUpU )
		{
			m_climb.state = 2;
			m_climb.stateAt = now;
			if( m_climb.linkFirstAt < 0.0f )
				m_climb.linkFirstAt = now;
		}
		else
		{
			ClimbMove( pl, R, maxSpeed, YawOf( R.x - feet.x, R.y - feet.y ), false, 0, dt );
			return true;
		}
	}
	// fall through: aligned this frame
	case 2:		// turn to the line
	{
		float diff = dirYaw - m_viewYaw;
		while( diff > 180.0f ) diff -= 360.0f;
		while( diff < -180.0f ) diff += 360.0f;
		if( fabsf( lateral ) > 12.0f || along < ep.farU )
		{
			m_climb.state = 1;		// not on the line: back to the run-up point
			m_climb.stateAt = now;
		}
		else if(( fabsf( diff ) <= kAlignYawDeg && ( tf_bot_climb::P3Legacy() || ( !m_za.on || ( pl->pev->velocity.Length2D() <= kSettleSpeedU && fabsf( lateral ) <= kSettleLateralU )))) || now - m_climb.stateAt > 2.5f )
		{
			// the view turns at the bot's own rate: never wait more than a moment; and never run up with a body in the lane or on the far floor (it would stop the run or the landing)
			bool free = true;
			for( int i = 1; i <= gpGlobals->maxClients && free; i++ )
			{
				CBaseEntity *o = UTIL_PlayerByIndex( i );
				if( !o || o == pl || !o->IsAlive())
					continue;
				const tf_nav::Vec3 of = tf_nav_world::FromVector( o->pev->origin + Vector( 0, 0, o->pev->mins.z ));
				if( fabsf( of.z - nearF.z ) > 70.0f && fabsf( of.z - farF.z ) > 70.0f )
					continue;
				const float ao = tf_nav::PlanAlong( ep, of ), lo = tf_nav::PlanLateral( ep, of );
				if(( ao > -40.0f && ao < ep.farU + tf_nav::kRunUpU + 16.0f && fabsf( lo ) < kLaneBlockU ) || tf_nav::Dist2( of, farF ) < kLandBlockU )
					free = false;
			}
			if( free || now - m_climb.stateAt > 5.0f )
			{
				m_climb.state = 3;
				m_climb.stateAt = now;
			}
		}
		if( m_climb.state == 2 )
		{
			if( m_za.on && !tf_bot_climb::P3Legacy() && fabsf( lateral ) > kSettleLateralU * 0.8f )
				ClimbMove( pl, V3( tf_nav::PlanPoint( ep, along )), kCreepSpeedU, dirYaw, false, 0, dt );		// P15cp.3: onto the line, slowly, before the run
			else
				ClimbMove( pl, R, 0.0f, dirYaw, false, 0, dt );
			m_climb.claimed = tf_nav_climb::Claim( from, to, ent, now );
			return true;
		}
		if( m_climb.state == 1 )
		{
			ClimbMove( pl, R, maxSpeed, YawOf( R.x - feet.x, R.y - feet.y ), false, 0, dt );
			return true;
		}
	}
	// fall through: running
	case 3:		// run up on the line at the plan speed; take off inside the window
	{
		m_climb.claimed = tf_nav_climb::Claim( from, to, ent, now );
		const float sideSpeed = fabsf( pl->pev->velocity.x * ep.perp.x + pl->pev->velocity.y * ep.perp.y );		// the heading: a bot drifting sideways lands beside the plan
		if( tf_nav::TakeoffInWindow( ep, along, lateral, speedAlong ) && sideSpeed <= kSideSpeedMaxU && ( !m_za.on || tf_bot_climb::P3Legacy() || along <= ep.nearU + kTakeoffMidFrac * ( ep.farU - ep.nearU )))
		{
#ifdef TF_DEV_TESTS
			{
				char others[96] = "";
				for( int i = 1; i <= gpGlobals->maxClients; i++ )
				{
					CBaseEntity *o = UTIL_PlayerByIndex( i );
					if( !o || o == pl || !o->IsAlive())
						continue;
					const float d = ( o->pev->origin - pl->pev->origin ).Length2D();
					if( d < 130.0f && strlen( others ) < 70 )
						snprintf( others + strlen( others ), sizeof( others ) - strlen( others ), " %d:%.0f(%.0f,%.0f,%.0f)", i, d, o->pev->origin.x, o->pev->origin.y, o->pev->origin.z );
				}
				ALERT( at_console, "TFCLIMB takeoff bot=%d along=%.0f lat=%.1f speed=%.0f side=%.1f others=%s\n", m_index, along, lateral, speedAlong, sideSpeed, others );
			}
#endif
			m_climb.state = 4;
			m_climb.stateAt = now;
			m_climb.takeoffAt = now;
			m_climb.tookOff = true;
			m_climb.takeAlong = along;
			m_climb.takeLat = lateral;
			m_climb.takeSpeed = speedAlong;
			ClimbMove( pl, V3( tf_nav::PlanPoint( ep, -48.0f )), ep.speedU, dirYaw, false, kBtnJump, dt );
			return true;
		}
		if( along < ep.nearU - 6.0f || now - m_climb.stateAt > 3.0f )
		{
			// ran past the window (or never got the speed): a try is spent, back to the run-up point
			m_climb.tries++;
			m_climb.triesAt = now;		// no take-off, so nothing is learned about the link itself: only the tries of this trip count
			ALERT( at_console, "TFCLIMB try bot=%d from=%d to=%d try=%d result=overrun s=%.1f takeoff=%.0f,%.0f speed=%.0f\n", m_index, from, to, m_climb.tries, now - m_climb.startedAt, along, lateral, speedAlong );
			tf_nav_climb::Release( from, to, ent, now );
			m_climb.claimed = false;
			m_climb.state = 1;
			m_climb.stateAt = now;
			ClimbMove( pl, R, maxSpeed, YawOf( R.x - feet.x, R.y - feet.y ), false, 0, dt );
			return true;
		}
		// steer onto the line: toward the point 28 u ahead of the bot's place along it
		const tf_nav::Vec3 ahead = tf_nav::PlanPoint( ep, along - 28.0f );
		ClimbMove( pl, V3( ahead ), ep.speedU, dirYaw, false, 0, dt );
		return true;
	}
	case 4:		// in the air, then the verdict
	{
		const float flight = now - m_climb.takeoffAt;
		const bool hang = flight > 0.5f && pl->pev->velocity.Length() < 15.0f;
		if(( onGround && flight > 0.12f ) || hang || flight > kAirMaxS )
		{
			const tf_nav::TryResult res = tf_nav::ClassifyTry( feet.z, nearF.z, farF.z, acrossFar, onGround, m_climb.tookOff );
			const float tryS = flight;
			// P15cp.3 (D3.3): a zombie's try that fails within 1 s of a hit or a shove teaches nothing (a shot knocked him off, the link is not hard)
			float sinceHurt = 1.0e9f, sinceShove = 1.0e9f;
			tf_zombie_server::SinceHurtShove( pl, sinceHurt, sinceShove );
			const bool underFire = m_za.on && !tf_bot_climb::P3Legacy() && res != tf_nav::TryResult::Landed && !tf_bot_climb::TryCounts( sinceHurt, sinceShove );
			if( tf_nav_climb::Active() && !underFire )
				tf_nav_climb::Learn().AddTry( lk, res == tf_nav::TryResult::Landed, tryS, ent );
			m_climb.tries += ( res == tf_nav::TryResult::Landed || underFire ) ? 0 : 1;
			m_climb.triesAt = now;
			ALERT( at_console, "TFCLIMB try bot=%d from=%d to=%d try=%d result=%s s=%.1f takeoff=%.0f,%.0f speed=%.0f at=(%.0f %.0f %.0f) under-fire=%d counted=%d\n", m_index, from, to, m_climb.tries + ( res == tf_nav::TryResult::Landed ? 1 : 0 ), tf_nav::TryResultName( res ), now - m_climb.startedAt, m_climb.takeAlong, m_climb.takeLat, m_climb.takeSpeed, feet.x, feet.y, feet.z, underFire ? 1 : 0, underFire ? 0 : 1 );
			m_climb.claimed = false;
			if( res == tf_nav::TryResult::Landed )
			{
				m_climbLandedAt = now;
				m_climbHoldFrom = from;		// the link stays shut for the next climber until this bot has left the far floor
				m_climbHoldTo = to;
				m_climbHoldUntil = now + kClearFarS;
			}
			else
				tf_nav_climb::Release( from, to, ent, now, 0.5f );
			if( res == tf_nav::TryResult::Landed )
			{
				if( tf_nav_climb::Active())
					tf_nav_climb::Learn().AddLink( lk, now - ( m_climb.linkFirstAt >= 0.0f ? m_climb.linkFirstAt : m_climb.startedAt ));
				ALERT( at_console, "TFCLIMB done bot=%d from=%d to=%d tries=%d s=%.1f how=planned\n", m_index, from, to, m_climb.tries + 1, now - m_climb.startedAt );
				m_follower.SkipPast( to, now );
				m_climb.tries = 0;
				ClimbEnd( pl, false );
				return false;
			}
			m_climb.tookOff = false;
			m_climb.state = res == tf_nav::TryResult::Wedge ? 5 : 1;
			m_climb.stateAt = now;
			if( m_zTrip.active && m_climb.tries > m_zTrip.triesMax )
				m_zTrip.triesMax = m_climb.tries;
		}
		else
		{
#ifdef TF_DEV_TESTS
			ALERT( at_console, "TFCLIMB air bot=%d t=%.3f origin=%.1f,%.1f,%.1f vel=%.0f,%.0f,%.0f ground=%d duck=%d\n", m_index, flight, pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z, pl->pev->velocity.x, pl->pev->velocity.y, pl->pev->velocity.z, onGround ? 1 : 0, FBitSet( pl->pev->flags, FL_DUCKING ) ? 1 : 0 );
#endif
			// in the air: keep the heading, the duck of a crouch-jump (the feet rise 18 u)
			unsigned short btn = ( ep.crouch && !onGround ) ? kBtnDuck : 0;		// the duck only once the feet are off the ground
			if( onGround && flight < 0.1f )
				btn |= kBtnJump;
			ClimbMove( pl, V3( tf_nav::PlanPoint( ep, -48.0f )), ep.speedU, dirYaw, false, btn, dt );
			return true;
		}
		if( m_climb.state == 1 )
		{
			ClimbMove( pl, R, maxSpeed, YawOf( R.x - feet.x, R.y - feet.y ), false, 0, dt );
			return true;
		}
	}
	// fall through
	case 5:		// wedged on the bevel: press back along the line (air control frees the hull), then the run-up point
	{
		if( now - m_climb.stateAt > kBackS )
		{
			m_climb.state = 1;
			m_climb.stateAt = now;
		}
		ClimbMove( pl, V3( tf_nav::PlanPoint( ep, along + 40.0f )), maxSpeed, dirYaw, false, 0, dt );
		return true;
	}
	default:
		break;
	}
	return false;
}

bool CTfBot::HighSpotRouteExists( CBasePlayer *pl, int node )
{
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
	if( from < 0 || !tf_nav_world::Graph().Valid( node ))
		return false;
	tf_nav::Path *path = new tf_nav::Path();
	const tf_nav::SearchResult r = tf_nav_world::FindPath( from, node, tf_bot_nav::kMask, nullptr, gpGlobals->time, *path, nullptr, -1, true );
	delete path;
	return r == tf_nav::SearchResult::Found || r == tf_nav::SearchResult::Busy;		// the world's search budget of a frame was used: the spot is not dropped on that
}
