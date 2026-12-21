/*
tf_nav_pwf.cpp - Tactical Force P14b: SyPB waypoint file parser (engine-free)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/include/core.h (WaypointHeader, Path) and
SyPB_BOT/source/waypoint.cpp (Waypoint::Load).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_pwf.h"
#include <string.h>
#include <ctype.h>

namespace tf_nav_pwf
{
using namespace tf_nav;

namespace
{
uint32_t U32( const uint8_t *p ) { return (uint32_t)p[0] | ( (uint32_t)p[1] << 8 ) | ( (uint32_t)p[2] << 16 ) | ( (uint32_t)p[3] << 24 ); }
int32_t I32( const uint8_t *p ) { return (int32_t)U32( p ); }
uint16_t U16( const uint8_t *p ) { return (uint16_t)( p[0] | ( p[1] << 8 )); }
int16_t I16( const uint8_t *p ) { return (int16_t)U16( p ); }
float F32( const uint8_t *p ) { const uint32_t u = U32( p ); float f; memcpy( &f, &u, 4 ); return f; }

void CopyName( char *dst, const uint8_t *src )
{
	memcpy( dst, src, 32 );
	dst[32] = 0;
}

bool EqualNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
		if( tolower( (unsigned char)*a ) != tolower( (unsigned char)*b ))
			return false;
	return *a == *b;
}
}

const char *LoadErrorName( LoadError e )
{
	switch( e )
	{
	case LoadError::None: return "None";
	case LoadError::TooShort: return "TooShort";
	case LoadError::BadMagic: return "BadMagic";
	case LoadError::BadVersion: return "BadVersion";
	case LoadError::BadCount: return "BadCount";
	case LoadError::SizeMismatch: return "SizeMismatch";
	case LoadError::MapNameMismatch: return "MapNameMismatch";
	}
	return "Unknown";
}

LoadError Parse( const uint8_t *data, size_t size, const char *expectedMap, Graph &out, Header *header )
{
	out.Clear();
	if( !data || size < (size_t)kHeaderSize )
		return LoadError::TooShort;
	if( memcmp( data, "PODWAY!", 7 ) != 0 )
		return LoadError::BadMagic;
	const int version = I32( data + 8 );
	if( version != kVersion )
		return LoadError::BadVersion;
	const int count = I32( data + 12 );
	if( count < 1 || count > kMaxPwfNodes )
		return LoadError::BadCount;
	if( size != (size_t)kHeaderSize + (size_t)count * kRecordSize )
		return LoadError::SizeMismatch;

	Header h = {};
	h.version = version;
	h.count = count;
	CopyName( h.mapName, data + 16 );
	CopyName( h.author, data + 48 );
	if( header )
		*header = h;
	if( expectedMap && !EqualNoCase( h.mapName, expectedMap ))
		return LoadError::MapNameMismatch;

	int ignored = 0, badPath = 0;
	for( int i = 0; i < count; i++ )
	{
		const uint8_t *r = data + kHeaderSize + (size_t)i * kRecordSize;
		Node n = {};
		if( I32( r + 0 ) != i )
			badPath++;
		n.flags = U32( r + 4 );
		n.origin = MakeVec3( F32( r + 8 ), F32( r + 12 ), F32( r + 16 ));
		n.radius = F32( r + 20 );
		n.floor = n.origin;
		n.floor.z -= ( n.flags & kNodeCrouch ) ? kCrouchOffset : kStandOffset;
		for( int s = 0; s < kMaxLinks; s++ )
		{
			const int to = I16( r + 40 + s * 2 );
			if( to < 0 )
				continue;
			bool dup = false;
			for( int k = 0; k < n.linkCount; k++ )
				if( n.links[k].to == to )
					dup = true;
			if( to == i || to >= count || dup )
			{
				ignored++;
				continue;
			}
			Link &l = n.links[n.linkCount++];
			l.to = (int16_t)to;
			l.flags = U16( r + 56 + s * 2 );
			l.derived = 0;
			l.distance = (float)I32( r + 168 + s * 4 );
			l.jumpVelocity = MakeVec3( F32( r + 72 + s * 12 ), F32( r + 76 + s * 12 ), F32( r + 80 + s * 12 ));
		}
		out.AddNode( n );
	}
	out.SetLoadCounters( ignored, badPath );
	return LoadError::None;
}
}
