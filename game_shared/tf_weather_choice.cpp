/*
tf_weather_choice.cpp - Tactical Force P15ck.2: the host's weather choices (see tf_weather_choice.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_choice.h"

namespace tf_weather_choice
{
namespace
{
const char *const kKindWords[] = { "random", "off", "clear", "rain", "snow", "fog", "storm" };
const char *const kKindLabels[] = { "Random", "Off", "Clear", "Rain", "Snow", "Fog", "Thunderstorm" };
const char *const kTimeWords[] = { "random", "original", "dawn", "dusk", "night" };
const char *const kTimeLabels[] = { "Random", "Original", "Dawn", "Dusk", "Night" };

char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }
bool IsSpace( char c ) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool WordIs( const char *b, const char *e, const char *word )
{
	const char *w = word;
	for( const char *p = b; p < e; p++, w++ )
		if( !*w || Lower( *p ) != *w )
			return false;
	return *w == 0;
}

template<typename E> bool Parse( const char *value, const char *const *words, int count, E &out )
{
	out = (E)0;
	if( !value )
		return true;
	const char *b = value;
	while( *b && IsSpace( *b ))
		b++;
	const char *e = b;
	while( *e )
		e++;
	while( e > b && IsSpace( e[-1] ))
		e--;
	if( b == e )
		return true;
	for( int i = 0; i < count; i++ )
		if( WordIs( b, e, words[i] ))
		{
			out = (E)i;
			return true;
		}
	return false;
}
}

const char *SettingWord( HostKind k ) { return (int)k >= 0 && k < HostKind::Count ? kKindWords[(int)k] : ""; }
const char *SettingWord( HostTime t ) { return (int)t >= 0 && t < HostTime::Count ? kTimeWords[(int)t] : ""; }
const char *Label( HostKind k ) { return (int)k >= 0 && k < HostKind::Count ? kKindLabels[(int)k] : ""; }
const char *Label( HostTime t ) { return (int)t >= 0 && t < HostTime::Count ? kTimeLabels[(int)t] : ""; }
bool FromSetting( const char *word, HostKind &out ) { return Parse( word, kKindWords, (int)HostKind::Count, out ); }
bool FromSetting( const char *word, HostTime &out ) { return Parse( word, kTimeWords, (int)HostTime::Count, out ); }
bool OfferedInDark( HostKind k ) { return k != HostKind::Snow; }
bool OfferedInDark( HostTime t ) { return t != HostTime::Original && t != HostTime::Dawn; }

void ParseVote( const char *text, HostTime &t, HostKind &k )
{
	t = HostTime::Random;
	k = HostKind::Random;
	if( !text )
		return;
	char first[24] = "", second[24] = "";
	int n = 0;
	const char *p = text;
	while( *p && IsSpace( *p ))
		p++;
	while( *p && !IsSpace( *p ))
	{
		if( n < 23 )
			first[n++] = *p;
		p++;
	}
	first[n] = 0;
	n = 0;
	while( *p && IsSpace( *p ))
		p++;
	while( *p && !IsSpace( *p ))
	{
		if( n < 23 )
			second[n++] = *p;
		p++;
	}
	second[n] = 0;
	FromSetting( first, t );
	FromSetting( second, k );
}

void FormatVote( HostTime t, HostKind k, char *out, int size )
{
	if( !out || size <= 0 )
		return;
	const char *a = SettingWord( t ), *b = SettingWord( k );
	int n = 0;
	for( ; *a && n < size - 1; a++ )
		out[n++] = *a;
	if( n < size - 1 )
		out[n++] = ' ';
	for( ; *b && n < size - 1; b++ )
		out[n++] = *b;
	out[n] = 0;
}
}
