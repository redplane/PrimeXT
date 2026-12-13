/*
tf_vip_rules.cpp - Tactical Force P15ba: the pure rules of VIP assassination (see tf_vip_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_vip_rules.h"

namespace tf_vip_rules
{
bool IsVipMapName( const char *map )
{
	if( !map || !map[0] )
		return false;
	const char *base = map;
	for( const char *p = map; *p; p++ )
		if( *p == '/' || *p == '\\' )
			base = p + 1;
	const char *prefix = "as_";
	for( ; *prefix; base++, prefix++ )
	{
		char c = *base;
		if( c >= 'A' && c <= 'Z' )
			c = (char)( c - 'A' + 'a' );
		if( c != *prefix )
			return false;
	}
	return true;
}
}
