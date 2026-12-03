/*
tf_bot_names.cpp - Tactical Force P15o: bot names (see tf_bot_names.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_names.h"
#include <string.h>
#include <stdio.h>

namespace tf_bot
{
namespace
{
bool EqualsNoCase( const char *a, const char *b )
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

bool Used( const char *name, const char *const *inUse, int n )
{
	for( int i = 0; i < n; i++ )
		if( inUse[i] && EqualsNoCase( name, inUse[i] ))
			return true;
	return false;
}

// base + suffix, the base cut so the whole fits in kNameLen - 1
void Compose( const char *base, const char *suffix, char *out, int outSize )
{
	const int room = ( kNameLen - 1 ) - (int)strlen( suffix );
	char b[kNameLen];
	strncpy( b, base, sizeof( b ) - 1 );
	b[sizeof( b ) - 1] = 0;
	if( (int)strlen( b ) > room )
		b[room < 0 ? 0 : room] = 0;
	snprintf( out, outSize, "%s%s", b, suffix );
}
}

int ParseNames( const char *text, char out[kMaxNames][kNameLen] )
{
	if( !text )
		return 0;
	int n = 0;
	const char *p = text;
	while( *p && n < kMaxNames )
	{
		const char *end = p;
		while( *end && *end != '\n' )
			end++;
		const char *a = p, *b = end;
		while( a < b && ( *a == ' ' || *a == '\t' || *a == '\r' ))
			a++;
		while( b > a && ( b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r' ))
			b--;
		if( b > a && *a != '#' )
		{
			int len = (int)( b - a );
			if( len > kNameLen - 1 )
				len = kNameLen - 1;
			memcpy( out[n], a, len );
			out[n][len] = 0;
			n++;
		}
		p = *end ? end + 1 : end;
	}
	return n;
}

void PickName( const char names[][kNameLen], int count, const char *const *inUse, int inUseCount, float roll, char *out, int outSize )
{
	if( !out || outSize <= 0 )
		return;
	if( roll != roll || roll < 0.0f ) roll = 0.0f;
	if( roll >= 1.0f ) roll = 0.999f;
	if( count <= 0 )
	{
		for( int i = 1; i < 1000; i++ )
		{
			snprintf( out, outSize, "Bot %d", i );
			if( !Used( out, inUse, inUseCount ))
				return;
		}
		return;
	}
	char cand[kMaxNames][kNameLen];
	for( int s = 1; s < 1000; s++ )
	{
		char suffix[16] = "";
		if( s > 1 )
			snprintf( suffix, sizeof( suffix ), " (%d)", s );
		int m = 0;
		for( int i = 0; i < count && i < kMaxNames; i++ )
		{
			char full[kNameLen];
			Compose( names[i], suffix, full, sizeof( full ));
			if( !Used( full, inUse, inUseCount ))
			{
				memcpy( cand[m], full, kNameLen );
				m++;
			}
		}
		if( m > 0 )
		{
			int k = (int)( roll * m );
			if( k >= m ) k = m - 1;
			snprintf( out, outSize, "%s", cand[k] );
			return;
		}
	}
	snprintf( out, outSize, "%s", names[0] );
}
}
