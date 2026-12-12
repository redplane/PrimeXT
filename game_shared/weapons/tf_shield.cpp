/*
tf_shield.cpp - Tactical Force P15az.6: see tf_shield.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_shield.h"
#include <math.h>

namespace tf_shield
{
int ReduceDamage( int damage, int reduction )
{
	if( damage < 0 ) damage = 0;
	if( reduction < 0 ) reduction = 0;
	return damage <= reduction ? 0 : damage - reduction;
}

void Concat( const float p[4][3], const float l[4][3], float out[4][3] )
{
	float r[4][3];
	for( int i = 0; i < 4; i++ )
		for( int k = 0; k < 3; k++ )
			r[i][k] = l[i][0] * p[0][k] + l[i][1] * p[1][k] + l[i][2] * p[2][k] + ( i == 3 ? p[3][k] : 0.0f );
	for( int i = 0; i < 4; i++ )
		for( int k = 0; k < 3; k++ )
			out[i][k] = r[i][k];
}

void FromOriginAngles( const float origin[3], const float angles[3], float out[4][3] )
{
	const float d2r = 3.14159265358979f / 180.0f;
	const float sy = sinf( angles[1] * d2r ), cy = cosf( angles[1] * d2r );
	const float sp = sinf( angles[0] * d2r ), cp = cosf( angles[0] * d2r );
	const float sr = sinf( angles[2] * d2r ), cr = cosf( angles[2] * d2r );
	out[0][0] = cp * cy;			out[0][1] = cp * sy;			out[0][2] = -sp;
	out[1][0] = sr * sp * cy - cr * sy;	out[1][1] = sr * sp * sy + cr * cy;	out[1][2] = sr * cp;
	out[2][0] = cr * sp * cy + sr * sy;	out[2][1] = cr * sp * sy - sr * cy;	out[2][2] = cr * cp;
	out[3][0] = origin[0]; out[3][1] = origin[1]; out[3][2] = origin[2];
}

void InvertRigid( const float m[4][3], float out[4][3] )
{
	float r[4][3];
	for( int i = 0; i < 3; i++ )
		for( int k = 0; k < 3; k++ )
			r[i][k] = m[k][i];	// transpose of the rotation
	for( int k = 0; k < 3; k++ )
		r[3][k] = -( m[3][0] * r[0][k] + m[3][1] * r[1][k] + m[3][2] * r[2][k] );
	for( int i = 0; i < 4; i++ )
		for( int k = 0; k < 3; k++ )
			out[i][k] = r[i][k];
}

void TransformPoint( const float m[4][3], const float p[3], float out[3] )
{
	float r[3];
	for( int k = 0; k < 3; k++ )
		r[k] = p[0] * m[0][k] + p[1] * m[1][k] + p[2] * m[2][k] + m[3][k];
	for( int k = 0; k < 3; k++ )
		out[k] = r[k];
}

Box BoxFromBone( const float bone[4][3], const float mins[3], const float maxs[3] )
{
	Box b;
	const float mid[3] = { 0.5f * ( mins[0] + maxs[0] ), 0.5f * ( mins[1] + maxs[1] ), 0.5f * ( mins[2] + maxs[2] ) };
	TransformPoint( bone, mid, b.centre );
	for( int i = 0; i < 3; i++ )
	{
		b.half[i] = 0.5f * fabsf( maxs[i] - mins[i] );
		for( int k = 0; k < 3; k++ )
			b.axis[i][k] = bone[i][k];
	}
	return b;
}

void BoxCorner( const Box &b, int corner, float out[3] )
{
	for( int k = 0; k < 3; k++ )
	{
		out[k] = b.centre[k];
		for( int i = 0; i < 3; i++ )
			out[k] += ((( corner >> i ) & 1 ) ? 1.0f : -1.0f ) * b.half[i] * b.axis[i][k];
	}
}

bool SegmentHitsBox( const Box &b, const float start[3], const float end[3], float &fraction )
{
	// the segment in the box frame
	float s[3], d[3];
	const float rs[3] = { start[0] - b.centre[0], start[1] - b.centre[1], start[2] - b.centre[2] };
	const float rd[3] = { end[0] - start[0], end[1] - start[1], end[2] - start[2] };
	for( int i = 0; i < 3; i++ )
	{
		const float *a = b.axis[i];
		s[i] = rs[0] * a[0] + rs[1] * a[1] + rs[2] * a[2];
		d[i] = rd[0] * a[0] + rd[1] * a[1] + rd[2] * a[2];
	}
	float t0 = 0.0f, t1 = 1.0f;
	for( int i = 0; i < 3; i++ )
	{
		const float h = b.half[i];
		if( fabsf( d[i] ) < 1e-9f )
		{
			if( s[i] < -h || s[i] > h )
				return false;	// parallel to the slab and outside it
			continue;
		}
		float ta = ( -h - s[i] ) / d[i], tb = ( h - s[i] ) / d[i];
		if( ta > tb ) { const float t = ta; ta = tb; tb = t; }
		if( ta > t0 ) t0 = ta;
		if( tb < t1 ) t1 = tb;
		if( t0 > t1 )
			return false;
	}
	fraction = t0;
	return true;
}

Carry CarryOf( bool alive, bool carries, bool active )
{
	if( !alive || !carries )
		return Carry::None;
	return active ? Carry::InHand : Carry::OnBack;
}

const char *CarryName( Carry c )
{
	switch( c )
	{
	case Carry::InHand: return "hand";
	case Carry::OnBack: return "back";
	default: return "none";
	}
}

const char *KindName( Kind k )
{
	switch( k )
	{
	case Kind::Melee: return "melee";
	case Kind::Blast: return "blast";
	default: return "bullet";
	}
}

bool HookReduces( int bits, int dmgBullet, int dmgSlash, int dmgClub, int dmgBlast )
{
	if( bits & dmgBullet )
		return false;
	return ( bits & ( dmgSlash | dmgClub | dmgBlast )) != 0;
}

Kind HookKind( int bits, int dmgBlast )
{
	return ( bits & dmgBlast ) ? Kind::Blast : Kind::Melee;
}
}
