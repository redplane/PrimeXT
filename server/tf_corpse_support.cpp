/*
tf_corpse_support.cpp - Tactical Force P15o phase B: thin-ledge corpse support (see tf_corpse_support.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_corpse_support.h"
#include <math.h>

#ifdef TF_DEV_TESTS
cvar_t tf_corpse_support_cvar = { "tf_corpse_support", "1", 0 };	// test build: 0 turns the rule off (the "before" screenshots)
static bool RuleOn( void ) { return tf_corpse_support_cvar.value != 0.0f; }
#else
static bool RuleOn( void ) { return true; }
#endif

namespace
{
struct State { int tries; float first; bool logged; bool done; float deathX, deathY, deathZ; int lastCopy; float still; float px, py, pz; };
State g_state[4096];

State *StateOf( CBaseEntity *e )
{
	const int i = e ? e->entindex() : -1;
	return ( i >= 0 && i < 4096 ) ? &g_state[i] : nullptr;
}

// a body whose centre has no floor within a box height under it but that is not on the ground hangs by its hull on an edge: not supported, nudged off
// (a new direction each try)
void Adjust( CBaseEntity *body, State *s, tf_corpse_support::Result &r )
{
	const bool hanging = !FBitSet( body->pev->flags, FL_ONGROUND ) && body->GetAbsOrigin().z - r.restZ > 56.0f;
	if( !hanging )
		return;
	r.supported = false;
	if( !r.hasDir )
	{
		const float a = ( s->tries * 45.0f + 20.0f ) * ( 3.14159265f / 180.0f );
		r.dx = cosf( a );
		r.dy = sinf( a );
		r.hasDir = true;
	}
}

}

void tf_corpse_support::Reset( CBaseEntity *body )
{
	State *s = StateOf( body );
	if( s )
	{
		*s = State{ 0, 0.0f, false, false, body->GetAbsOrigin().x, body->GetAbsOrigin().y, body->GetAbsOrigin().z, s->lastCopy, 0.0f, 0.0f, 0.0f, 0.0f };
	}
}

// The support test uses the engine's own hulls, not lines: a line trace does not see a player-clip brush (the invisible top of a crate), which is what
// the body really rests on. The 5 samples are the body's box shifted along its axis (+-32) and across it (+-24) and dropped up to 28 u: a box that finds
// nothing under it there would fall, so the body's head or torso hangs over air. The centre sample is the box where it is.
static bool CheckAt( edict_t *skip, const Vector &org, const Vector &mins, const Vector &maxs, float yawDeg, tf_corpse_support::Result &out )
{
	out = tf_corpse_support::Result{};
	const int hull = ( maxs.z - mins.z ) <= 40.0f ? head_hull : human_hull;
	const Vector co = ( mins + maxs ) * 0.5f;		// the box centre relative to the origin (a feet-origin NPC: 36 up)
	const float cz = org.z + co.z;
	out.restZ = cz;
	const float yaw = yawDeg * ( 3.14159265f / 180.0f );
	const float cs = cosf( yaw ), sn = sinf( yaw );
	for( int i = 0; i < tf_npc::kCorpseSamples; i++ )
	{
		float al, ac;
		tf_npc::CorpseSampleOffset( i, al, ac );
		const float x = org.x + co.x + al * cs - ac * sn, y = org.y + co.y + al * sn + ac * cs;
		TraceResult tr;
		UTIL_TraceHull( Vector( x, y, cz + 4.0f ), Vector( x, y, cz - 28.0f ), dont_ignore_monsters, hull, skip, &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			out.floorZ[i] = cz;			// the shifted box is inside the world (a wall beside the body): blocked, not air
		else if( tr.flFraction >= 1.0f )
			out.floorZ[i] = -9999.0f;
		else
			out.floorZ[i] = tr.vecEndPos.z;
	}
	// the visible surface by lines (the edge of an awning, a wall top): a sample the line test finds over air is unsupported too
	float lineRest = 0.0f;
	bool haveLine = false;
	{
		TraceResult tr;
		for( int k = 0; k < 3 && !haveLine; k++ )
		{
			const float topZ = org.z + co.z + 8.0f + 24.0f * k;
			UTIL_TraceLine( Vector( org.x + co.x, org.y + co.y, topZ ), Vector( org.x + co.x, org.y + co.y, topZ - 512.0f - 24.0f * k ), dont_ignore_monsters, skip, &tr );
			if( !tr.fStartSolid && !tr.fAllSolid && tr.flFraction < 1.0f )
			{
				lineRest = tr.vecEndPos.z;
				haveLine = true;
			}
		}
	}
	if( haveLine )
		for( int i = 0; i < tf_npc::kCorpseSamples; i++ )
		{
			float al, ac;
			tf_npc::CorpseLineOffset( i, al, ac );
			const float x = org.x + co.x + al * cs - ac * sn, y = org.y + co.y + al * sn + ac * cs;
			const float topZ = org.z + co.z + 8.0f;
			TraceResult tl;
			UTIL_TraceLine( Vector( x, y, topZ ), Vector( x, y, topZ - 512.0f ), dont_ignore_monsters, skip, &tl );
			if( tl.fStartSolid || tl.fAllSolid )
				continue;		// inside the world: blocked, not air
			if( tl.flFraction >= 1.0f || !tf_npc::CorpseSampleSupported( tl.vecEndPos.z, lineRest ))
				out.floorZ[i] = -9999.0f;
		}
	out.count = tf_npc::CorpseSupportCount( out.floorZ, tf_npc::kCorpseSamples, out.restZ );
	out.supported = tf_npc::CorpseSupported( out.floorZ, tf_npc::kCorpseSamples, out.restZ );
	out.hasDir = tf_npc::CorpseSlideDir( out.floorZ, tf_npc::kCorpseSamples, out.restZ, yawDeg, out.dx, out.dy );
	return true;
}

bool tf_corpse_support::Check( CBaseEntity *body, Result &out )
{
	out = Result{};
	if( !body )
		return false;
	return CheckAt( body->edict(), body->GetAbsOrigin(), body->pev->mins, body->pev->maxs, body->GetAbsAngles().y, out );
}

bool tf_corpse_support::Relocate( CBaseEntity *body, const Vector *preferDir )
{
	Result r;
	if( !RuleOn() || !body || !Check( body, r ) || ( r.supported && !preferDir ))
		return false;
	if( preferDir )
	{
		r.dx = preferDir->x;
		r.dy = preferDir->y;
		r.hasDir = true;
	}
	const Vector org = body->GetAbsOrigin();
	// the slide direction first, then the 8 compass directions; the first spot where the box fits and comes to rest on a lower, supported floor
	float dirs[9][2] = { { r.dx, r.dy }, { 1, 0 }, { 0.7071f, 0.7071f }, { 0, 1 }, { -0.7071f, 0.7071f }, { -1, 0 }, { -0.7071f, -0.7071f }, { 0, -1 }, { 0.7071f, -0.7071f } };
	for( int d = r.hasDir ? 0 : 1; d < 9; d++ )
	{
		for( float step = 16.0f; step <= 192.0f; step += 16.0f )
		{
			const float x = org.x + dirs[d][0] * step, y = org.y + dirs[d][1] * step;
			TraceResult th;
			const int hull = ( body->pev->maxs.z - body->pev->mins.z ) <= 40.0f ? head_hull : human_hull;
			const Vector co = ( body->pev->mins + body->pev->maxs ) * 0.5f;		// the box centre over the origin
			UTIL_TraceHull( Vector( x + co.x, y + co.y, org.z + co.z + 8.0f ), Vector( x + co.x, y + co.y, org.z + co.z - 1024.0f ), dont_ignore_monsters, hull, body->edict(), &th );
			// P15cq.2a: the hull trace gives the CENTRE of the hull at rest, not the body's origin. Its box bottom goes on the floor the hull rests on: the hull's own half height (36 u
			// standing, 18 u head hull) and the box's mins.z, whatever the box is (a dead box is 1 u high; a feet-origin body has mins.z 0). Before, the origin was the hull centre minus the box
			// centre, which left a feet-origin body 17.5 u above the lower floor.
			Vector at( th.vecEndPos.x - co.x, th.vecEndPos.y - co.y, tf_npc::CorpseOriginOnHull( th.vecEndPos.z, tf_npc::CorpseHullHalfHeight( hull == head_hull ), body->pev->mins.z ));
			if( th.fStartSolid || th.fAllSolid || th.flFraction >= 1.0f )
			{
				// the hull trace started inside the world (a crouched box beside an awning): the floor by a line, the box height as it was over the support
				TraceResult tl;
				UTIL_TraceLine( Vector( x, y, org.z + 8.0f ), Vector( x, y, org.z - 1024.0f ), dont_ignore_monsters, body->edict(), &tl );
				if( tl.fStartSolid || tl.fAllSolid || tl.flFraction >= 1.0f )
					continue;
				at = Vector( x, y, tl.vecEndPos.z - body->pev->mins.z );		// the box bottom on that floor
				TraceResult tf;
				UTIL_TraceHull( at, at, dont_ignore_monsters, hull, body->edict(), &tf );
				if( tf.fStartSolid || tf.fAllSolid )
					continue;
			}
			if( at.z > org.z - tf_npc::kCorpseSupportTol )
				continue;		// still on the strip's level
			const Vector keep = body->GetAbsOrigin();
			UTIL_SetOrigin( body, at );
			Result r2;
			if( Check( body, r2 ) && r2.supported )
			{
				body->pev->velocity = g_vecZero;
				ALERT( at_console, "TFCORPSE relocate ent=%d from=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f)\n", body->entindex(), keep.x, keep.y, keep.z, body->GetAbsOrigin().x, body->GetAbsOrigin().y, body->GetAbsOrigin().z );
				return true;
			}
			UTIL_SetOrigin( body, keep );
		}
	}
	ALERT( at_console, "TFCORPSE relocate ent=%d no supported floor found\n", body->entindex() );
	return false;
}

void tf_corpse_support::NoteCopy( CBaseEntity *copy, int playerIndex )
{
	if( playerIndex >= 0 && playerIndex < 4096 && copy )
		g_state[playerIndex].lastCopy = copy->entindex();
}

bool tf_corpse_support::Stuck( CBaseEntity *body )
{
	State *s = StateOf( body );
	if( !s || !RuleOn() || s->done )
		return false;
	// not moving: the origin has stayed within 1 u for 0.4 s (the velocity is not read: gravity keeps adding to it on a ledge the hull rests on)
	const Vector o = body->GetAbsOrigin();
	if( s->still == 0.0f || fabsf( o.x - s->px ) > 1.0f || fabsf( o.y - s->py ) > 1.0f || fabsf( o.z - s->pz ) > 1.0f )
	{
		s->px = o.x; s->py = o.y; s->pz = o.z;
		s->still = gpGlobals->time;
		return false;
	}
	if( gpGlobals->time - s->still < 0.4f )
		return false;
	return true;		// stationary for 0.4 s and not on the ground: hanging on something (the top of a jump lasts a few frames)
}

bool tf_corpse_support::Pushed( CBaseEntity *body )
{
	State *s = StateOf( body );
	return s && RuleOn() && s->tries > 0 && !s->done && gpGlobals->time - s->first <= 3.0f;
}

bool tf_corpse_support::Early( CBaseEntity *body )
{
	State *s = StateOf( body );
	if( !s || !RuleOn() || s->done )
		return false;
	if( !FBitSet( body->pev->flags, FL_ONGROUND ) && !Stuck( body ))
		return Pushed( body );
	Result r;
	if( !Check( body, r ))
		return false;
	Adjust( body, s, r );
	if( r.supported )
		return false;
	return Hold( body );
}

bool tf_corpse_support::Hold( CBaseEntity *body )
{
	State *s = StateOf( body );
	Result r;
	if( !RuleOn() || !s )
		return false;
	if( !Check( body, r ))
	{
		if( !s->logged )
		{
			s->logged = true;
			ALERT( at_console, "TFCORPSE unreadable ent=%d (no floor under the centre within 512 u)\n", body->entindex());
		}
		return false;
	}
	Adjust( body, s, r );
	if( r.supported )
	{
		s->done = true;
		ALERT( at_console, "TFCORPSE settled ent=%d supported=%d/5 tries=%d rest=%.0f floors=%.0f %.0f %.0f %.0f %.0f yaw=%.0f\n", body->entindex(), r.count, s->tries, r.restZ, r.floorZ[0], r.floorZ[1], r.floorZ[2], r.floorZ[3], r.floorZ[4], body->GetAbsAngles().y );
		return false;
	}
	if( s->first == 0.0f )
		s->first = gpGlobals->time;
	if( s->tries >= tf_npc::kCorpseMaxSlideTries || gpGlobals->time - s->first > tf_npc::kCorpseSlideFailsafe || !r.hasDir )
	{
		if( Relocate( body ))		// the engine physics could not move it off: put it at once on the floor beside the support (the hull must fit there)
		{
			s->done = true;
			return false;
		}
		ALERT( at_console, "TFCORPSE gave up ent=%d supported=%d/5 tries=%d (the engine physics could not move it off)\n", body->entindex(), r.count, s->tries );
		s->done = true;
		return false;
	}
	s->tries++;
	if( !s->logged )
	{
		s->logged = true;
		ALERT( at_console, "TFCORPSE slide ent=%d supported=%d/5 dir=(%.2f %.2f)\n", body->entindex(), r.count, r.dx, r.dy );
	}
	const float speed = tf_npc::kCorpseSlideSpeed + 60.0f * ( s->tries - 1 );		// a stubborn body is pushed harder each time
	body->pev->velocity = Vector( r.dx * speed, r.dy * speed, 60.0f );
	ClearBits( body->pev->flags, FL_ONGROUND );
	return true;
}

#ifdef TF_DEV_TESTS
namespace
{

// tf_dev_corpse_scan [step]: finds thin elevated supports (a flat top where a lying body would be unsupported at yaw 0 and 90 and the floor beside it is 48+ u lower)
void Scan_f( void )
{
	const float step = CMD_ARGC() > 1 ? (float)atof( CMD_ARGV( 1 )) : 24.0f;
	int found = 0, tops = 0, thin = 0;
	for( float x = -3000.0f; x <= 3000.0f && found < 12; x += step )
		for( float y = -3000.0f; y <= 3000.0f && found < 12; y += step )
		{
			TraceResult tr;
			UTIL_TraceLine( Vector( x, y, 330.0f ), Vector( x, y, -1500.0f ), dont_ignore_monsters, nullptr, &tr );
			if( tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f )
				continue;
			tops++;
			tf_corpse_support::Result a, b;
			const Vector org( x, y, tr.vecEndPos.z + 38.0f );
			if( !CheckAt( nullptr, org, Vector( -16, -16, -36 ), Vector( 16, 16, 36 ), 0.0f, a ) || !CheckAt( nullptr, org, Vector( -16, -16, -36 ), Vector( 16, 16, 36 ), 90.0f, b ) || a.supported || b.supported )
				continue;
			thin++;
			float low = a.restZ;
			for( int i = 0; i < tf_npc::kCorpseSamples; i++ )
				if( a.floorZ[i] < low ) low = a.floorZ[i];
			if( a.restZ - low < 48.0f )
				continue;
			ALERT( at_console, "CORPSESPOT thin top at (%.0f %.0f %.0f) count0=%d count90=%d drop=%.0f\n", x, y, a.restZ, a.count, b.count, a.restZ - low );
			found++;
			x += 96.0f;
		}
	ALERT( at_console, "CORPSESPOT scan done: %d spots (%d tops, %d unsupported)\n", found, tops, thin );
}

// tf_dev_corpse_cam <bot index|client#> [dist] [eyeUp]: the host (noclip, sv_cheats) beside the body of that player (its bodyque copy once it was left), perpendicular to its axis, looking at it side-on
void Cam_f( void )
{
	edict_t *host = INDEXENT( 1 );
	if( FNullEnt( host ) || CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_dev_corpse_cam <player index> [dist] [eyeUp]\n" );
		return;
	}
	const int idx = atoi( CMD_ARGV( 1 ));
	const float dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 110.0f;
	const float eyeUp = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 8.0f;
	CBaseEntity *body = nullptr;
	CBaseEntity *e = nullptr;
	State *st = StateOf( CBaseEntity::Instance( INDEXENT( idx )));
	if( st && st->lastCopy > 0 )
		body = CBaseEntity::Instance( INDEXENT( st->lastCopy ));
	(void)e;
	if( !body )
		body = CBaseEntity::Instance( INDEXENT( idx ));
	if( !body )
		return;
	TraceResult tr;
	const Vector org = body->GetAbsOrigin();
	UTIL_TraceLine( org, org - Vector( 0, 0, 600 ), dont_ignore_monsters, body->edict(), &tr );
	const Vector at = org;
	const float yaw = body->GetAbsAngles().y * ( 3.14159265f / 180.0f );
	const Vector right( sinf( yaw ), -cosf( yaw ), 0.0f );
	Vector pos = at + right * dist + Vector( 0, 0, eyeUp - 28.0f );
	float usedDist = dist;
	while( POINT_CONTENTS( pos ) == CONTENTS_SOLID && fabsf( usedDist ) > 50.0f )		// the camera must not be inside the map: come closer to the body
	{
		usedDist += usedDist > 0.0f ? -20.0f : 20.0f;
		pos = at + right * usedDist + Vector( 0, 0, eyeUp - 28.0f );
	}
	UTIL_SetOrigin( CBaseEntity::Instance( host ), pos );
	host->v.velocity = g_vecZero;
	host->v.angles = host->v.v_angle = Vector( 0.0f, atan2f( usedDist >= 0.0f ? -right.y : right.y, usedDist >= 0.0f ? -right.x : right.x ) * ( 180.0f / 3.14159265f ), 0.0f );
	host->v.fixangle = 1;
	ALERT( at_console, "TFCORPSE cam body=(%.0f %.0f %.0f) floorBelow=%.0f class=%s movetype=%d cam=(%.0f %.0f %.0f)\n", at.x, at.y, at.z, tr.vecEndPos.z, STRING( body->pev->classname ), body->pev->movetype, pos.x, pos.y, pos.z );
}
}

void tf_corpse_support::RegisterCommands( void )
{
	CVAR_REGISTER( &tf_corpse_support_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_dev_corpse_cam", Cam_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_corpse_scan", Scan_f );
}
#endif
