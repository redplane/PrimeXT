/*
tf_gungame_order.cpp - Tactical Force P15dc.1: the weapon order of a Gun game match (see tf_gungame_order.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_gungame_order.h"
#include <string.h>

namespace tf_gungame_order
{
const char *Word( Order o )
{
	switch( o )
	{
	case Order::Sequential: return "sequential";
	case Order::Random: return "random";
	default: return "";
	}
}

const char *Label( Order o )
{
	switch( o )
	{
	case Order::Sequential: return "Sequential";
	case Order::Random: return "Random";
	default: return "";
	}
}

bool FromWord( const char *text, Order &out )
{
	out = kDefaultOrder;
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
	for( int i = 0; i < (int)Order::Count; i++ )
		if( !strcmp( norm, Word( (Order)i )))
		{
			out = (Order)i;
			return true;
		}
	return false;
}

Order FromSaved( const char *saved )
{
	Order o;
	return FromWord( saved, o ) ? o : kDefaultOrder;
}
}
