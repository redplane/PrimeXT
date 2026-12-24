/*
tf_spawn_file.cpp - Tactical Force P15bk.1: the CSDM spawn point file rules (see tf_spawn_file.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_spawn_file.h"
#include <math.h>
#include <string.h>

namespace tf_spawn_file
{
namespace
{
bool IsBlank( char c ) { return c == ' ' || c == '\t'; }

// optional sign, digits, optional '.' digits; the whole token must be consumed (no exponent, no nan / inf)
bool ParseNumber( const char *s, int len, double &out )
{
	int i = 0;
	bool neg = false;
	if( i < len && ( s[i] == '+' || s[i] == '-' ))
		neg = s[i++] == '-';
	double v = 0.0;
	int digits = 0;
	for( ; i < len && s[i] >= '0' && s[i] <= '9'; i++, digits++ )
		v = v * 10.0 + ( s[i] - '0' );
	if( i < len && s[i] == '.' )
	{
		i++;
		double scale = 0.1;
		for( ; i < len && s[i] >= '0' && s[i] <= '9'; i++, digits++, scale *= 0.1 )
			v += ( s[i] - '0' ) * scale;
	}
	if( digits == 0 || i != len )
		return false;
	out = neg ? -v : v;
	return true;
}

void NoteBad( ParseStats &st, int line, LineError why )
{
	if( st.bad < kLoggedBadLines )
	{
		st.badLine[st.bad] = line;
		st.badWhy[st.bad] = why;
	}
	st.bad++;
}
}

int Parse( const char *text, int length, Point *out, int maxOut, ParseStats &stats )
{
	memset( &stats, 0, sizeof( stats ));
	if( !text || length <= 0 || !out || maxOut <= 0 )
		return 0;
	const int cap = maxOut < kMaxPoints ? maxOut : kMaxPoints;
	int pos = 0, n = 0, lineNo = 0;
	if( length >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF )
		pos = 3;
	while( pos < length )
	{
		int end = pos;
		while( end < length && text[end] != '\n' )
			end++;
		const char *ln = text + pos;
		int len = end - pos;
		pos = end < length ? end + 1 : end;
		if( len > 0 && ln[len - 1] == '\r' )
			len--;
		lineNo++;
		stats.lines++;

		int first = 0;
		while( first < len && IsBlank( ln[first] ))
			first++;
		if( first >= len || ln[first] == '[' || ln[first] == ';' || ln[first] == '#' || ( ln[first] == '/' && first + 1 < len && ln[first + 1] == '/' ))
		{
			stats.comments++;
			continue;
		}
		if( len > kMaxLineChars )
		{
			NoteBad( stats, lineNo, LineError::TooLong );
			continue;
		}
		// tokens
		const char *tok[11];
		int tlen[11];
		int nTok = 0;
		for( int i = first; i < len; )
		{
			while( i < len && IsBlank( ln[i] ))
				i++;
			if( i >= len )
				break;
			const int s = i;
			while( i < len && !IsBlank( ln[i] ))
				i++;
			if( nTok < 11 )
			{
				tok[nTok] = ln + s;
				tlen[nTok] = i - s;
			}
			nTok++;
		}
		if( nTok != 6 && nTok != 10 )
		{
			NoteBad( stats, lineNo, LineError::Columns );
			continue;
		}
		double v[10];
		bool numOk = true;
		for( int i = 0; i < nTok && numOk; i++ )
			numOk = ParseNumber( tok[i], tlen[i], v[i] );
		if( !numOk )
		{
			NoteBad( stats, lineNo, LineError::Number );
			continue;
		}
		if( fabs( v[0] ) > kMaxCoord || fabs( v[1] ) > kMaxCoord || fabs( v[2] ) > kMaxCoord )
		{
			NoteBad( stats, lineNo, LineError::Range );
			continue;
		}
		tf_teams::Team team = tf_teams::Team::Unassigned;
		if( nTok == 10 )
		{
			if( v[6] == 1.0 )
				team = tf_teams::Team::Rebel;
			else if( v[6] == 2.0 )
				team = tf_teams::Team::SpecialForce;
			else if( v[6] != 0.0 )
			{
				NoteBad( stats, lineNo, LineError::Team );
				continue;
			}
		}
		if( n >= cap )
		{
			stats.ignored++;
			continue;
		}
		Point &p = out[n++];
		for( int k = 0; k < 3; k++ )
		{
			p.origin[k] = (float)v[k];
			p.body[k] = (float)v[3 + k];
			p.view[k] = nTok == 10 ? (float)v[7 + k] : p.body[k];
		}
		p.hasView = nTok == 10;
		p.team = team;
		p.line = lineNo;
	}
	stats.parsed = n;
	return n;
}

bool FileName( const char *map, char *out, int outSize )
{
	if( !map || !out || !map[0] )
		return false;
	const int len = (int)strlen( map );
	if( len > kMaxMapName )
		return false;
	for( int i = 0; i < len; i++ )
		if( map[i] == '/' || map[i] == '\\' || map[i] == ':' )
			return false;
	if( strstr( map, ".." ))
		return false;
	static const char kPrefix[] = "maps/", kSuffix[] = ".spawns.cfg";
	const int total = (int)sizeof( kPrefix ) - 1 + len + (int)sizeof( kSuffix ) - 1;
	if( outSize < total + 1 )
		return false;
	memcpy( out, kPrefix, sizeof( kPrefix ) - 1 );
	memcpy( out + sizeof( kPrefix ) - 1, map, len );
	memcpy( out + sizeof( kPrefix ) - 1 + len, kSuffix, sizeof( kSuffix ));
	return true;
}

bool ModeUsesFile( tf_game_mode::Mode m )
{
	return m == tf_game_mode::Mode::TeamDeathmatch || m == tf_game_mode::Mode::FreeForAll || m == tf_game_mode::Mode::Zombie;
}

bool TeamAllows( tf_teams::Team pointTeam, tf_teams::Team playerTeam, bool modeHasTeams )
{
	if( !modeHasTeams )
		return true;
	return pointTeam == tf_teams::Team::Unassigned || pointTeam == playerTeam;
}

float NormalizeAngle( float a )
{
	a = fmodf( a, 360.0f );
	if( a > 180.0f )
		a -= 360.0f;
	else if( a <= -180.0f )
		a += 360.0f;
	return a == 0.0f ? 0.0f : a;	// no negative zero
}

SpawnView ViewFor( const Point &p )
{
	SpawnView r = {};
	const float *src = p.hasView ? p.view : p.body;
	for( int k = 0; k < 3; k++ )
		r.angles[k] = NormalizeAngle( src[k] );
	if( r.angles[0] > kMaxViewPitch )
	{
		r.angles[0] = kMaxViewPitch;
		r.pitchClamped = true;
	}
	else if( r.angles[0] < -kMaxViewPitch )
	{
		r.angles[0] = -kMaxViewPitch;
		r.pitchClamped = true;
	}
	r.rollIgnored = r.angles[2] != 0.0f || ( p.hasView && NormalizeAngle( p.body[2] ) != 0.0f );
	r.angles[2] = 0.0f;
	r.disagree = p.hasView && fabsf( NormalizeAngle( p.body[1] - p.view[1] )) > 1.0f;
	return r;
}

Reason Decide( bool modeUses, bool nameOk, bool found, int bytes, int parsed, int usable )
{
	if( !modeUses )
		return Reason::Off;
	if( !nameOk )
		return Reason::BadName;
	if( !found )
		return Reason::Missing;
	if( bytes > kMaxFileBytes )
		return Reason::TooLarge;
	if( parsed <= 0 )
		return Reason::Empty;
	if( usable < kMinPoints )
		return Reason::TooFew;
	return Reason::Used;
}

const char *ReasonName( Reason r )
{
	switch( r )
	{
	case Reason::Used: return "used";
	case Reason::Off: return "off";
	case Reason::BadName: return "bad-name";
	case Reason::Missing: return "missing";
	case Reason::Empty: return "empty";
	case Reason::TooLarge: return "too-large";
	case Reason::TooFew: return "too-few";
	}
	return "";
}

const char *LineErrorName( LineError e )
{
	switch( e )
	{
	case LineError::None: return "";
	case LineError::Columns: return "columns";
	case LineError::Number: return "number";
	case LineError::Range: return "range";
	case LineError::Team: return "team";
	case LineError::TooLong: return "too-long";
	}
	return "";
}
}
