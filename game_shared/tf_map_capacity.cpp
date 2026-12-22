/*
tf_map_capacity.cpp - Tactical Force P15ce.9: see tf_map_capacity.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_map_capacity.h"
#include "tf_spawn_file.h"
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

namespace tf_map_capacity
{
namespace
{
int32_t ReadInt( const unsigned char *p )
{
	return (int32_t)( (uint32_t)p[0] | ( (uint32_t)p[1] << 8 ) | ( (uint32_t)p[2] << 16 ) | ( (uint32_t)p[3] << 24 ));
}

constexpr int32_t kBsp29 = 29, kBsp30 = 30;
constexpr int32_t kBsp2 = (int32_t)( 'B' | ( 'S' << 8 ) | ( 'P' << 16 ) | ( '2' << 24 ));	// "BSP2"
constexpr int32_t kBsp2Xash = (int32_t)( '2' | ( 'P' << 8 ) | ( 'S' << 16 ) | ( 'B' << 24 ));	// "2PSB" (the extended Xash3D header)
constexpr int kMaxToken = 256;

// one quoted string: the cursor is on the opening quote; returns false at the end of the text. The text is cut at kMaxToken characters (the rest is skipped).
bool ReadQuoted( const char *&p, const char *end, char *out )
{
	p++;	// the opening quote
	int n = 0;
	while( p < end && *p && *p != '"' )
	{
		if( n < kMaxToken - 1 )
			out[n++] = *p;
		p++;
	}
	out[n] = 0;
	if( p >= end || *p != '"' )
		return false;
	p++;	// the closing quote
	return true;
}

bool OriginNonZero( const char *text )
{
	char *e = nullptr;
	const double x = strtod( text, &e );
	if( e == text ) return false;
	const char *q = e;
	const double y = strtod( q, &e );
	if( e == q ) return false;
	q = e;
	const double z = strtod( q, &e );
	if( e == q ) return false;
	return x != 0.0 || y != 0.0 || z != 0.0;
}
}

bool CountSpawns( const unsigned char *bsp, int length, SpawnCounts &out )
{
	out.rebel = out.sf = out.vip = 0;
	out.read = false;
	if( !bsp || length < 12 )
		return false;
	const int32_t version = ReadInt( bsp );
	if( version != kBsp29 && version != kBsp30 && version != kBsp2 && version != kBsp2Xash )
		return false;
	const int32_t ofs = ReadInt( bsp + 4 ), len = ReadInt( bsp + 8 );
	if( ofs < 0 || len <= 0 || (long long)ofs + (long long)len > (long long)length )
		return false;

	const char *p = (const char *)bsp + ofs, *const end = p + len;
	SpawnCounts c = { 0, 0, 0, true };
	char key[kMaxToken], value[kMaxToken], cls[kMaxToken];
	bool inEntity = false, hasOrigin = false;
	while( p < end && *p )
	{
		const char ch = *p;
		if( ch == '{' ) { inEntity = true; hasOrigin = false; cls[0] = 0; p++; }
		else if( ch == '}' )
		{
			if( inEntity && hasOrigin )
			{
				if( !strcmp( cls, "info_player_deathmatch" )) c.rebel++;
				else if( !strcmp( cls, "info_player_start" )) c.sf++;
				else if( !strcmp( cls, "info_vip_start" )) c.vip++;
			}
			inEntity = false;
			p++;
		}
		else if( ch == '"' )
		{
			if( !ReadQuoted( p, end, key ))
				break;
			while( p < end && *p && *p != '"' && *p != '{' && *p != '}' )
				p++;	// whitespace between the key and the value
			if( p >= end || *p != '"' )
				continue;	// a key with no value
			if( !ReadQuoted( p, end, value ))
				break;
			if( inEntity )
			{
				if( !strcmp( key, "classname" )) { memcpy( cls, value, sizeof( cls )); }
				else if( !strcmp( key, "origin" ) && OriginNonZero( value )) hasOrigin = true;
			}
		}
		else
			p++;
	}
	out = c;
	return true;
}

int Capacity( tf_create_server::GamePlay play, const SpawnCounts &c, int spawnFilePoints )
{
	if( !c.read )
		return kMaxPlayers;
	const int rebel = c.rebel > 0 ? c.rebel : 0, sf = c.sf > 0 ? c.sf : 0;
	const int teams = 2 * ( rebel < sf ? rebel : sf );
	const bool file = spawnFilePoints >= tf_spawn_file::kMinPoints;
	int cap;
	switch( play )
	{
	case tf_create_server::GamePlay::TeamDeathmatch: cap = file ? spawnFilePoints : teams; break;
	case tf_create_server::GamePlay::FreeForAll: cap = file ? spawnFilePoints : rebel + sf; break;
	default: cap = teams; break;
	}
	if( cap < kMinPlayers ) cap = kMinPlayers;
	if( cap > kMaxPlayers ) cap = kMaxPlayers;
	return cap;
}
}
