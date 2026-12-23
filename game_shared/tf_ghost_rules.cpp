/*
tf_ghost_rules.cpp - Tactical Force P15cf.2: see tf_ghost_rules.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_ghost_rules.h"

namespace tf_ghost_rules
{
namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool PrefixIs( const char *map, const char *prefix )
{
	for( ; *prefix; map++, prefix++ )
		if( Lower( *map ) != *prefix )
			return false;
	return true;
}
}

bool MapAllowsGhost( const char *map )
{
	if( !map || !map[0] )
		return false;
	return PrefixIs( map, "de_" ) || PrefixIs( map, "cs_" ) || PrefixIs( map, "as_" );
}
}
