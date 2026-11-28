/*
tf_map_filter.cpp - Tactical Force P11a: the list of removed Half-Life classnames (see tf_map_filter.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_map_filter.h"

namespace tf_map_filter {
namespace {

#define TF_MAP_FILTER_ROW( name, kind ) { #name, RemovedKind::kind },
const RemovedClass kList[] = {
	TF_REMOVED_HL_CLASSNAMES( TF_MAP_FILTER_ROW )
};
#undef TF_MAP_FILTER_ROW

constexpr int kKinds = 3;
int g_removed[kKinds] = { 0, 0, 0 };

char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool EqualNoCase( const char *a, const char *b )
{
	while( *a && *b )
	{
		if( Lower( *a ) != Lower( *b ))
			return false;
		a++;
		b++;
	}
	return *a == *b;
}

bool KindInRange( RemovedKind kind ) { return (int)kind >= 0 && (int)kind < kKinds; }

}

const RemovedClass *Find( const char *classname )
{
	if( !classname || !*classname )
		return nullptr;
	for( const RemovedClass &r : kList )
		if( EqualNoCase( r.classname, classname ))
			return &r;
	return nullptr;
}

int Count( void ) { return (int)( sizeof( kList ) / sizeof( kList[0] )); }

const RemovedClass *At( int index )
{
	return ( index >= 0 && index < Count()) ? &kList[index] : nullptr;
}

void NoteRemoved( RemovedKind kind )
{
	if( KindInRange( kind ))
		g_removed[(int)kind]++;
}

void ResetCounters( void )
{
	for( int i = 0; i < kKinds; i++ )
		g_removed[i] = 0;
}

int RemovedCount( RemovedKind kind ) { return KindInRange( kind ) ? g_removed[(int)kind] : 0; }

int RemovedTotal( void )
{
	int n = 0;
	for( int i = 0; i < kKinds; i++ )
		n += g_removed[i];
	return n;
}

}
