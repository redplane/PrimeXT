/*
tf_sprint_fx.cpp - Tactical Force P15cr.1: the zombie sprint's screen effect (pure)
*/
#include "tf_sprint_fx.h"
#include <math.h>

namespace tf_sprint_fx
{
namespace
{
constexpr float kTwoPi = 6.28318530718f;

float Clamp01( float v )
{
	return v < 0.0f ? 0.0f : ( v > 1.0f ? 1.0f : v );
}

// a small deterministic hash of ( streak, cycle ) in 0..1
float Hash( unsigned a, unsigned b )
{
	unsigned h = a * 2654435761u ^ ( b + 0x9e3779b9u ) * 2246822519u;
	h ^= h >> 15;
	h *= 2654435761u;
	h ^= h >> 13;
	return (float)( h & 0xFFFFFFu ) / 16777216.0f;
}
}

float Smoothstep( float level )
{
	const float t = Clamp01( level );
	return t * t * ( 3.0f - 2.0f * t );
}

float Level( const Ramp &r, float now )
{
	if( !( now == now ))
		return 0.0f;
	if( r.changedAt < 0.0f )
		return r.on ? 1.0f : 0.0f;
	float dt = now - r.changedAt;
	if( dt < 0.0f )
		dt = 0.0f;
	return r.on ? Clamp01( r.levelAtChange + dt / kRampInS ) : Clamp01( r.levelAtChange - dt / kRampOutS );
}

void Note( Ramp &r, bool on, float now )
{
	if( !( now == now ) || on == r.on )
		return;
	r.levelAtChange = Level( r, now );
	r.on = on;
	r.changedAt = now;
}

float FovAdd( const Ramp &r, float now )
{
	return kWidenDeg * Smoothstep( Level( r, now ));
}

Streak StreakAt( int i, float now, float level, float aspect )
{
	( void )aspect;
	Streak s = { 0.5f, 0.5f, 0.5f, 0.5f, 0.0f };
	if( i < 0 || i >= kStreakCount || !( now == now ) || !( level > 0.0f ))
		return s;
	const float phase = Hash( (unsigned)i, 7u );	// each streak has its own place in the cycle
	const float cyc = now / kStreakLifeS + phase;
	const float whole = floorf( cyc );
	const float t = cyc - whole;	// 0..1 along the life
	// the direction: the streak's own sector of the circle plus a jitter that changes every cycle, so the streaks keep moving around the edge
	const float angle = ( ( (float)i + Hash( (unsigned)i, (unsigned)(int)whole ) ) / (float)kStreakCount ) * kTwoPi;
	const float head = kBandInner + ( kBandOuter - kBandInner ) * t;
	float tail = head - kStreakLength;
	if( tail < kBandInner )
		tail = kBandInner;
	const float c = cosf( angle ), sn = sinf( angle );
	s.x0 = 0.5f + tail * c * 0.5f;
	s.y0 = 0.5f + tail * sn * 0.5f;
	s.x1 = 0.5f + head * c * 0.5f;
	s.y1 = 0.5f + head * sn * 0.5f;
	const float fade = sinf( 3.14159265f * t );	// in and out, so a restart never pops
	s.alpha = kStreakAlpha * Clamp01( level ) * ( fade < 0.0f ? 0.0f : fade );
	return s;
}
}
