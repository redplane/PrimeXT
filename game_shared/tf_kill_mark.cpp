/*
tf_kill_mark.cpp - Tactical Force P15ca.6: the pure rules of the kill mark (see tf_kill_mark.h)
*/
#include "tf_kill_mark.h"
#include <math.h>
#include <string.h>

namespace tf_kill_mark
{
namespace
{
struct Row { const char *name; const char *path; };

const Row kRows[(int)Mark::Count] =
{
	{ "none", "" },
	{ "kill_1", "gfx/icons/killmarks/kill_1.tga" },
	{ "kill_2", "gfx/icons/killmarks/kill_2.tga" },
	{ "kill_3", "gfx/icons/killmarks/kill_3.tga" },
	{ "kill_4", "gfx/icons/killmarks/kill_4.tga" },
	{ "kill_5", "gfx/icons/killmarks/kill_5.tga" },
	{ "kill_6", "gfx/icons/killmarks/kill_6.tga" },
	{ "kill_7", "gfx/icons/killmarks/kill_7.tga" },
	{ "kill_8", "gfx/icons/killmarks/kill_8.tga" },
	{ "headshot", "gfx/icons/killmarks/headshot.tga" },
	{ "knife_kill", "gfx/icons/killmarks/knife_kill.tga" },
	{ "grenade_kill", "gfx/icons/killmarks/grenade_kill.tga" },
	{ "first_kill", "gfx/icons/killmarks/first_kill.tga" },
	{ "last_kill", "gfx/icons/killmarks/last_kill.tga" },
	{ "revenge", "gfx/icons/killmarks/revenge.tga" },
	{ "set_c4", "gfx/icons/killmarks/set_c4.tga" },
	{ "defused_c4", "gfx/icons/killmarks/defused_c4.tga" },
};

bool EqualNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
	{
		const char x = ( *a >= 'A' && *a <= 'Z' ) ? (char)( *a + 32 ) : *a;
		const char y = ( *b >= 'A' && *b <= 'Z' ) ? (char)( *b + 32 ) : *b;
		if( x != y )
			return false;
	}
	return *a == *b;
}
}

void OnSpawn( PlayerState &s )
{
	s.level = -1;
}

void OnKilledBy( PlayerState &victim, int killerIndex )
{
	victim.level = -1;
	victim.lastKilledBy = killerIndex > 0 ? killerIndex : 0;
}

Mark OnKill( PlayerState &s, const KillFacts &k )
{
	if( k.suicide )
	{
		s.level = -1;
		return Mark::None;
	}
	if( k.teamKill )
		return Mark::None;

	if( k.now < s.lastKillTime || !( k.now - s.lastKillTime < kStreakWindow ))	// 8.0 s exactly, a clock that jumped back, or NaN: a new streak
		s.level = -1;
	s.lastKillTime = k.now;
	s.level++;
	int shown = s.level;
	if( shown >= kStreakLevels )	// the ninth kill: image 1 again and a new streak
		shown = s.level = 0;

	const bool revenge = k.victimIndex > 0 && k.victimIndex == s.lastKilledBy;
	if( revenge )
		s.lastKilledBy = 0;

	if( k.firstKill )
		return Mark::FirstKill;
	if( k.lastKill )
		return Mark::LastKill;
	if( revenge )
		return Mark::Revenge;
	if( k.headshot )
		return Mark::Headshot;
	if( shown == 0 && k.knife )
		return Mark::Knife;
	if( shown == 0 && k.grenade )
		return Mark::Grenade;
	return (Mark)( (int)Mark::Kill1 + shown );
}

const char *ImagePath( Mark m )
{
	const int i = (int)m;
	return ( i > 0 && i < (int)Mark::Count ) ? kRows[i].path : "";
}

bool NpcKillCounts( const char *classname )
{
	return !( classname && !strcmp( classname, "hostage_entity" ));
}

const char *Name( Mark m )
{
	const int i = (int)m;
	return ( i > 0 && i < (int)Mark::Count ) ? kRows[i].name : "none";
}

Mark FromName( const char *name )
{
	if( !name )
		return Mark::None;
	for( int i = 1; i < (int)Mark::Count; i++ )
		if( EqualNoCase( name, kRows[i].name ))
			return (Mark)i;
	return Mark::None;
}

bool IsValid( int wire )
{
	return wire > 0 && wire < (int)Mark::Count;
}

float Alpha( float s )
{
	if( !( s >= 0.0f ))	// negative (a clock jump) and NaN
		return 0.0f;
	if( s < kHoldSeconds )
		return 1.0f;
	const float end = kHoldSeconds + kFadeSeconds;
	if( s >= end )
		return 0.0f;
	return 1.0f - ( s - kHoldSeconds ) / kFadeSeconds;
}

bool MeasureTga( const unsigned char *d, int len, Extent &out )
{
	if( !d || len < 18 )
		return false;
	const int idLen = d[0];
	const int w = d[12] | ( d[13] << 8 ), h = d[14] | ( d[15] << 8 );
	if( d[1] != 0 || d[2] != 2 || d[16] != 32 || w != kCanvasW || h != kCanvasH )
		return false;
	const long need = 18L + idLen + (long)w * h * 4;
	if( (long)len < need )
		return false;
	const bool mirrored = ( d[17] & 0x10 ) != 0;	// the origin is the right edge
	const unsigned char *px = d + 18 + idLen;
	int lo = w, hi = -1;
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
			if( px[( (long)y * w + x ) * 4 + 3] > kOpaqueAlpha )
			{
				const int col = mirrored ? w - 1 - x : x;
				if( col < lo ) lo = col;
				if( col > hi ) hi = col;
			}
	if( hi < 0 )
		return false;
	out.minCol = lo;
	out.maxCol = hi;
	return true;
}

Rect Place( int screenW, int screenH, const Extent &e )
{
	if( screenW < 2 ) screenW = 2;
	if( screenH < 2 ) screenH = 2;
	const Extent use = ( e.minCol >= 0 && e.maxCol < kCanvasW && e.minCol <= e.maxCol ) ? e : kWholeCanvas;
	const float scale = (float)screenH / (float)kRefScreenH;
	int w = (int)floorf( kCanvasW * scale + 0.5f );
	if( w < 2 ) w = 2;
	w &= ~1;			// even: the height is exactly half
	Rect r;
	r.w = w;
	r.h = w / 2;
	const float middle = ( use.minCol + use.maxCol + 1 ) * 0.5f;	// the middle of the visible columns, in canvas pixels
	r.x = (int)floorf( screenW * 0.5f - middle * scale + 0.5f );
	r.y = (int)floorf( kCentreY * screenH + 0.5f ) - r.h / 2;
	return r;
}
}
