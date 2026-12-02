/*
tf_item_push_server.cpp - Tactical Force P13o: a shot pushes a weapon lying on the ground (server glue, see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "game.h"
#include "tf_item_push_server.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_ground_weapon.h"
#include <math.h>

namespace tf_item_push_server
{
using namespace tf_item_push;

static Vec3 ToVec3( const Vector &v ) { return MakeVec3( v.x, v.y, v.z ); }
static Vector ToVector( const Vec3 &v ) { return Vector( v.x, v.y, v.z ); }

static float Scale( void ) { return ClampScale( tf_item_push_scale.value ); }
static float MaxSpeed( void ) { return ClampMaxSpeed( tf_item_push_maxspeed.value ); }

static bool IsPushable( CBaseEntity *e )
{
	if( !e || !e->TF_ShotPushState()) return false;
	if( e->pev->solid == SOLID_NOT || ( e->pev->effects & EF_NODRAW ) || ( e->pev->flags & FL_KILLME )) return false;
	return true;
}

void ShotScan::Begin( CBaseEntity *shooter )
{
	m_shooter = shooter;
	m_numCandidates = 0;
	Reset( m_acc );
	m_enabled = tf_item_push_on.value != 0.0f && Scale() > 0.0f && MaxSpeed() > 0.0f;
	if( !m_enabled ) return;

	static const char *classes[] = { "weaponbox", "armoury_entity" };
	static bool s_loggedFull = false;
	for( const char *name : classes )
	{
		CBaseEntity *e = NULL;
		while(( e = UTIL_FindEntityByClassname( e, name )) != NULL )
		{
			if( !IsPushable( e )) continue;
			if( m_numCandidates >= kMaxCandidates )
			{
				if( !s_loggedFull ) { ALERT( at_aiconsole, "TFPUSH skipped: more than %d pushable items\n", kMaxCandidates ); s_loggedFull = true; }
				return;
			}
			m_candidates[m_numCandidates++] = e;
		}
	}
}

void ShotScan::TestPellet( const Vector &start, const Vector &traceEnd, const Vector &dir, int bulletType, int legacyDamage )
{
	if( !m_enabled || m_numCandidates == 0 ) return;

	const float segLen = ( traceEnd - start ).Length();
	int best = -1;
	float bestT = 2.0f;
	for( int i = 0; i < m_numCandidates; i++ )
	{
		CBaseEntity *e = m_candidates[i];
		if( !e ) continue;
		Vec3 mins, maxs;
		ShotBox( ToVec3( e->GetAbsOrigin()), mins, maxs );
		float t;
		if( SegmentHitsBox( ToVec3( start ), ToVec3( traceEnd ), mins, maxs, t ) && t < bestT )
		{
			bestT = t;
			best = i;
		}
	}
	if( best < 0 ) return;

	CBaseEntity *item = m_candidates[best];
	const tf_ballistics::BulletDef *def = tf_ballistics::GetBulletDef( bulletType );
	const float damage = def ? (float)tf_ballistics::DamageAtDistance( *def, bestT * segLen ) : (float)( legacyDamage ? legacyDamage : kFallbackDamage );
	const float lateral = LateralOffset( ToVec3( start ), ToVec3( dir ), ToVec3( item->GetAbsOrigin()));

	const int before = m_acc.count;
	if( AddPellet( m_acc, best, damage, ToVec3( dir ), lateral ) && m_acc.count > before )
		m_firstHit[m_acc.count - 1] = start + ( traceEnd - start ) * bestT;
}

void ShotScan::Apply( void )
{
	if( !m_enabled ) return;
	for( int i = 0; i < m_acc.count; i++ )
	{
		const ShotHit &h = m_acc.hits[i];
		CBaseEntity *item = m_candidates[h.key];
		if( !item || ( item->pev->flags & FL_KILLME )) continue;
		const Push p = Resolve( h, Scale(), MaxSpeed());
		if( p.velocity.x == 0.0f && p.velocity.y == 0.0f ) continue;
		const Vector before = item->GetAbsVelocity();
		ApplyPush( item, p, m_firstHit[i], true );
		const Vector after = item->GetAbsVelocity();
		ALERT( at_aiconsole, "TFPUSH hit item=%s#%d by=%d pellets=%d damage=%.0f speed=%.0f->%.0f yaw=%.0f\n", STRING( item->pev->classname ), item->entindex(),
			m_shooter ? m_shooter->entindex() : 0, h.pellets, h.damage, sqrtf( before.x * before.x + before.y * before.y ), sqrtf( after.x * after.x + after.y * after.y ), p.yawSpeed );
	}
}

void ApplyPush( CBaseEntity *item, const Push &push, const Vector &hitPoint, bool effects )
{
	SlideState *st = item->TF_ShotPushState();
	if( !st ) return;

	const bool onGround = ( item->pev->flags & FL_ONGROUND ) != 0;
	Vec3 cur = ToVec3( item->GetAbsVelocity());
	const Vec3 v = CombineVelocity( cur, push.velocity, MaxSpeed());
	Vector nv( v.x, v.y, onGround ? 0.0f : cur.z );
	item->SetAbsVelocity( nv );

	if( push.yawSpeed != 0.0f )
		item->SetLocalAvelocity( Vector( 0.0f, push.yawSpeed, 0.0f ));

	if( !st->active || ( cur.x == 0.0f && cur.y == 0.0f ))	// a new slide (an item that fell and landed keeps active set)
	{
		st->start = ToVec3( item->GetAbsOrigin());
		st->startTime = gpGlobals->time;
		st->nextBump = 0.0f;
		st->active = true;
	}

	if( effects )
	{
		UTIL_Sparks( hitPoint );
		EMIT_SOUND( ENT( item->pev ), CHAN_ITEM, TF_ITEMPUSH_HIT_SOUND, kHitVolume, ATTN_STATIC );
	}
}

void NoteStop( CBaseEntity *item )
{
	SlideState *st = item->TF_ShotPushState();
	if( !st || !st->active ) return;
	const Vector o = item->GetAbsOrigin();
	const float dx = o.x - st->start.x, dy = o.y - st->start.y;
	ALERT( at_aiconsole, "TFPUSH stop item=%s#%d slid=%.1f time=%.2f\n", STRING( item->pev->classname ), item->entindex(), sqrtf( dx * dx + dy * dy ), gpGlobals->time - st->startTime );
	st->active = false;
}

void NoteFall( CBaseEntity *item )
{
	const Vector o = item->GetAbsOrigin();
	ALERT( at_aiconsole, "TFPUSH fall item=%s#%d at (%.0f %.0f %.0f)\n", STRING( item->pev->classname ), item->entindex(), o.x, o.y, o.z );
}

void NoteBump( CBaseEntity *item, float speedBefore )
{
	SlideState *st = item->TF_ShotPushState();
	if( !st || speedBefore <= kStopSpeed || gpGlobals->time < st->nextBump ) return;
	st->nextBump = gpGlobals->time + kWallRepeat;
	ALERT( at_aiconsole, "TFPUSH bump item=%s#%d speed=%.0f\n", STRING( item->pev->classname ), item->entindex(), speedBefore );
	EMIT_SOUND( ENT( item->pev ), CHAN_ITEM, TF_ITEMPUSH_BUMP_SOUND, kBumpVolume, ATTN_STATIC );
}

#ifdef TF_DEV_TESTS
static CBaseEntity *NearestPushable( CBasePlayer *player, bool inFront )
{
	const float vrad = player->pev->v_angle.y * ( M_PI / 180.0f );
	const Vector view( cosf( vrad ), sinf( vrad ), 0.0f );
	CBaseEntity *best = NULL;
	float bestDist = 256.0f;
	static const char *classes[] = { "weaponbox", "armoury_entity" };
	for( const char *name : classes )
	{
		CBaseEntity *e = NULL;
		while(( e = UTIL_FindEntityByClassname( e, name )) != NULL )
		{
			if( !IsPushable( e )) continue;
			const Vector d = e->GetAbsOrigin() - player->pev->origin;
			const float dist = d.Length();
			if( dist < bestDist && ( !inFront || DotProduct( Vector( d.x, d.y, 0.0f ), view ) > 0.0f )) { best = e; bestDist = dist; }
		}
	}
	return best;
}

CBaseEntity *DevAim( CBasePlayer *player )
{
	CBaseEntity *item = NearestPushable( player, true );
	if( !item ) return NULL;
	const Vector target = item->GetAbsOrigin() + Vector( 0.0f, 0.0f, ( kHitBottom + kHitTop ) * 0.5f );
	Vector angles = UTIL_VecToAngles( target - player->EyePosition());
	player->pev->angles = angles;
	player->pev->v_angle = angles;
	player->pev->fixangle = 1;
	ALERT( at_aiconsole, "TFPUSH dev aim item=%s#%d pitch=%.1f yaw=%.1f\n", STRING( item->pev->classname ), item->entindex(), angles.x, angles.y );
	return item;
}

CBaseEntity *DevView( CBasePlayer *player, int weaponId, float distance, float elevationDeg, float yawDeg )
{
	CBaseEntity *best = NULL;
	static const char *classes[] = { "weaponbox", "armoury_entity" };
	for( const char *name : classes )
	{
		CBaseEntity *e = NULL;
		while(( e = UTIL_FindEntityByClassname( e, name )) != NULL )
		{
			if( !IsPushable( e ) || tf_ground_weapon::TagWeaponId( e->pev->iuser2 ) != weaponId ) continue;
			// the armouries made by tf_dev_armoury (targetname tf_dev_armoury) come first, then a dropped weapon, then the newest
			auto rank = []( CBaseEntity *x ) { return FStrEq( STRING( x->pev->targetname ), "tf_dev_armoury" ) ? 2 : ( FStrEq( STRING( x->pev->classname ), "weaponbox" ) ? 1 : 0 ); };
			if( !best || rank( e ) > rank( best ) || ( rank( e ) == rank( best ) && e->entindex() > best->entindex()))
				best = e;
		}
	}
	if( !best ) return NULL;
	const float el = elevationDeg * ( M_PI / 180.0f ), yw = yawDeg * ( M_PI / 180.0f );
	const Vector target = best->GetAbsOrigin() + Vector( 0.0f, 0.0f, 3.0f );
	const Vector eye = target + Vector( cosf( el ) * cosf( yw ), cosf( el ) * sinf( yw ), sinf( el )) * distance;
	UTIL_SetOrigin( player, eye - player->pev->view_ofs );
	player->pev->velocity = g_vecZero;
	player->pev->solid = SOLID_NOT;	// a viewer must not pick the weapon up
	Vector angles = UTIL_VecToAngles( target - eye );
	player->pev->angles = angles;
	player->pev->v_angle = angles;
	player->pev->fixangle = 1;
	ALERT( at_aiconsole, "TFGROUND view weapon=%d item=%s#%d at (%.0f %.0f %.0f)\n", weaponId, STRING( best->pev->classname ), best->entindex(), best->GetAbsOrigin().x, best->GetAbsOrigin().y, best->GetAbsOrigin().z );
	return best;
}

CBaseEntity *DevPush( CBasePlayer *player, float speed, float yawDeg )
{
	const float viewYaw = player->pev->v_angle.y;
	const float yaw = yawDeg < -360.0f ? viewYaw : yawDeg;
	const float rad = yaw * ( M_PI / 180.0f );
	const Vector dir( cosf( rad ), sinf( rad ), 0.0f );
	const float vrad = viewYaw * ( M_PI / 180.0f );
	const Vector view( cosf( vrad ), sinf( vrad ), 0.0f );

	CBaseEntity *best = NULL;
	float bestDist = 256.0f;
	static const char *classes[] = { "weaponbox", "armoury_entity" };
	for( const char *name : classes )
	{
		CBaseEntity *e = NULL;
		while(( e = UTIL_FindEntityByClassname( e, name )) != NULL )
		{
			if( !IsPushable( e )) continue;
			const Vector d = e->GetAbsOrigin() - player->pev->origin;
			const float dist = d.Length();
			if( dist < bestDist && DotProduct( Vector( d.x, d.y, 0.0f ), view ) > 0.0f ) { best = e; bestDist = dist; }
		}
	}
	if( !best ) return NULL;

	Push p;
	p.velocity = MakeVec3( dir.x * speed, dir.y * speed, 0.0f );
	p.yawSpeed = 0.0f;
	ApplyPush( best, p, best->GetAbsOrigin(), false );
	ALERT( at_aiconsole, "TFPUSH dev item=%s#%d speed=%.0f predicted=%.1f\n", STRING( best->pev->classname ), best->entindex(), speed, SlideDistance( speed ));
	return best;
}
#endif
}
