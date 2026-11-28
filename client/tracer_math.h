/*
tracer_math.h - Tactical Force P11e: pure helpers of the bullet tracer (no engine calls, no weapon ids)
Where the tracer starts (the muzzle the player sees), how long it is, and where it ends (the impact point).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "vector.h"
#include "matrix.h"
#include <math.h>

namespace tf_tracer
{

constexpr float kTracerStartOffset = 32.0f;	// units in front of the muzzle where the tracer first appears (OQ-E2)
constexpr float kTracerLength = 64.0f;		// visible streak length in units (today's engine default is about 480)
constexpr float kTracerSpeed = 6000.0f;		// u/s, the engine default, so the travel time is unchanged
constexpr float kMinTravel = 16.0f;		// no tracer when less than this is left after the start offset
constexpr int kMaxMuzzleAgeFrames = 2;		// a muzzle position older than this (rendered frames) is stale
constexpr float kEngineTracerWindow = 0.1f;	// the engine draws speed * ramp * min( lifeLeft, 0.1 ) units of streak

struct TracerParams { float startOffset, length, speed; };

inline bool IsFinite( float v ) { return v == v && v - v == 0.0f; }

// Clamps live cvar values: offset 0..256, speed 1000..20000, length 8..600 and never more than speed * 0.1.
// A non-finite value (NaN, infinity, a non-numeric string read as NaN) falls back to the default.
inline TracerParams SanitizeTracerParams( float startOffset, float length, float speed )
{
	TracerParams p;
	p.startOffset = IsFinite( startOffset ) ? startOffset : kTracerStartOffset;
	p.length = IsFinite( length ) ? length : kTracerLength;
	p.speed = IsFinite( speed ) ? speed : kTracerSpeed;

	if( p.startOffset < 0.0f ) p.startOffset = 0.0f;
	if( p.startOffset > 256.0f ) p.startOffset = 256.0f;
	if( p.speed < 1000.0f ) p.speed = 1000.0f;
	if( p.speed > 20000.0f ) p.speed = 20000.0f;
	if( p.length < 8.0f ) p.length = 8.0f;
	if( p.length > 600.0f ) p.length = 600.0f;
	const float cap = p.speed * kEngineTracerWindow;
	if( p.length > cap ) p.length = cap;
	return p;
}

enum class MuzzleSource { ViewModel, WeaponModel, EyeFallback };

// A negative age means "never computed" and counts as stale.
inline MuzzleSource ChooseMuzzleSource( bool isLocalShooter, bool thirdPerson, int viewModelAgeFrames, int weaponModelAgeFrames,
	int maxAgeFrames = kMaxMuzzleAgeFrames )
{
	const bool vmFresh = viewModelAgeFrames >= 0 && viewModelAgeFrames <= maxAgeFrames;
	const bool wmFresh = weaponModelAgeFrames >= 0 && weaponModelAgeFrames <= maxAgeFrames;

	if( isLocalShooter && !thirdPerson && vmFresh )
		return MuzzleSource::ViewModel;
	if( wmFresh )
		return MuzzleSource::WeaponModel;
	return MuzzleSource::EyeFallback;
}

// components of a world point along the view's forward, right and up axes, from the view origin
inline Vector ViewRelative( const Vector &world, const Vector &viewOrigin, const Vector &forward, const Vector &right, const Vector &up )
{
	const Vector d = world - viewOrigin;
	return Vector( DotProduct( d, forward ), DotProduct( d, right ), DotProduct( d, up ));
}

inline Vector FromViewRelative( const Vector &rel, const Vector &viewOrigin, const Vector &forward, const Vector &right, const Vector &up )
{
	return viewOrigin + forward * rel.x + right * rel.y + up * rel.z;
}

// Used when no muzzle position is available: near the shooter's right hand, in front of the eye, in camera axes.
inline Vector EyeFallbackMuzzle( const Vector &eye, const Vector &forward, const Vector &right, const Vector &up, bool leftHanded )
{
	return eye + right * ( leftHanded ? -4.0f : 4.0f ) + up * -4.0f + forward * 16.0f;
}

struct TracerSpec { bool draw; Vector start; Vector vel; float life; float lengthFactor; };

// The tracer flies from muzzle + startOffset along the line to the impact point. The drawn streak is
// speed * lengthFactor * 0.1 = length units while more than 0.1 s of life is left; lengthFactor <= 1 keeps the front
// of the streak behind the impact point (it never travels past it).
inline TracerSpec ComputeTracer( const Vector &muzzle, const Vector &impact, const TracerParams &p )
{
	TracerSpec t;
	t.draw = false;
	t.start = muzzle;
	t.vel = Vector( 0, 0, 0 );
	t.life = 0.0f;
	t.lengthFactor = 0.0f;

	const Vector delta = impact - muzzle;
	const float d = delta.Length();
	if( !( d > 0.0f ))
		return t;

	const float remaining = d - p.startOffset;
	if( remaining < kMinTravel )
		return t;

	const Vector dir = delta * ( 1.0f / d );
	t.draw = true;
	t.start = muzzle + dir * p.startOffset;
	t.vel = dir * p.speed;
	t.life = remaining / p.speed;
	float factor = p.length / ( p.speed * kEngineTracerWindow );
	t.lengthFactor = factor > 1.0f ? 1.0f : factor;
	return t;
}

}
