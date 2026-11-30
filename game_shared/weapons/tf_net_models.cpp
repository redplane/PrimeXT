/*
tf_net_models.cpp - Tactical Force P13n: see tf_net_models.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_net_models.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

namespace tf_net_models
{
const FieldRef kModelIndexFields[] =
{
	{ "clientdata_t", "viewmodel", 12 },
	{ "entity_state_t", "modelindex", 18 },
	{ "entity_state_t", "weaponmodel", 12 },
	{ "entity_state_player_t", "modelindex", 18 },
	{ "entity_state_player_t", "weaponmodel", 12 },
	{ "entity_state_player_t", "weaponanim", 12 },	// P13m: the back weapon's p_ model
	{ "custom_entity_state_t", "modelindex", 18 },
};
const int kModelIndexFieldCount = (int)( sizeof( kModelIndexFields ) / sizeof( kModelIndexFields[0] ));

namespace
{
constexpr size_t kName = 64;

struct Line { const char *p; size_t n; };

// the next line of [cur, end) without its terminator and without a "//" comment, trimmed; false at the end
bool NextLine( const char *&cur, const char *end, Line &out )
{
	if( cur >= end )
		return false;
	const char *s = cur;
	while( cur < end && *cur != '\n' )
		cur++;
	const char *e = cur;
	if( cur < end )
		cur++;	// the newline
	for( const char *c = s; c + 1 < e; c++ )
		if( c[0] == '/' && c[1] == '/' ) { e = c; break; }
	while( s < e && isspace( (unsigned char)*s )) s++;
	while( e > s && isspace( (unsigned char)e[-1] )) e--;
	out.p = s;
	out.n = (size_t)( e - s );
	return true;
}

void Copy( char *dst, const char *s, size_t n )
{
	if( n >= kName ) n = kName - 1;
	memcpy( dst, s, n );
	dst[n] = 0;
}

void Trim( const char *&s, const char *&e )
{
	while( s < e && isspace( (unsigned char)*s )) s++;
	while( e > s && isspace( (unsigned char)e[-1] )) e--;
}

bool HasToken( const char *s, const char *e, const char *tok )
{
	const size_t tl = strlen( tok );
	for( const char *c = s; c + tl <= e; c++ )
	{
		if( memcmp( c, tok, tl )) continue;
		const bool left = c == s || !( isalnum( (unsigned char)c[-1] ) || c[-1] == '_' );
		const bool right = c + tl == e || !( isalnum( (unsigned char)c[tl] ) || c[tl] == '_' );
		if( left && right ) return true;
	}
	return false;
}

// parses "DEFINE_DELTA( name, flags, bits, mult )" (also _POST); false when the line is not a complete definition
bool ParseField( const Line &l, char *name, FieldInfo &info )
{
	const char *p = l.p, *end = l.p + l.n;
	if( l.n < 12 || memcmp( p, "DEFINE_DELTA", 12 )) return false;
	const char *open = (const char *)memchr( p, '(', l.n );
	if( !open ) return false;
	const char *close = (const char *)memchr( open, ')', (size_t)( end - open ));
	if( !close ) return false;	// cut mid-field
	const char *c = open + 1;
	const char *parts[4][2] = {};
	int np = 0;
	while( np < 4 && c <= close )
	{
		const char *comma = (const char *)memchr( c, ',', (size_t)( close - c ));
		const char *stop = comma ? comma : close;
		parts[np][0] = c;
		parts[np][1] = stop;
		np++;
		if( !comma ) break;
		c = comma + 1;
	}
	if( np < 3 ) return false;
	const char *ns = parts[0][0], *ne = parts[0][1];
	Trim( ns, ne );
	if( ns == ne ) return false;
	Copy( name, ns, (size_t)( ne - ns ));
	const char *fs = parts[1][0], *fe = parts[1][1];
	Trim( fs, fe );
	info.isSigned = HasToken( fs, fe, "DT_SIGNED" );
	const bool other = HasToken( fs, fe, "DT_FLOAT" ) || HasToken( fs, fe, "DT_SHORT" ) || HasToken( fs, fe, "DT_BYTE" ) || HasToken( fs, fe, "DT_ANGLE" ) ||
		HasToken( fs, fe, "DT_STRING" ) || HasToken( fs, fe, "DT_TIMEWINDOW_8" ) || HasToken( fs, fe, "DT_TIMEWINDOW_BIG" );
	const bool integer = HasToken( fs, fe, "DT_INTEGER" );
	const char *bs = parts[2][0], *be = parts[2][1];
	Trim( bs, be );
	char num[32];
	size_t bn = (size_t)( be - bs );
	if( bn >= sizeof( num )) bn = sizeof( num ) - 1;
	memcpy( num, bs, bn );
	num[bn] = 0;
	char *tail = NULL;
	const long bits = strtol( num, &tail, 10 );
	const bool bitsOk = bn > 0 && tail && !*tail && bits >= 1 && bits <= 32;
	info.bits = bitsOk ? (int)bits : 0;
	info.multiplier = 1.0f;
	if( np >= 4 )
	{
		const char *ms = parts[3][0], *me = parts[3][1];
		Trim( ms, me );
		char mnum[32];
		size_t mn = (size_t)( me - ms );
		if( mn >= sizeof( mnum )) mn = sizeof( mnum ) - 1;
		memcpy( mnum, ms, mn );
		mnum[mn] = 0;
		info.multiplier = (float)atof( mnum );
	}
	if( other || !integer ) info.status = FieldStatus::NotInteger;
	else if( !bitsOk ) info.status = FieldStatus::BadBits;
	else info.status = FieldStatus::Ok;
	return true;
}

// events in file order: a struct opening (field == NULL) and every complete field
template<typename F>
void Scan( const char *text, size_t len, F &&fn )
{
	if( !text || !len )
		return;
	const char *cur = text, *end = text + len;
	char pending[kName] = "", current[kName] = "";
	bool inside = false;
	Line l;
	while( NextLine( cur, end, l ))
	{
		if( !l.n ) continue;
		if( !inside )
		{
			if( l.p[0] == '{' )
			{
				inside = true;
				Copy( current, pending, strlen( pending ));
				FieldInfo none = {};
				fn( current, (const char *)NULL, none );
				continue;
			}
			size_t n = 0;
			while( n < l.n && !isspace( (unsigned char)l.p[n] )) n++;
			Copy( pending, l.p, n );
			continue;
		}
		if( l.p[0] == '}' ) { inside = false; pending[0] = 0; continue; }
		char name[kName];
		FieldInfo info = {};
		if( ParseField( l, name, info ))
			fn( current, name, info );
	}
}
}

FieldInfo FindField( const char *text, size_t len, const char *structName, const char *fieldName )
{
	FieldInfo r = {};
	r.status = FieldStatus::NoStruct;
	if( !structName || !fieldName )
		return r;
	bool sawStruct = false;
	int hits = 0;
	FieldInfo found = {};
	Scan( text, len, [&]( const char *s, const char *f, const FieldInfo &i ) {
		if( strcmp( s, structName )) return;
		sawStruct = true;
		if( f && !strcmp( f, fieldName )) { hits++; found = i; }
	} );
	if( !sawStruct ) return r;
	r.status = FieldStatus::NoField;
	if( hits == 0 ) return r;
	if( hits > 1 ) { r.status = FieldStatus::Duplicate; return r; }
	return found;
}

int ForEachField( const char *text, size_t len, FieldVisitor fn, void *user )
{
	int n = 0;
	Scan( text, len, [&]( const char *s, const char *f, const FieldInfo &i ) {
		if( !f ) return;
		n++;
		if( fn ) fn( s, f, i, user );
	} );
	return n;
}

const char *FieldStatusName( FieldStatus s )
{
	switch( s )
	{
	case FieldStatus::Ok: return "Ok";
	case FieldStatus::NoStruct: return "NoStruct";
	case FieldStatus::NoField: return "NoField";
	case FieldStatus::Duplicate: return "Duplicate";
	case FieldStatus::NotInteger: return "NotInteger";
	case FieldStatus::BadBits: return "BadBits";
	}
	return "";
}

bool IsModelIndexField( const char *structName, const char *fieldName )
{
	if( !structName || !fieldName ) return false;
	if( !strcmp( fieldName, "modelindex" ) || !strcmp( fieldName, "weaponmodel" ) || !strcmp( fieldName, "viewmodel" )) return true;
	return !strcmp( structName, "entity_state_player_t" ) && !strcmp( fieldName, "weaponanim" );	// P13m: the back weapon's p_ model
}

unsigned MaxUnsigned( int bits )
{
	if( bits < 1 || bits > 32 ) return 0;
	return bits == 32 ? 0xFFFFFFFFu : ( 1u << bits ) - 1u;
}

int ClampPad( float requested )
{
	if( !( requested > 0.0f )) return 0;	// negative, zero and NaN
	if( requested >= (float)kMaxModelPad ) return kMaxModelPad;
	return (int)requested;
}

bool PadModelName( int i, char *out, size_t outSize )
{
	if( !out || !outSize ) return false;
	out[0] = 0;
	if( i < 0 || i >= kMaxModelPad ) return false;
	const int n = snprintf( out, outSize, "models/tfpad/%04d.mdl", i );
	if( n < 0 || (size_t)n >= outSize ) { out[0] = 0; return false; }
	return true;
}
}
