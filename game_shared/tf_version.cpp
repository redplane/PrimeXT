/*
tf_version.cpp - Tactical Force P15ax.1: see tf_version.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_version.h"
#include <stdio.h>

namespace tf_version
{
Range BuildRange( void )
{
	return { kMinClient, UpperBound( kVersion ) };
}

namespace
{
// one number: 1 or more digits, value <= kMaxField; advances p
bool ParseField( const char *&p, int &out )
{
	if( *p < '0' || *p > '9' )
		return false;
	int v = 0;
	while( *p >= '0' && *p <= '9' )
	{
		v = v * 10 + ( *p - '0' );
		if( v > kMaxField )
			return false;
		p++;
	}
	out = v;
	return true;
}
}

bool Parse( const char *text, Version &out )
{
	if( !text )
		return false;
	const char *p = text;
	Version v = { 0, 0, 0 };
	if( !ParseField( p, v.major ) || *p++ != '.' )
		return false;
	if( !ParseField( p, v.minor ) || *p++ != '.' )
		return false;
	if( !ParseField( p, v.patch ) || *p != '\0' )
		return false;
	out = v;
	return true;
}

Verdict Check( Version client, const Range &r )
{
	if( Compare( client, r.min ) < 0 )
		return Verdict::TooOld;
	if( Compare( client, r.below ) >= 0 )
		return Verdict::TooNew;
	return Verdict::Accepted;
}

Verdict Check( const char *clientVersion, const Range &r )
{
	Version v;
	if( !Parse( clientVersion, v ))
		return Verdict::Malformed;
	return Check( v, r );
}

int Format( Version v, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	char tmp[40];
	const int n = snprintf( tmp, sizeof( tmp ), "%d.%d.%d", v.major, v.minor, v.patch );
	if( n <= 0 || n >= size )
		return 0;
	for( int i = 0; i <= n; i++ )
		out[i] = tmp[i];
	return n;
}

int InfoLine( const char *side, const char *kind, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	const Range r = BuildRange();
	char v[24], lo[24], hi[24];
	Format( kVersion, v, sizeof( v ));
	Format( r.min, lo, sizeof( lo ));
	Format( r.below, hi, sizeof( hi ));
	const int n = snprintf( out, size, "TFVERSION %s %s accepts %s to below %s kind=%s", side ? side : "", v, lo, hi, kind ? kind : "" );
	if( n <= 0 || n >= size )
	{
		out[0] = '\0';
		return 0;
	}
	return n;
}

const char *Label( void )
{
	static char label[48];
	static bool built = false;
	if( !built )
	{
		char v[24];
		Format( kVersion, v, sizeof( v ));
		snprintf( label, sizeof( label ), "Tactical Force %s", v );
		built = true;
	}
	return label;
}

const char *VerdictName( Verdict v )
{
	switch( v )
	{
	case Verdict::Accepted:  return "accepted";
	case Verdict::TooOld:    return "too-old";
	case Verdict::TooNew:    return "too-new";
	case Verdict::Malformed: return "malformed";
	}
	return "";
}
}
