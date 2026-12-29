/*
tf_zombie_type.cpp - Tactical Force P15cr.4: the type of a Zombie match (see tf_zombie_type.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_zombie_type.h"
#include <stdio.h>
#include <string.h>

namespace tf_zombie_type
{
const char *Word( ZombieType t )
{
	switch( t )
	{
	case ZombieType::Classic: return "classic";
	case ZombieType::Survivor: return "survivor";
	case ZombieType::Nemesis: return "nemesis";
	case ZombieType::Mix: return "mix";
	default: return "";
	}
}

const char *Label( ZombieType t )
{
	switch( t )
	{
	case ZombieType::Classic: return "Classic";
	case ZombieType::Survivor: return "Survivor";
	case ZombieType::Nemesis: return "Nemesis";
	case ZombieType::Mix: return "Mix";
	default: return "";
	}
}

bool FromWord( const char *text, ZombieType &out )
{
	out = ZombieType::Classic;
	if( !text )
		return false;
	char norm[24];
	int n = 0;
	for( const char *p = text; *p; p++ )
	{
		char c = *p;
		if( c == ' ' || c == '\t' || c == '\r' || c == '\n' )
			continue;
		if( c >= 'A' && c <= 'Z' )
			c = (char)( c - 'A' + 'a' );
		if( n >= (int)sizeof( norm ) - 1 )
			return false;	// longer than any word
		norm[n++] = c;
	}
	norm[n] = 0;
	for( int i = 0; i < (int)ZombieType::Count; i++ )
		if( !strcmp( norm, Word( (ZombieType)i )))
		{
			out = (ZombieType)i;
			return true;
		}
	return false;
}

ZombieType FromSaved( const char *saved )
{
	ZombieType t;
	return FromWord( saved, t ) ? t : kDefaultType;
}

RoundKind RoundKindFor( ZombieType t, float roll )
{
	if( t == ZombieType::Survivor )
		return RoundKind::Survivor;
	if( t == ZombieType::Nemesis )
		return RoundKind::Nemesis;
	if( t != ZombieType::Mix || roll != roll )
		return RoundKind::Classic;
	// P15cs.5: Mix is one third each
	return roll < ( 1.0f / 3.0f ) ? RoundKind::Classic : ( roll < ( 2.0f / 3.0f ) ? RoundKind::Survivor : RoundKind::Nemesis );
}

const char *RoundKindWord( RoundKind k )
{
	return k == RoundKind::Survivor ? "survivor" : ( k == RoundKind::Nemesis ? "nemesis" : "classic" );
}

const char *RoundAnnounce( RoundKind k )
{
	return k == RoundKind::Survivor ? "Survivor round" : ( k == RoundKind::Nemesis ? "Nemesis round" : "Classic round" );
}

int DisplayLabel( ZombieType t, char *out, int size )
{
	if( !out || size < 1 )
		return 0;
	out[0] = 0;
	if( (int)t < 0 || (int)t >= (int)ZombieType::Count )
		return 0;
	snprintf( out, size, "Zombie (%s)", Label( t ));
	out[size - 1] = 0;
	return (int)strlen( out );
}
}
