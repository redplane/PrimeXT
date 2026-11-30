/*
tf_item_push.h - Tactical Force P13o: a shot pushes a weapon lying on the ground (pure, no engine types)
The server glue (server/tf_item_push_server.cpp) tests each bullet against the items, sums the pellets of one pull per item and
applies one capped push; the slide on the floor is player-style friction (FrictionStep). Everything here is plain math so the
client self-test can check it. Vec3 is a plain struct on purpose: this file does not depend on the engine vector class.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_item_push
{
struct Vec3 { float x, y, z; };
inline Vec3 MakeVec3( float x, float y, float z ) { Vec3 v = { x, y, z }; return v; }

const float kSpeedPerDamage = 2.5f;	// u/s per damage point (default of tf_item_push_scale)
const float kMaxSpeed = 200.0f;		// u/s, default of tf_item_push_maxspeed
const float kMaxScale = 10.0f;
const float kMaxMaxSpeed = 400.0f;
const float kFriction = 4.0f;		// 1/s, as the player sv_friction
const float kStopSpeed = 60.0f;		// u/s, below it the slide decelerates linearly
const float kWallDamp = 0.4f;
const float kGroundProbe = 4.0f;	// u
const float kHitHalfWidth = 12.0f;	// shot box half width, u
const float kHitBottom = -1.0f;		// shot box bottom, above the item origin
const float kHitTop = 8.0f;		// shot box top, above the item origin
const float kYawPerSpeed = 0.9f;	// deg/s per u/s of push at a full half width of lateral offset
const float kMaxYawSpeed = 180.0f;	// deg/s
const int kMaxItemsPerShot = 8;
const int kFallbackDamage = 30;
const float kWallRepeat = 0.2f;		// s, at most one bump sound per item per this time
const float kHitVolume = 0.5f;
const float kBumpVolume = 0.25f;
#define TF_ITEMPUSH_HIT_SOUND "debris/metal6.wav"
#define TF_ITEMPUSH_BUMP_SOUND "items/weapondrop1.wav"

float ClampScale( float scale );	// NaN / <= 0 -> 0; > kMaxScale -> kMaxScale
float ClampMaxSpeed( float speed );	// NaN / <= 0 -> 0; > kMaxMaxSpeed -> kMaxMaxSpeed

// The shot box of an item at `origin` (axis aligned, does not rotate with the model)
void ShotBox( const Vec3 &origin, Vec3 &mins, Vec3 &maxs );

// Slab test of the segment start..end against [mins, maxs]; true and tEnter in [0, 1] when it enters the box (a start inside gives 0).
// A zero length segment or a miss returns false.
bool SegmentHitsBox( const Vec3 &start, const Vec3 &end, const Vec3 &mins, const Vec3 &maxs, float &tEnter );

float PushSpeed( float damage, float scale, float maxSpeed );	// min( damage * scale, maxSpeed ); damage <= 0 or scale == 0 -> 0
Vec3 PushVector( const Vec3 &shotDir, float speed );		// horizontal part of the unit shot direction (not renormalised) * speed, z 0
Vec3 CombineVelocity( const Vec3 &velocity, const Vec3 &push, float maxSpeed );	// xy sum, length clamped, z 0

float LateralOffset( const Vec3 &shotStart, const Vec3 &shotDir, const Vec3 &itemOrigin );	// positive = centre left of the shot
float SpinFor( float speed, float lateral );	// deg/s, clamped to +-kMaxYawSpeed

float FrictionStep( float speed, float dt, float friction = kFriction, float stopSpeed = kStopSpeed );
float SlideDistance( float speed, float friction = kFriction, float stopSpeed = kStopSpeed );
Vec3 WallResponse( const Vec3 &velocity, const Vec3 &wallNormal );	// into-wall part removed, times kWallDamp, z 0

// Per shot (one FireBullets call): pellets that hit the same item add up to ONE push.
struct ShotHit { int key; float damage; Vec3 dirSum; float lateralSum; int pellets; };
struct ShotAccumulator { ShotHit hits[kMaxItemsPerShot]; int count; };
void Reset( ShotAccumulator &acc );
bool AddPellet( ShotAccumulator &acc, int key, float damage, const Vec3 &dir, float lateral );	// false = table full, pellet ignored
struct Push { Vec3 velocity; float yawSpeed; };
Push Resolve( const ShotHit &hit, float scale, float maxSpeed );

// Where the last slide of an item started (feeds the stop log only; not saved)
struct SlideState { Vec3 start; float startTime; float nextBump; bool active; };
}
