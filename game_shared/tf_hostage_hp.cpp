/*
tf_hostage_hp.cpp - Tactical Force P15cu.1: the pure rules of the hostage health bar (see tf_hostage_hp.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_hp.h"
#include "tf_hostage_control.h"
#include "tf_name_tags.h"
#include <math.h>

namespace tf_hostage_hp
{
LedTeam LedTeamOf( int control, bool following )
{
	if( !following ) return LedTeam::None;
	if( control == (int)tf_hostage_control::Control::LedByRebel ) return LedTeam::Rebels;
	if( control == (int)tf_hostage_control::Control::LedBySf ) return LedTeam::SpecialForce;
	return LedTeam::None;
}

bool Shows( int viewer, int viewerTeam, LedTeam led )
{
	if( led == LedTeam::None ) return false;
	if( viewer == 2 ) return true;
	if( viewer == 1 ) return viewerTeam == (int)led;
	return false;
}

static int Sorted( const List &l, Entry *out )
{
	const int n = l.n < 0 ? 0 : ( l.n > kMaxHostages ? kMaxHostages : l.n );
	for( int i = 0; i < n; i++ )
	{
		int j = i;
		while( j > 0 && out[j - 1].ent > l.e[i].ent ) { out[j] = out[j - 1]; j--; }
		out[j] = l.e[i];
	}
	return n;
}

int Compare( const List &sent, const List &now )
{
	Entry a[kMaxHostages], b[kMaxHostages];
	const int na = Sorted( sent, a ), nb = Sorted( now, b );
	if( na != nb ) return 2;
	for( int i = 0; i < na; i++ )
		if( a[i].ent != b[i].ent ) return 2;
	for( int i = 0; i < na; i++ )
		if( a[i].health != b[i].health ) return 1;
	return 0;
}

int Encode( const List &l, unsigned char *out, int outSize )
{
	if( !out || outSize < 1 ) return 0;
	int n = l.n < 0 ? 0 : ( l.n > kMaxHostages ? kMaxHostages : l.n );
	const int fit = ( outSize - 1 ) / 3;
	if( n > fit ) n = fit;
	out[0] = (unsigned char)n;
	for( int i = 0; i < n; i++ )
	{
		out[1 + 3 * i] = (unsigned char)( l.e[i].ent & 0xFF );
		out[2 + 3 * i] = (unsigned char)( l.e[i].ent >> 8 );
		out[3 + 3 * i] = l.e[i].health;
	}
	return 1 + 3 * n;
}

bool Decode( const unsigned char *in, int size, List &out )
{
	out.n = 0;
	if( !in || size < 1 ) return false;
	const int n = in[0];
	if( n > kMaxHostages || size != 1 + 3 * n ) return false;
	for( int i = 0; i < n; i++ )
	{
		const int ent = in[1 + 3 * i] | ( in[2 + 3 * i] << 8 );
		const int h = in[3 + 3 * i];
		if( ent < 1 || h < 1 || h > 100 ) return false;
		out.e[i].ent = (unsigned short)ent; out.e[i].health = (unsigned char)h;
	}
	out.n = n;
	return true;
}

float AnchorHeight( float top, bool ducked )
{
	if( !( top > 0.0f )) top = ducked ? kDuckTopU : kStandTopU;	// also NaN
	return top + kAnchorAboveU;
}

float HeadHeight( float top, bool ducked )
{
	if( !( top > 0.0f )) top = ducked ? kDuckTopU : kStandTopU;
	return top - kHeadBelowTopU;
}

BarBox PlaceBar( float anchorX, float anchorY, int screenW, int screenH )
{
	BarBox b;
	b.w = tf_name_tags::kBarWidthPx; b.h = tf_name_tags::kHealthBarPx;
	const bool finite = anchorX == anchorX && anchorY == anchorY && fabsf( anchorX ) < 1.0e6f && fabsf( anchorY ) < 1.0e6f;
	b.x = finite ? (int)floorf( anchorX + 0.5f ) - b.w / 2 : 0;
	b.y = finite ? (int)floorf( anchorY + 0.5f ) - tf_name_tags::kGapAnchorPx - b.h : 0;
	b.onScreen = finite && b.x - 1 >= 0 && b.y - 1 >= 0 && b.x + b.w + 1 <= screenW && b.y + b.h + 1 <= screenH;
	return b;
}
}
