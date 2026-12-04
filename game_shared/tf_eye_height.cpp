/*
tf_eye_height.cpp - Tactical Force P15z: the pure eye height rules (see tf_eye_height.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_eye_height.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

namespace tf_eye
{
static bool IsFinite( float v ) { return v == v && v - v == 0.0f; }

Heights Stock( void )
{
	Heights h;
	h.h[kStand] = kStockStand;
	h.h[kDuck] = kStockDuck;
	h.h[kSwim] = kStockStand;
	h.h[kJump] = kStockStand;
	return h;
}

const char *StateName( int s )
{
	switch( s )
	{
	case kStand: return "stand";
	case kDuck: return "duck";
	case kSwim: return "swim";
	case kJump: return "jump";
	}
	return "?";
}

float StockFor( int s ) { return s == kDuck ? kStockDuck : kStockStand; }
float HullTop( int s ) { return s == kDuck ? kDuckHullTop : kStandHullTop; }
float HullBottom( int s ) { return s == kDuck ? kDuckHullBottom : kStandHullBottom; }

float Quantize( float z )
{
	if( !IsFinite( z )) return z;
	return floorf( z * 4.0f + 0.5f ) / 4.0f;
}

float ApplyHullRule( int s, float rawZ, bool computed, Verdict *verdict )
{
	Verdict v;
	float out;
	if( !computed || !IsFinite( rawZ )) { v = Verdict::Missing; out = StockFor( s ); }
	else if( rawZ > HullTop( s )) { v = Verdict::Hull; out = StockFor( s ); }
	else if( rawZ <= HullBottom( s )) { v = Verdict::Below; out = StockFor( s ); }
	else { v = Verdict::Eye; out = Quantize( rawZ ); }
	if( verdict ) *verdict = v;
	return out;
}

const char *VerdictName( Verdict v )
{
	switch( v )
	{
	case Verdict::Eye: return "eye";
	case Verdict::Hull: return "hull";
	case Verdict::Below: return "below";
	case Verdict::Missing: return "missing";
	}
	return "?";
}

int Format( const Heights &h, char *out, int outSize )
{
	if( !out || outSize <= 0 ) return 0;
	int n = snprintf( out, (size_t)outSize, "%g,%g,%g,%g", (double)h.h[0], (double)h.h[1], (double)h.h[2], (double)h.h[3] );
	if( n <= 0 || n >= outSize ) { out[0] = '\0'; return 0; }
	return n;
}

bool Parse( const char *text, Heights *out )
{
	if( !text || !out ) return false;
	Heights r;
	const char *p = text;
	for( int i = 0; i < kStateCount; i++ )
	{
		char *end = NULL;
		double d = strtod( p, &end );
		if( end == p ) return false;
		float f = (float)d;
		if( !IsFinite( f ) || !( f > HullBottom( i )) || !( f <= HullTop( i ))) return false;
		r.h[i] = f;
		p = end;
		if( i < kStateCount - 1 )
		{
			if( *p != ',' ) return false;
			p++;
		}
	}
	if( *p != '\0' ) return false;
	*out = r;
	return true;
}

bool PickState( const MoveInput &in, int *state )
{
	if( in.dead || in.noMove || in.inDuckBlend ) return false;
	if( state )
	{
		if( in.ducking ) *state = kDuck;
		else *state = NonDuckState( in );
	}
	return true;
}

int NonDuckState( const MoveInput &in )
{
	if( in.onLadderOrNoclip ) return kStand;
	if( in.inWater ) return kSwim;
	if( !in.onGround ) return kJump;
	return kStand;
}

float Approach( float current, float target, int msec )
{
	if( msec <= 0 ) return current;
	float step = (float)msec * kApproachPerMsec;
	if( current < target )
	{
		float v = current + step;
		return v > target ? target : v;
	}
	if( current > target )
	{
		float v = current - step;
		return v < target ? target : v;
	}
	return current;
}

float DuckBlend( const Heights &h, int startState, float fraction )
{
	if( startState < 0 || startState >= kStateCount ) startState = kStand;
	return ( h.h[kDuck] - kDuckOriginShift ) * fraction + h.h[startState] * ( 1.0f - fraction );
}
}
