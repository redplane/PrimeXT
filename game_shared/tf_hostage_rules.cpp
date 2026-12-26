/*
tf_hostage_rules.cpp - Tactical Force P15cm.1: the pure rules of hostage rescue (see tf_hostage_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_rules.h"

namespace tf_hostage_rules
{
namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool EqualsNoCase( const char *a, const char *b )
{
	if( !a || !b )
		return false;
	for( ; *a && *b; a++, b++ )
		if( Lower( *a ) != Lower( *b ))
			return false;
	return *a == 0 && *b == 0;
}

bool HasPrefixNoCase( const char *s, const char *prefix )
{
	if( !s )
		return false;
	for( ; *prefix; s++, prefix++ )
		if( Lower( *s ) != *prefix )
			return false;
	return true;
}

Zone MakeBox( ZoneKind k, const float o[3], float hw, float hh )
{
	Zone z;
	z.kind = k;
	z.mins[0] = o[0] - hw; z.mins[1] = o[1] - hw; z.mins[2] = o[2] - hh;
	z.maxs[0] = o[0] + hw; z.maxs[1] = o[1] + hw; z.maxs[2] = o[2] + hh;
	return z;
}
}

bool TraitFromName( const char *name, Trait &out )
{
	for( int i = 0; i < (int)Trait::Count; i++ )
		if( EqualsNoCase( name, TraitName( (Trait)i )))
		{
			out = (Trait)i;
			return true;
		}
	return false;
}

const char *TraitName( Trait t )
{
	switch( t )
	{
	case Trait::Coward: return "coward";
	case Trait::Neutral: return "neutral";
	case Trait::Brave: return "brave";
	default: return "";
	}
}

const char *ModelFor( Trait t )
{
	// the one place that maps a characteristic to a model: every characteristic shares the model for now (H14: hidden from players)
	(void)t;
	return kFallbackModel;
}

Zone BrushZone( const float mins[3], const float maxs[3] )
{
	Zone z;
	z.kind = ZoneKind::Brush;
	for( int i = 0; i < 3; i++ )
	{
		z.mins[i] = mins[i];
		z.maxs[i] = maxs[i];
	}
	return z;
}

Zone PointZone( const float origin[3] )
{
	return MakeBox( ZoneKind::Point, origin, kInfoRescueHalfWidth, kInfoRescueHalfHeight );
}

Zone SpawnZone( const float origin[3] )
{
	return MakeBox( ZoneKind::SpawnFallback, origin, kSpawnRescueRadius, kSpawnRescueHeight );
}

bool Inside( const Zone &z, const float p[3] )
{
	for( int i = 0; i < 3; i++ )
		if( p[i] < z.mins[i] || p[i] > z.maxs[i] )
			return false;
	if( z.kind == ZoneKind::SpawnFallback )
	{
		const float cx = ( z.mins[0] + z.maxs[0] ) * 0.5f, cy = ( z.mins[1] + z.maxs[1] ) * 0.5f;
		const float dx = p[0] - cx, dy = p[1] - cy;
		return dx * dx + dy * dy <= kSpawnRescueRadius * kSpawnRescueRadius;
	}
	return true;
}

int BuildZones( const Zone *brushAndPoint, int nBrushAndPoint, const float ( *sfSpawns )[3], int nSpawns, Zone *out, int cap )
{
	if( !out || cap <= 0 )
		return 0;
	int n = 0;
	if( brushAndPoint && nBrushAndPoint > 0 )
	{
		for( int i = 0; i < nBrushAndPoint && n < cap; i++ )
			out[n++] = brushAndPoint[i];
		return n;
	}
	if( sfSpawns )
		for( int i = 0; i < nSpawns && n < cap; i++ )
			out[n++] = SpawnZone( sfSpawns[i] );
	return n;
}

bool InsideAny( const Zone *zones, int n, const float point[3] )
{
	if( !zones )
		return false;
	for( int i = 0; i < n; i++ )
		if( Inside( zones[i], point ))
			return true;
	return false;
}

bool IsHostageClass( const char *classname )
{
	return EqualsNoCase( classname, kClassname ) || EqualsNoCase( classname, "func_hostage_rescue" ) || EqualsNoCase( classname, "info_hostage_rescue" );
}

bool IsScientistOnCsMap( const char *classname, const char *map )
{
	return EqualsNoCase( classname, "monster_scientist" ) && HasPrefixNoCase( map, "cs_" );
}

bool ShouldRemove( const char *classname, const char *map, bool keepsHostages )
{
	(void)map;
	return IsHostageClass( classname ) && !keepsHostages;
}

bool ReplaceScientist( const char *classname, const char *map, bool keepsHostages )
{
	return keepsHostages && IsScientistOnCsMap( classname, map );
}

tf_round_rules::HostageKiller KillerOf( int attackerTeam )
{
	if( attackerTeam == 1 )
		return tf_round_rules::HostageKiller::Rebel;
	if( attackerTeam == 2 )
		return tf_round_rules::HostageKiller::SpecialForce;
	return tf_round_rules::HostageKiller::None;
}
}
