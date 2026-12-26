/*
tf_npc_move.cpp - Tactical Force P15cm.3b: the link-style execution shared by every NPC type that takes non-walk links (see tf_npc_move.h)
The bodies are those of CBaseNpcPlayer::ExecuteStyle, Launch, AirSteer and WalkToward (P14r, P15cb.6), moved unchanged; only the member fields became Agent fields.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/tf_npc_move.h"
#include "npc/npc_base.h"
#include "npc/tf_npc_spawner.h"
#include <math.h>

using namespace tf_nav;

namespace tf_npc_move
{
static float g_nextWalkFail = 0.0f;		// the walkfail log line (debug 2) at most once a second

void AirSteer( Agent &a, const Vector &target )
{
	CNpcBase *n = a.npc;
	Vector to = target - n->FeetPos();
	to.z = 0.0f;
	const float d = to.Length();
	if( d < 1.0f )
		return;
	const Vector v = n->pev->velocity;
	float want = fmaxf( sqrtf( v.x * v.x + v.y * v.y ), a.walkSpeed );
	want = fminf( want, a.runSpeed );
	if( d < 24.0f )
		want = fminf( want, d * 6.0f );		// do not overshoot a close target
	n->pev->velocity = Vector( to.x / d * want, to.y / d * want, v.z );
	n->pev->ideal_yaw = UTIL_VecToYaw( to );
	n->ChangeYaw( n->pev->yaw_speed );
}

void Launch( Agent &a, const Steer &s )
{
	CNpcBase *n = a.npc;
	const Vector feet = n->FeetPos();
	const Vector target = tf_nav_world::ToVector( s.target );
	Vector flat = target - feet;
	const float dz = flat.z;
	flat.z = 0.0f;
	const float d = flat.Length();
	const Vector dir = d > 1.0f ? flat * ( 1.0f / d ) : Vector( cosf( n->pev->angles.y * (float)M_PI / 180.0f ), sinf( n->pev->angles.y * (float)M_PI / 180.0f ), 0.0f );
	const float run = a.runSpeed;
	float gravity = CVAR_GET_FLOAT( "sv_gravity" );
	if( !( gravity > 100.0f )) gravity = 800.0f;
	Vector vel;
	if( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump )
	{
		const bool cj = s.style == MoveStyle::CrouchJump;		// P15cb.6: no duck for a flying NPC: a higher launch, a slower run-up, then AirSteer takes it over the edge
		float need = sqrtf( 2.0f * gravity * fmaxf( dz + ( cj ? 24.0f : 12.0f ), 20.0f ));
		need = need < 268.0f ? 268.0f : ( need > 420.0f ? 420.0f : need );
		const Vector jv = tf_nav_world::ToVector( s.jumpVelocity );
		const bool linkOk = jv.x == jv.x && jv.y == jv.y && jv.z == jv.z && jv.z >= need * 0.95f && jv.z <= 600.0f;
		const float vz = linkOk ? jv.z : need;
		const float disc = vz * vz - 2.0f * gravity * dz;
		const float t = ( vz + sqrtf( disc > 0.0f ? disc : 0.0f )) / gravity;
		float hs = t > 0.05f ? d / t : run;
		hs = hs < 60.0f ? 60.0f : ( hs > run ? run : hs );
		if( cj )
			hs = run * 0.6f;
		vel = Vector( dir.x * hs, dir.y * hs, vz );
	}
	else
	{
		float hs = d / 0.4f;
		hs = hs < a.walkSpeed ? a.walkSpeed : ( hs > run ? run : hs );
		vel = Vector( dir.x * hs, dir.y * hs, 0.0f );
	}
	n->pev->flags &= ~FL_ONGROUND;
	n->pev->groundentity = nullptr;
	n->pev->velocity = vel;
	*a.air = 1;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC %s idx=%d from=%.0f %.0f %.0f to=%.0f %.0f %.0f vel=%.0f %.0f %.0f\n", ( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump ) ? "jump" : "drop", n->entindex(), feet.x, feet.y, feet.z,
			target.x, target.y, target.z, vel.x, vel.y, vel.z );
}

// One think of walking toward a waypoint at the speed of the stance. The desired direction is tried first, then 25, 50 and 80 degrees to either side, so a corner or a wall
// in the way is slid along (the stock monster walk stops at it); the engine step code still refuses a ledge and climbs a step of up to 18 u.
bool WalkToward( Agent &a, const Vector &target, float interval )
{
	CNpcBase *n = a.npc;
	Vector to = target - n->FeetPos();
	to.z = 0.0f;
	const float dist = to.Length();
	if( dist < 1.0f )
		return false;
	const Vector start = n->GetAbsOrigin();
	const float yaw = UTIL_VecToYaw( to );
	n->pev->ideal_yaw = yaw;
	n->ChangeYaw( n->pev->yaw_speed );
	const float speed = a.stanceSpeed;
	float total = fminf( speed * ( interval > 0.0f ? interval : 0.1f ), dist );
	static const float offsets[] = { 0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 80.0f, -80.0f };
	while( total > 0.5f )
	{
		const float chunk = fminf( 16.0f, total );
		bool moved = false;
		for( float off : offsets )
			if( WALK_MOVE( n->edict(), UTIL_AngleMod( yaw + off ), chunk, WALKMOVE_NORMAL ))
			{
				moved = true;
				break;
			}
		if( !moved )
		{
			if( tf_npc_spawner::DebugLevel() >= 2 && gpGlobals->time >= g_nextWalkFail )
			{
				g_nextWalkFail = gpGlobals->time + 1.0f;
				TraceResult tr;
				TRACE_MONSTER_HULL( n->edict(), n->GetAbsOrigin(), n->GetAbsOrigin() + Vector( cosf( yaw * (float)M_PI / 180.0f ), sinf( yaw * (float)M_PI / 180.0f ), 0.0f ) * 16.0f, dont_ignore_monsters, n->edict(), &tr );
				ALERT( at_console, "TFNPC walkfail idx=%d at=%.0f %.0f %.0f yaw=%.0f dist=%.0f onground=%d startsolid=%d frac=%.2f blocker=%s\n", n->entindex(), start.x, start.y, start.z, yaw, dist, FBitSet( n->pev->flags, FL_ONGROUND ) ? 1 : 0,
					tr.fStartSolid ? 1 : 0, tr.flFraction, tr.pHit ? STRING( tr.pHit->v.classname ) : "none" );
			}
			break;
		}
		total -= chunk;
	}
	return ( n->GetAbsOrigin() - start ).Length() >= 1.0f;
}

bool ExecuteStyle( Agent &a, const Steer &s, float interval )
{
	CNpcBase *n = a.npc;
	const bool ground = FBitSet( n->pev->flags, FL_ONGROUND ) != 0;
	const bool water = n->pev->waterlevel >= 2;
	const Vector target = tf_nav_world::ToVector( s.target );
	const bool ducked = a.ducked && *a.ducked;

	// the stance: ducked for a crouch link (the duck hull), standing again once the standing hull fits
	if( ground && !water )
	{
		const bool wantDuck = s.style == MoveStyle::Crouch || ( a.forceDuck && *a.forceDuck ) || ( a.autoDuck && *a.autoDuck );
		if( wantDuck && !ducked && n->HasAbility( kAbilityCrouchMove ))
			a.setDucked( n, true );
		else if( !wantDuck && ducked )
			a.setDucked( n, false );
	}

	if( water )
	{
		if( !( a.swimSpeed > 0.0f ))
			return false;		// P15cm.3b: this type does not swim (the hostage): the stock walk
		// swim: the 3D velocity toward the target
		n->pev->flags |= FL_SWIM;
		Vector to = ( target + Vector( 0, 0, 36.0f )) - n->GetAbsOrigin();
		const float d = to.Length();
		if( d > 1.0f )
			n->pev->velocity = to * ( a.swimSpeed / d );
		n->pev->ideal_yaw = UTIL_VecToYaw( Vector( to.x, to.y, 0.0f ));
		n->ChangeYaw( n->pev->yaw_speed );
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC swim idx=%d waterlevel=%d target=%.0f %.0f %.0f\n", n->entindex(), n->pev->waterlevel, target.x, target.y, target.z );
		return true;
	}
	if( n->pev->flags & FL_SWIM )
		n->pev->flags &= ~FL_SWIM;

	if( !ground )
	{
		// in flight (a jump, a drop, a fall): the physics flies it; it steers toward the target
		*a.air = 1;
		AirSteer( a, target );
		return true;
	}
	if( *a.air )
	{
		// landed: the route window is filled again from the follower
		*a.air = 0;
		n->RouteNew();
		n->FillRouteFromFollower( bits_MF_TO_LOCATION );
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC landed idx=%d feet=%.0f %.0f %.0f\n", n->entindex(), n->FeetPos().x, n->FeetPos().y, n->FeetPos().z );
	}
	// a player hops onto a step that is too high to walk (the waypoint file counts it as walkable): a node 18 to 46 u above the feet and close is jumped onto
	Steer launch = s;
	bool hop = false;
	if( s.style != MoveStyle::Jump && s.style != MoveStyle::CrouchJump && s.style != MoveStyle::Drop && !( a.ducked && *a.ducked ) && n->HasAbility( kAbilityJump ))
	{
		Vector flat = target - n->FeetPos();
		const float dz = flat.z;
		flat.z = 0.0f;
		if( dz > 17.5f && dz <= 46.0f && flat.Length() <= 64.0f )
		{
			hop = true;
			launch.style = MoveStyle::Jump;
			launch.jumpVelocity = tf_nav::MakeVec3( 0.0f, 0.0f, 0.0f );
		}
	}
	if(( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump ) && !tf_nav_world::TakeoffReady( n->edict(), n->FeetPos(), target, s.style == MoveStyle::CrouchJump ))
	{
		WalkToward( a, target, interval );		// P15cb.6: not at the ledge yet: walk on, the launch comes at the ledge
		return true;
	}
	if( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump || s.style == MoveStyle::Drop || hop )
	{
		if( s.node == *a.launchNode && gpGlobals->time - *a.lastLaunch < 3.0f )
			( *a.launches )++;
		else
		{
			*a.launchNode = s.node;
			*a.launches = 1;
		}
		*a.lastLaunch = gpGlobals->time;
		if( *a.launches > 3 )
		{
			// it keeps landing short of this node: report the link as stuck (re-plan, learn)
			Steer st = s;
			st.blockedFrom = n->m_navFollower.PrevNode();
			st.blockedTo = s.node;
			*a.launches = 0;
			n->HandleStuck( st );
			return true;
		}
		if( a.onLaunch )
			a.onLaunch( n, launch, hop );
		Launch( a, launch );
		return true;
	}
	if( s.status == Steer::Status::Moving )
	{
		WalkToward( a, target, interval );		// like a bot: it slides along a wall and rounds a corner instead of stopping at it
		return true;
	}
	if( s.status == Steer::Status::Arrived )
	{
		n->FillRouteFromFollower( bits_MF_TO_LOCATION );		// the walk to the final goal (the route is the goal alone now)
	}
	return false;
}
}
