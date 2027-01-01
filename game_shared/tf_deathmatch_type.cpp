/*
tf_deathmatch_type.cpp - Tactical Force P15cz.1: the sub game play of Team Deathmatch and Free For All (see tf_deathmatch_type.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_deathmatch_type.h"
#include <string.h>

namespace tf_deathmatch_type
{
const char *Word( DeathmatchType t )
{
	switch( t )
	{
	case DeathmatchType::Default: return "default";
	case DeathmatchType::GunGame: return "gungame";
	default: return "";
	}
}

const char *Label( DeathmatchType t )
{
	switch( t )
	{
	case DeathmatchType::Default: return "Default";
	case DeathmatchType::GunGame: return "Gun game";
	default: return "";
	}
}

bool FromWord( const char *text, DeathmatchType &out )
{
	out = DeathmatchType::Default;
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
	for( int i = 0; i < (int)DeathmatchType::Count; i++ )
		if( !strcmp( norm, Word( (DeathmatchType)i )))
		{
			out = (DeathmatchType)i;
			return true;
		}
	return false;
}

DeathmatchType FromSaved( const char *saved )
{
	DeathmatchType t;
	return FromWord( saved, t ) ? t : kDefaultType;
}

bool AppliesTo( tf_game_mode::Mode m )
{
	return m == tf_game_mode::Mode::TeamDeathmatch || m == tf_game_mode::Mode::FreeForAll;
}
}
