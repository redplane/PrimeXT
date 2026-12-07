/*
tf_flashbang.cpp - Tactical Force P15ag: the flashbang rules, pure (see tf_flashbang.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_flashbang.h"
#include <math.h>

namespace tf_flashbang
{
namespace
{
float Clamp01( float v ) { return v > 0.0f ? ( v < 1.0f ? v : 1.0f ) : 0.0f; }	// NaN -> 0
float WallFactor( float wallU, float per01m )
{
	if( !( wallU > 0.0f ))
		return 1.0f;	// NaN, zero and negative: no wall
	return Clamp01( 1.0f - per01m * wallU / kStepU );
}
float Dot( const tf_grenade::V3 &a, const tf_grenade::V3 &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
}

float RangeFactor( float distance, float radius )
{
	if( !( radius > 0.0f ))
		return 0.0f;
	if( !( distance > 0.0f ))
		return 1.0f;	// NaN and negative: the centre
	return Clamp01( 1.0f - distance / radius );
}

float WallDamageFactor( float wallU ) { return WallFactor( wallU, kWallDamagePer01m ); }
float WallEarFactor( float wallU ) { return WallFactor( wallU, kWallEarPer01m ); }
float WallAfterimageFactor( bool eyeBlocked ) { return eyeBlocked ? 0.0f : 1.0f; }

float FacingFactor( const tf_grenade::V3 &f, const tf_grenade::V3 &e )
{
	if( Dot( f, f ) < 1e-8f || Dot( e, e ) < 1e-8f )
		return 1.0f;
	return Dot( f, e ) < 0.0f ? kFacingAwayFactor : 1.0f;
}

Strength StrengthFor( const tf_grenade::Def &d, const StrengthIn &in )
{
	Strength s;
	s.range = RangeFactor( in.distance, d.blastRadius );
	s.wallDamage = WallDamageFactor( in.wallU );
	s.wallEar = WallEarFactor( in.wallU );
	s.wallAfterimage = WallAfterimageFactor( in.eyeBlocked || in.wallU >= kMaxWallU );
	s.facing = FacingFactor( in.viewForward, in.eyeToBlast );
	s.afterimage = Clamp01( s.range * s.wallAfterimage * s.facing );
	s.tinnitus = Clamp01( s.range * s.wallEar );
	return s;
}

float Damage( const tf_grenade::Def &d, float distance, float wallU )
{
	const float v = d.maxDamage * RangeFactor( distance, d.blastRadius ) * WallDamageFactor( wallU );
	return v > 0.0f ? ( v < d.maxDamage ? v : d.maxDamage ) : 0.0f;
}

float EffectDuration( float strength, float effectTime )
{
	if( !( strength >= kMinStrength ) || !( effectTime > 0.0f ))
		return 0.0f;
	return ( strength > 1.0f ? 1.0f : strength ) * effectTime;
}

Overlay OverlayAt( float t, float strength, float effectTime )
{
	const float dur = EffectDuration( strength, effectTime );
	if( !( dur > 0.0f ) || !( t >= 0.0f ) || t >= dur )
		return { 0.0f, 0.0f };
	const float u = t / dur;
	Overlay o;
	o.white = u < kWhiteHold ? 1.0f : Clamp01( 1.0f - ( u - kWhiteHold ) / kWhiteFade );
	o.frame = u < kWhiteHold ? 1.0f : Clamp01( 1.0f - ( u - kWhiteHold ) / ( 1.0f - kWhiteHold ));
	return o;
}

float RingVolumeAt( float t, float strength, float effectTime )
{
	const float dur = EffectDuration( strength, effectTime );
	if( !( dur > 0.0f ) || !( t >= 0.0f ) || t >= dur )
		return 0.0f;
	return Clamp01( strength ) * ( 1.0f - t / dur );
}

unsigned char PackStrength( float s ) { return (unsigned char)floorf( Clamp01( s ) * 255.0f + 0.5f ); }
float UnpackStrength( unsigned char b ) { return (float)b / 255.0f; }

bool NewFlashWins( const Pending &running, float now, float newStrength, float effectTime )
{
	float left = running.startTime + EffectDuration( running.strength, running.effectTime ) - now;
	if( !( left > 0.0f ))
		left = 0.0f;
	return EffectDuration( newStrength, effectTime ) > left;
}

bool MuffleApplies( float tinnitus ) { return tinnitus >= kMuffleMinStrength; }
}
