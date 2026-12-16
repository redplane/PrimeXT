/*
tf_gore.cpp - Tactical Force P15bp.1: no blood and no gibs anywhere in the game (pure rule)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_gore.h"
#include <string.h>
#include <math.h>

namespace tf_gore
{
namespace
{
const char *const kGoreModels[] = {
	"models/hgibs.mdl", "models/agibs.mdl", "models/germangibs.mdl", "models/germanygibs.mdl", "models/stickygib.mdl",
	"models/fleshgibs.mdl", "sprites/blood.spr", "sprites/bloodspray.spr",
};
const char *const kBloodDecalGroups[] = { "redblood", "yellowblood", "bodyhurt_red", "bodyhurt_yellow" };

// lower-cases `s` into `out` (cap n), '\' -> '/'; false when it does not fit
bool Normalize( const char *s, char *out, int n )
{
	int i = 0;
	for( ; s[i]; i++ )
	{
		if( i + 1 >= n ) return false;
		char c = s[i];
		if( c >= 'A' && c <= 'Z' ) c = (char)( c - 'A' + 'a' );
		else if( c == '\\' ) c = '/';
		out[i] = c;
	}
	out[i] = 0;
	return true;
}
}

bool ShowBlood( bool bleeds ) { return kBlood && bleeds; }
bool AllowGib( void ) { return kGibs; }

bool StockWouldGib( int iGib, float health, float gibHealth )
{
	if( iGib == kGibAlways ) return true;
	if( iGib != kGibNormal ) return false;
	if( isnan( health ) || isnan( gibHealth ) ) return false;
	return health < gibHealth;
}

bool IsBloodDecal( const char *name )
{
	char b[64];
	if( !name || !name[0] || !Normalize( name, b, (int)sizeof( b ) ) ) return false;
	char *at = strchr( b, '@' );
	if( at ) *at = 0;	// group@entry: the group decides
	for( const char *g : kBloodDecalGroups )
		if( !strcmp( b, g ) ) return true;
	const char *p = b;
	if( *p == '{' ) p++;
	int digit = 0;
	if( !strncmp( p, "blood", 5 ) ) digit = 5;
	else if( !strncmp( p, "yblood", 6 ) ) digit = 6;
	if( digit && p[digit] >= '1' && p[digit] <= '6' && p[digit + 1] == 0 ) return true;
	return false;
}

int GoreModelCount( void ) { return (int)( sizeof( kGoreModels ) / sizeof( kGoreModels[0] ) ); }
const char *GoreModelAt( int i ) { return ( i >= 0 && i < GoreModelCount() ) ? kGoreModels[i] : nullptr; }

bool IsGoreModel( const char *path )
{
	char b[128];
	if( !path || !path[0] || !Normalize( path, b, (int)sizeof( b ) ) ) return false;
	for( int i = 0; i < GoreModelCount(); i++ )
		if( !strcmp( b, kGoreModels[i] ) ) return true;
	return false;
}

const char *KindName( Kind k )
{
	switch( k )
	{
	case Kind::BloodSprite: return "BloodSprite";
	case Kind::BloodStream: return "BloodStream";
	case Kind::BloodDecal: return "BloodDecal";
	case Kind::BloodStudioDecal: return "BloodStudioDecal";
	case Kind::BodyDecal: return "BodyDecal";
	case Kind::GibDeath: return "GibDeath";
	case Kind::GibSpawn: return "GibSpawn";
	case Kind::GibShooter: return "GibShooter";
	case Kind::ClientDecal: return "ClientDecal";
	default: return "?";
	}
}

#ifdef TF_DEV_TESTS
namespace { int g_refused[(int)Kind::Count]; }
void NoteRefused( Kind k ) { if( (int)k >= 0 && k < Kind::Count ) g_refused[(int)k]++; }
int Refused( Kind k ) { return ( (int)k >= 0 && k < Kind::Count ) ? g_refused[(int)k] : 0; }
void ResetCounters( void ) { memset( g_refused, 0, sizeof( g_refused ) ); }
#else
void NoteRefused( Kind ) {}
int Refused( Kind ) { return 0; }
void ResetCounters( void ) {}
#endif
}
