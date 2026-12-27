/*
tf_name_tags.cpp - Tactical Force P15ca.20: the pure rules of the overhead teammate names (see tf_name_tags.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_name_tags.h"
#include <math.h>
#include <string.h>

namespace tf_name_tags
{
static bool IsNaN( float v ) { return v != v; }

Viewer ViewerOf( tf_game_mode::Mode mode, bool multiplayer, int viewerTeam )
{
	if( !multiplayer || !tf_game_mode::HasTeams( mode )) return Viewer::None;
	if( viewerTeam == 1 || viewerTeam == 2 ) return Viewer::Teammates;
	return Viewer::Everyone;
}

bool SubjectOf( Viewer v, int viewerIndex, int viewerTeam, int subjectIndex, int subjectTeam, bool subjectAlive, bool subjectObserver )
{
	if( v == Viewer::None ) return false;
	if( subjectIndex == viewerIndex ) return false;
	if( !subjectAlive || subjectObserver ) return false;
	if( subjectTeam != 1 && subjectTeam != 2 ) return false;
	if( v == Viewer::Teammates ) return subjectTeam == viewerTeam;
	return true;
}

int HealthPercent( float health, float maxHealth )
{
	if( IsNaN( health ) || IsNaN( maxHealth )) return 1;
	if( maxHealth <= 0.0f ) maxHealth = 100.0f;
	const float p = ceilf( 100.0f * health / maxHealth );
	if( p < 1.0f ) return 1;
	if( p > 100.0f ) return 100;
	return (int)p;
}

int ArmourPercent( float armour, int cap )
{
	if( cap <= 0 || IsNaN( armour )) return 0;
	const float p = floorf( 100.0f * armour / (float)cap + 0.5f );
	if( p < 0.0f ) return 0;
	if( p > 100.0f ) return 100;
	return (int)p;
}

static int SortedIndexes( const List &l, Entry *out )
{
	int n = l.n < 0 ? 0 : ( l.n > kMaxSubjects ? kMaxSubjects : l.n );
	for( int i = 0; i < n; i++ )
	{
		int j = i;
		while( j > 0 && out[j - 1].index > l.e[i].index ) { out[j] = out[j - 1]; j--; }
		out[j] = l.e[i];
	}
	return n;
}

Change Compare( const List &sent, const List &now )
{
	Entry a[kMaxSubjects], b[kMaxSubjects];
	const int na = SortedIndexes( sent, a ), nb = SortedIndexes( now, b );
	if( na != nb ) return Change::Set;
	for( int i = 0; i < na; i++ )
		if( a[i].index != b[i].index ) return Change::Set;
	for( int i = 0; i < na; i++ )
		if( a[i].health != b[i].health || a[i].armour != b[i].armour ) return Change::Values;
	return Change::None;
}

bool SendDue( Change c, float now, float lastSent )
{
	if( c == Change::Set ) return true;
	if( c == Change::Values ) return now - lastSent >= kValueResendGap;
	return false;
}

int Encode( const List &l, unsigned char *out, int outSize )
{
	if( !out || outSize < 1 ) return 0;
	int n = l.n < 0 ? 0 : ( l.n > kMaxSubjects ? kMaxSubjects : l.n );
	const int fit = ( outSize - 1 ) / 3;
	if( n > fit ) n = fit;
	out[0] = (unsigned char)n;
	for( int i = 0; i < n; i++ )
	{
		out[1 + 3 * i] = l.e[i].index;
		out[2 + 3 * i] = l.e[i].health;
		out[3 + 3 * i] = l.e[i].armour;
	}
	return 1 + 3 * n;
}

bool Decode( const unsigned char *in, int size, List &out )
{
	out.n = 0;
	if( !in || size < 1 ) return false;
	const int n = in[0];
	if( n > kMaxSubjects || size < 1 + 3 * n ) return false;
	for( int i = 0; i < n; i++ )
	{
		const unsigned char idx = in[1 + 3 * i], h = in[2 + 3 * i], a = in[3 + 3 * i];
		if( idx < 1 || idx > kMaxSubjects || h < 1 || h > 100 || a > 100 ) return false;
		out.e[i].index = idx; out.e[i].health = h; out.e[i].armour = a;
	}
	out.n = n;
	return true;
}

static int RoundI16( float v )
{
	if( !( v == v )) return 0;
	if( v >= 32767.0f ) return 32767;
	if( v <= -32767.0f ) return -32767;
	return (int)floorf( v + 0.5f );
}

int EncodePos( const PosList &l, unsigned char *out, int outSize )
{
	if( !out || outSize < 1 ) return 0;
	int n = l.n < 0 ? 0 : ( l.n > kMaxPos ? kMaxPos : l.n );
	if( 1 + kPosBytes * n > outSize ) n = ( outSize - 1 ) / kPosBytes;
	out[0] = (unsigned char)n;
	for( int i = 0; i < n; i++ )
	{
		unsigned char *o = out + 1 + kPosBytes * i;
		const Pos &p = l.p[i];
		const int v[3] = { RoundI16( p.x ), RoundI16( p.y ), RoundI16( p.z ) };
		o[0] = p.index; o[1] = p.ducking ? 1 : 0;
		for( int k = 0; k < 3; k++ )
		{
			const unsigned short u = (unsigned short)(short)v[k];
			o[2 + 2 * k] = (unsigned char)( u & 0xFF );
			o[3 + 2 * k] = (unsigned char)( u >> 8 );
		}
	}
	return 1 + kPosBytes * n;
}

bool DecodePos( const unsigned char *in, int size, PosList &out )
{
	out.n = 0;
	if( !in || size < 1 ) return false;
	const int n = in[0];
	if( n > kMaxPos || size != 1 + kPosBytes * n ) return false;
	for( int i = 0; i < n; i++ )
	{
		const unsigned char *o = in + 1 + kPosBytes * i;
		if( o[0] < 1 || o[0] > kMaxSubjects ) return false;
		float v[3];
		for( int k = 0; k < 3; k++ )
			v[k] = (float)(short)(unsigned short)( o[2 + 2 * k] | ( o[3 + 2 * k] << 8 ));
		out.p[i].index = o[0]; out.p[i].ducking = ( o[1] & 1 ) != 0;
		out.p[i].x = v[0]; out.p[i].y = v[1]; out.p[i].z = v[2];
	}
	out.n = n;
	return true;
}

bool HiddenPosFor( bool matchOn, bool viewerRebel, bool viewerIsBot, bool subjectGhost, bool inTagList, bool isSelf, bool isWatched, float dist )
{
	if( !matchOn || !viewerRebel || viewerIsBot || !subjectGhost || !inTagList || isSelf || isWatched ) return false;
	return !IsNaN( dist ) && dist <= kMaxRangeU + kPosMarginU;
}

void PushPos( PosTrack &t, const Pos &p, float now )
{
	if( t.hasB ) { t.a = t.b; t.tA = t.tB; t.hasA = true; }
	t.b = p; t.tB = now; t.hasB = true;
}

bool PosAt( const PosTrack &t, float now, float out[3], bool &ducking )
{
	if( !t.hasB || IsNaN( now ) || now - t.tB > kPosStale ) return false;
	ducking = t.b.ducking;
	const float q = now - kPosDelay;
	float f = 1.0f;
	if( t.hasA )
	{
		const float span = t.tB - t.tA;
		f = span > 0.0f ? ( q - t.tA ) / span : 1.0f;
		f = f < 0.0f ? 0.0f : ( f > 1.0f ? 1.0f : f );
	}
	const Pos &a = t.hasA ? t.a : t.b;
	out[0] = a.x + ( t.b.x - a.x ) * f;
	out[1] = a.y + ( t.b.y - a.y ) * f;
	out[2] = a.z + ( t.b.z - a.z ) * f;
	return true;
}

const char *SkipName( Skip s )
{
	switch( s )
	{
	case Skip::None: return "none";
	case Skip::Self: return "self";
	case Skip::Watched: return "watched";
	case Skip::NotInPacket: return "not-in-packet";
	case Skip::NoDraw: return "nodraw";
	case Skip::ShadowOnly: return "shadow-only";
	case Skip::Spectator: return "spectator";
	case Skip::NoTeam: return "no-team";
	case Skip::BehindCamera: return "behind-camera";
	case Skip::OffScreen: return "off-screen";
	case Skip::TooFar: return "too-far";
	case Skip::Blocked: return "blocked";
	}
	return "?";
}

Skip Classify( const Candidate &c )
{
	if( c.index == c.localIndex ) return Skip::Self;
	if( c.cameraOnly ) return Skip::Watched;	// P15cg.2: the hidden ghost this spectator's camera follows: the spectator bar names him, no tag over the camera
	if( c.watchedIndex > 0 && c.index == c.watchedIndex ) return Skip::Watched;
	if( !c.inPacket ) return Skip::NotInPacket;
	if( c.noDraw ) return Skip::NoDraw;
	if( c.shadowOnly ) return Skip::ShadowOnly;
	if( c.spectator ) return Skip::Spectator;
	if( !c.hasTeamColour ) return Skip::NoTeam;
	if( c.behindCamera ) return Skip::BehindCamera;
	if( !c.labelOnScreen ) return Skip::OffScreen;
	if( IsNaN( c.distance ) || c.distance > kMaxRangeU ) return Skip::TooFar;
	if( !c.traceClear ) return Skip::Blocked;
	return Skip::None;
}

bool HudAllows( bool hudDraw, bool hideAll, bool intermission, bool killcam, bool scope, float flashWhite, int mode, int maxClients )
{
	if( !hudDraw || hideAll || intermission || killcam || scope ) return false;
	if( flashWhite > 0.0f ) return false;
	if( maxClients <= 1 ) return false;
	if( mode < 0 || mode > (int)tf_game_mode::Mode::HostageRescue ) return false;	// P15cm.1: 7 is a team mode too
	return tf_game_mode::HasTeams( (tf_game_mode::Mode)mode );
}

float AnchorHeight( bool ducking ) { return ducking ? kTagHeightDuck : kTagHeightStand; }
float HeadHeight( bool ducking ) { return ducking ? kHeadDuck : kHeadStand; }

Layout Place( float anchorX, float anchorY, int nameW, int nameH, int screenW, int screenH )
{
	Layout l;
	const int ax = (int)floorf( anchorX ), ay = (int)floorf( anchorY );
	l.width = nameW > kBarWidthPx ? nameW : kBarWidthPx;
	l.armourY = ay - kGapAnchorPx - kArmourBarPx;
	l.healthY = l.armourY - kGapBarsPx - kHealthBarPx;
	l.nameY = l.healthY - kGapNamePx - nameH;
	l.nameX = ax - nameW / 2;
	l.barX = ax - kBarWidthPx / 2;
	l.height = ( ay - kGapAnchorPx ) - l.nameY;
	const int left = ax - l.width / 2, right = left + l.width, top = l.nameY, bottom = ay - kGapAnchorPx;
	l.onScreen = left >= 0 && right <= screenW && top >= 0 && bottom <= screenH;
	return l;
}

int FilledPx( int percent, int barW )
{
	if( percent <= 0 || barW <= 0 ) return 0;
	if( percent >= 100 ) return barW;
	return ( percent * barW + 50 ) / 100;
}

static bool IsContinuation( unsigned char c ) { return ( c & 0xC0 ) == 0x80; }

void CleanName( const char *in, char *out, int outSize, int maxPx, MeasureFn measure )
{
	if( !out || outSize < 1 ) return;
	out[0] = 0;
	if( !in ) return;
	int n = 0;
	for( const unsigned char *p = (const unsigned char *)in; *p && n < outSize - 1; p++ )
	{
		if( *p < 0x20 || *p == 0x7F ) continue;
		if( *p == '^' && p[1] >= '0' && p[1] <= '9' ) { p++; continue; }
		out[n++] = (char)*p;
	}
	out[n] = 0;
	while( n > 0 && out[n - 1] == ' ' ) out[--n] = 0;
	if( !measure || n == 0 || measure( out ) <= maxPx ) return;

	// cut back one code point at a time until the text plus "..." fits
	for( ;; )
	{
		int cut = n - 1;
		while( cut > 0 && IsContinuation( (unsigned char)out[cut] )) cut--;
		if( cut < 0 ) cut = 0;
		n = cut;
		out[n] = 0;
		char probe[512];
		if( n + 3 < (int)sizeof( probe ) && n + 3 < outSize )
		{
			memcpy( probe, out, n );
			memcpy( probe + n, "...", 4 );
			if( measure( probe ) <= maxPx || n == 0 )
			{
				memcpy( out + n, "...", 4 );
				return;
			}
		}
		else if( n == 0 ) return;
	}
}
}
