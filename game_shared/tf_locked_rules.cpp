/*
tf_locked_rules.cpp - Tactical Force P15ax.3: see tf_locked_rules.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_locked_rules.h"
#include <stdlib.h>
#include <string.h>

namespace tf_locked_rules
{
namespace
{
const Row kRows[] =
{
	{ "mp_falldamage", "0" },
	{ "mp_weaponstay", "0" },
	{ "mp_forcerespawn", "1" },
	{ "mp_footsteps", "1" },
	{ "mp_autocrosshair", "0" },
	{ "mp_fraglimit", "0" },
	{ "mp_timelimit", "0" },
	{ "sv_aim", "0" },	// the engine's aim assist: bends shots towards a target (the auto crosshair alone would only hide the hint)
};
constexpr int kCount = (int)( sizeof( kRows ) / sizeof( kRows[0] ));

bool ParseNumber( const char *text, double &out )
{
	if( !text || !text[0] )
		return false;
	char *end = nullptr;
	const double v = strtod( text, &end );
	if( end == text || *end != '\0' )
		return false;
	out = v;
	return true;
}

bool EqualNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
	{
		char x = *a, y = *b;
		if( x >= 'A' && x <= 'Z' ) x = (char)( x - 'A' + 'a' );
		if( y >= 'A' && y <= 'Z' ) y = (char)( y - 'A' + 'a' );
		if( x != y )
			return false;
	}
	return *a == *b;
}
}

int Count( void ) { return kCount; }

const Row &At( int i )
{
	return ( i >= 0 && i < kCount ) ? kRows[i] : kRows[0];
}

const Row *Find( const char *cvar )
{
	if( !cvar )
		return nullptr;
	for( int i = 0; i < kCount; i++ )
		if( EqualNoCase( cvar, kRows[i].cvar ))
			return &kRows[i];
	return nullptr;
}

bool SameValue( const char *current, const char *locked )
{
	if( !current || !locked || !current[0] || !locked[0] )
		return false;
	double a, b;
	if( ParseNumber( current, a ) && ParseNumber( locked, b ))
		return a == b;
	return strcmp( current, locked ) == 0;
}
}
