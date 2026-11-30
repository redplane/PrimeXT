/*
tf_item_push.cpp - Tactical Force P13o: a shot pushes a weapon lying on the ground (pure math, see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_item_push.h"
#include <math.h>

namespace tf_item_push
{
float ClampScale( float scale )
{
	if( !( scale > 0.0f )) return 0.0f;	// NaN and <= 0
	return scale > kMaxScale ? kMaxScale : scale;
}

float ClampMaxSpeed( float speed )
{
	if( !( speed > 0.0f )) return 0.0f;
	return speed > kMaxMaxSpeed ? kMaxMaxSpeed : speed;
}

void ShotBox( const Vec3 &origin, Vec3 &mins, Vec3 &maxs )
{
	mins = MakeVec3( origin.x - kHitHalfWidth, origin.y - kHitHalfWidth, origin.z + kHitBottom );
	maxs = MakeVec3( origin.x + kHitHalfWidth, origin.y + kHitHalfWidth, origin.z + kHitTop );
}

bool SegmentHitsBox( const Vec3 &start, const Vec3 &end, const Vec3 &mins, const Vec3 &maxs, float &tEnter )
{
	const float s[3] = { start.x, start.y, start.z };
	const float d[3] = { end.x - start.x, end.y - start.y, end.z - start.z };
	const float lo[3] = { mins.x, mins.y, mins.z };
	const float hi[3] = { maxs.x, maxs.y, maxs.z };

	if( d[0] == 0.0f && d[1] == 0.0f && d[2] == 0.0f ) return false;

	float t0 = 0.0f, t1 = 1.0f;
	for( int i = 0; i < 3; i++ )
	{
		if( d[i] == 0.0f )
		{
			if( s[i] < lo[i] || s[i] > hi[i] ) return false;
			continue;
		}
		float a = ( lo[i] - s[i] ) / d[i];
		float b = ( hi[i] - s[i] ) / d[i];
		if( a > b ) { float t = a; a = b; b = t; }
		if( a > t0 ) t0 = a;
		if( b < t1 ) t1 = b;
		if( t0 > t1 ) return false;
	}
	tEnter = t0;
	return true;
}

float PushSpeed( float damage, float scale, float maxSpeed )
{
	if( !( damage > 0.0f ) || !( scale > 0.0f ) || !( maxSpeed > 0.0f )) return 0.0f;
	const float v = damage * scale;
	return v > maxSpeed ? maxSpeed : v;
}

Vec3 PushVector( const Vec3 &shotDir, float speed )
{
	return MakeVec3( shotDir.x * speed, shotDir.y * speed, 0.0f );
}

Vec3 CombineVelocity( const Vec3 &velocity, const Vec3 &push, float maxSpeed )
{
	if( !( maxSpeed > 0.0f )) return MakeVec3( 0.0f, 0.0f, 0.0f );
	float x = velocity.x + push.x, y = velocity.y + push.y;
	const float len = sqrtf( x * x + y * y );
	if( len > maxSpeed ) { x *= maxSpeed / len; y *= maxSpeed / len; }
	return MakeVec3( x, y, 0.0f );
}

float LateralOffset( const Vec3 &shotStart, const Vec3 &shotDir, const Vec3 &itemOrigin )
{
	const float hl = sqrtf( shotDir.x * shotDir.x + shotDir.y * shotDir.y );
	if( hl < 1e-4f ) return 0.0f;
	const float dx = shotDir.x / hl, dy = shotDir.y / hl;
	const float tx = itemOrigin.x - shotStart.x, ty = itemOrigin.y - shotStart.y;
	return tx * -dy + ty * dx;	// dot with the left vector ( -dy, dx )
}

float SpinFor( float speed, float lateral )
{
	float spin = kYawPerSpeed * speed * lateral / kHitHalfWidth;
	if( spin > kMaxYawSpeed ) spin = kMaxYawSpeed;
	if( spin < -kMaxYawSpeed ) spin = -kMaxYawSpeed;
	return spin;
}

float FrictionStep( float speed, float dt, float friction, float stopSpeed )
{
	const float control = speed < stopSpeed ? stopSpeed : speed;
	const float ns = speed - control * friction * dt;
	return ns > 0.0f ? ns : 0.0f;
}

float SlideDistance( float speed, float friction, float stopSpeed )
{
	if( !( speed > 0.0f ) || !( friction > 0.0f ) || !( stopSpeed > 0.0f )) return 0.0f;
	if( speed <= stopSpeed ) return speed * speed / ( 2.0f * friction * stopSpeed );
	return ( speed - stopSpeed * 0.5f ) / friction;
}

Vec3 WallResponse( const Vec3 &velocity, const Vec3 &n )
{
	const float into = velocity.x * n.x + velocity.y * n.y;
	float x = velocity.x, y = velocity.y;
	if( into < 0.0f ) { x -= n.x * into; y -= n.y * into; }
	return MakeVec3( x * kWallDamp, y * kWallDamp, 0.0f );
}

void Reset( ShotAccumulator &acc )
{
	acc.count = 0;
}

bool AddPellet( ShotAccumulator &acc, int key, float damage, const Vec3 &dir, float lateral )
{
	ShotHit *h = 0;
	for( int i = 0; i < acc.count; i++ )
		if( acc.hits[i].key == key ) { h = &acc.hits[i]; break; }
	if( !h )
	{
		if( acc.count >= kMaxItemsPerShot ) return false;
		h = &acc.hits[acc.count++];
		h->key = key; h->damage = 0.0f; h->dirSum = MakeVec3( 0.0f, 0.0f, 0.0f ); h->lateralSum = 0.0f; h->pellets = 0;
	}
	h->damage += damage;
	h->dirSum.x += dir.x; h->dirSum.y += dir.y; h->dirSum.z += dir.z;
	h->lateralSum += lateral;
	h->pellets++;
	return true;
}

Push Resolve( const ShotHit &hit, float scale, float maxSpeed )
{
	Push p;
	p.velocity = MakeVec3( 0.0f, 0.0f, 0.0f );
	p.yawSpeed = 0.0f;
	if( hit.pellets <= 0 ) return p;
	const float speed = PushSpeed( hit.damage, scale, maxSpeed );
	const float len = sqrtf( hit.dirSum.x * hit.dirSum.x + hit.dirSum.y * hit.dirSum.y + hit.dirSum.z * hit.dirSum.z );
	if( len < 1e-6f || speed <= 0.0f ) return p;
	p.velocity = PushVector( MakeVec3( hit.dirSum.x / len, hit.dirSum.y / len, hit.dirSum.z / len ), speed );
	p.yawSpeed = SpinFor( speed, hit.lateralSum / (float)hit.pellets );
	return p;
}
}
