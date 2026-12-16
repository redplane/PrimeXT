/*
tf_viewmodel_style.cpp - view-model profile read from the v_ model itself (Tactical Force P15bu.1), see tf_viewmodel_style.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_viewmodel_style.h"
#include "mathlib.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace tf_viewmodel_style
{
namespace
{
constexpr int kTokenMax = 64;

enum class Tok { End, Open, Close, Str, Error };

// quoted or bare tokens, { and } on their own, // comments to the end of the line
struct Lexer
{
	const char *p;
	const char *e;

	static bool IsSpace( char c ) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\0'; }

	Tok Next( char *buf )
	{
		buf[0] = '\0';
		for( ;; )
		{
			while( p < e && IsSpace( *p )) p++;
			if( p + 1 < e && p[0] == '/' && p[1] == '/' )
			{
				while( p < e && *p != '\n' ) p++;
				continue;
			}
			break;
		}
		if( p >= e )
			return Tok::End;
		if( *p == '{' ) { p++; return Tok::Open; }
		if( *p == '}' ) { p++; return Tok::Close; }
		int n = 0;
		if( *p == '"' )
		{
			p++;
			while( p < e && *p != '"' )
			{
				if( n < kTokenMax - 1 ) buf[n++] = *p;
				p++;
			}
			if( p >= e )
				return Tok::Error;	// unterminated quote
			p++;
			buf[n] = '\0';
			return Tok::Str;
		}
		while( p < e && !IsSpace( *p ) && *p != '{' && *p != '}' && *p != '"' )
		{
			if( n < kTokenMax - 1 ) buf[n++] = *p;
			p++;
		}
		buf[n] = '\0';
		return Tok::Str;
	}
};

bool EqualNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
	{
		const char x = ( *a >= 'A' && *a <= 'Z' ) ? char( *a + 32 ) : *a;
		const char y = ( *b >= 'A' && *b <= 'Z' ) ? char( *b + 32 ) : *b;
		if( x != y ) return false;
	}
	return *a == *b;
}

// the whole token must be a finite number
bool ParseNumber( const char *s, float &out )
{
	if( !s || !*s )
		return false;
	char *end = nullptr;
	const double v = strtod( s, &end );
	if( end == s || *end != '\0' || !( v == v ) || v > 1e9 || v < -1e9 )
		return false;
	out = (float)v;
	return true;
}
}

ParseResult ParseKeyValues( const char *text, int size, Profile &out )
{
	if( !text || size <= 0 )
		return ParseResult::NoBlock;

	Lexer lx;
	lx.p = text;
	lx.e = text + size;

	char tok[kTokenMax], pendingKey[kTokenMax];
	pendingKey[0] = '\0';
	int depth = 0, viewDepth = -1;	// viewDepth = the depth of the keys inside the viewmodel block while it is open
	bool inView = false, found = false;
	bool haveFov = false, haveZNear = false;
	char fovText[kTokenMax], zNearText[kTokenMax];
	fovText[0] = zNearText[0] = '\0';

	for( ;; )
	{
		const Tok t = lx.Next( tok );
		if( t == Tok::End )
			break;
		if( t == Tok::Error )
			return ParseResult::Malformed;
		if( t == Tok::Str )
		{
			if( !pendingKey[0] )
			{
				strncpy( pendingKey, tok, kTokenMax - 1 );
				pendingKey[kTokenMax - 1] = '\0';
				if( !pendingKey[0] ) pendingKey[0] = '?';	// an empty quoted key still counts as a key
			}
			else
			{
				if( inView && depth == viewDepth )
				{
					if( EqualNoCase( pendingKey, "fov" ) ) { haveFov = true; strncpy( fovText, tok, kTokenMax - 1 ); fovText[kTokenMax - 1] = '\0'; }
					else if( EqualNoCase( pendingKey, "znear" ) ) { haveZNear = true; strncpy( zNearText, tok, kTokenMax - 1 ); zNearText[kTokenMax - 1] = '\0'; }
				}
				pendingKey[0] = '\0';
			}
		}
		else if( t == Tok::Open )
		{
			if( !found && !inView && EqualNoCase( pendingKey, kBlockName ))
			{
				inView = true;
				viewDepth = depth + 1;
			}
			depth++;
			pendingKey[0] = '\0';
		}
		else	// Close
		{
			depth--;
			if( depth < 0 )
				return ParseResult::Malformed;
			if( inView && depth == viewDepth - 1 )
			{
				inView = false;
				found = true;
			}
			pendingKey[0] = '\0';
		}
	}

	if( depth != 0 )
		return ParseResult::Malformed;
	if( !found )
		return ParseResult::NoBlock;

	Profile p;
	float v = 0.0f;
	if( !haveFov || !ParseNumber( fovText, v ) || v < kMinFov || v > kMaxFov )
		return ParseResult::BadFov;
	p.fov = v;
	p.zNear = kDefaultZNear;
	if( haveZNear )
	{
		if( !ParseNumber( zNearText, v ) || v < kMinZNear || v > kMaxZNear )
			return ParseResult::BadZNear;
		p.zNear = v;
	}
	p.fromModel = true;
	out = p;
	return ParseResult::Ok;
}

const char *ParseResultName( ParseResult r )
{
	switch( r )
	{
	case ParseResult::NoBlock: return "no viewmodel block";
	case ParseResult::Ok: return "ok";
	case ParseResult::BadFov: return "viewmodel block: fov missing or outside 20-170";
	case ParseResult::BadZNear: return "viewmodel block: znear outside 0.25-8";
	case ParseResult::Malformed: return "key-value text is malformed";
	}
	return "";
}

ParseResult ParseFromHeader( const studiohdr_t *hdr, Profile &out )
{
	if( !hdr || hdr->length <= 0 )
		return ParseResult::NoBlock;
	const int len = hdr->length;
	const int i2 = hdr->studiohdr2index;
	if( i2 <= 0 || i2 > len - (int)sizeof( studiohdr2_t ))
		return ParseResult::NoBlock;
	const studiohdr2_t *h2 = (const studiohdr2_t *)( (const byte *)hdr + i2 );
	const int ki = h2->keyvalueindex, ks = h2->keyvaluesize;
	if( ki <= 0 || ks <= 0 || ki > len || ks > len - ki )
		return ParseResult::NoBlock;
	return ParseKeyValues( (const char *)hdr + ki, ks, out );
}

Projection Compute( const Profile &p, float cvarFov, float cvarZNear, float viewFovX, float viewFovY, int width, int height )
{
	Projection r;
	// the cvar bounds hold for both profiles (cl_viewmodel_fov is clamped by the renderer too)
	const float cvar = cvarFov < kGoldSrcMinCvarFov ? kGoldSrcMinCvarFov : ( cvarFov > kGoldSrcMaxCvarFov ? kGoldSrcMaxCvarFov : cvarFov );

	if( !p.fromModel )
	{
		// the legacy ComputeCustomFov, unchanged
		r.zNear = cvarZNear <= 0.0f ? kGoldSrcDefaultZNear : cvarZNear;
		const float offset = 90.0f - viewFovX;
		float fovX = cvar - offset;
		r.fovY = V_CalcFov( fovX, (float)width, (float)height );
		r.fovX = fovX;
		r.custom = fovX != viewFovX;
		return r;
	}

	const double kDeg = 3.14159265358979323846 / 180.0;
	// the player's own 4:3 horizontal field of view, from the world's vertical one
	const double pl = 2.0 / kDeg * atan( tan( viewFovY * kDeg * 0.5 ) * ( 4.0 / 3.0 ));
	double vm = p.fov + ( cvar - 90.0 ) - ( 90.0 - pl );
	if( vm < 1.0 ) vm = 1.0;
	if( vm > 170.0 ) vm = 170.0;
	const double fovY = 2.0 * atan( tan( vm * kDeg * 0.5 ) * 0.75 );
	const double aspect = height > 0 ? (double)width / (double)height : 4.0 / 3.0;
	const double fovX = 2.0 * atan( tan( fovY * 0.5 ) * aspect );
	r.fovY = (float)( fovY / kDeg );
	r.fovX = (float)( fovX / kDeg );
	r.zNear = p.zNear;
	r.custom = true;
	return r;
}

float OriginUp( const Profile &p, float viewsize )
{
	if( p.fromModel )
		return 0.0f;
	float up = -1.0f;
	if( viewsize == 110 ) up += 1.0f;
	else if( viewsize == 100 ) up += 2.0f;
	else if( viewsize == 90 ) up += 1.0f;
	else if( viewsize == 80 ) up += 0.5f;
	return up;
}
}
