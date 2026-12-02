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

#define TF_MAP_FILTER_ROW( name, kind ) { #name, RemovedKind::kind },
const RemovedClass kFiltered[] = {
	TF_FILTERED_HL_CLASSNAMES( TF_MAP_FILTER_ROW )
};
#undef TF_MAP_FILTER_ROW

constexpr int kKinds = 7;
int g_removed[kKinds] = { 0, 0, 0, 0, 0, 0, 0 };
int g_bombSites[3] = { 0, 0, 0 };	// P15b: func_bomb_target, info_bomb_target, weapon_c4
bool g_loadingMapEntities = false;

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

const RemovedClass *FindAny( const char *classname )
{
	const RemovedClass *r = Find( classname );
	if( r || !classname || !*classname )
		return r;
	for( const RemovedClass &f : kFiltered )
		if( EqualNoCase( f.classname, classname ))
			return &f;
	return nullptr;
}

int FilteredCount( void ) { return (int)( sizeof( kFiltered ) / sizeof( kFiltered[0] )); }

const RemovedClass *FilteredAt( int index )
{
	return ( index >= 0 && index < FilteredCount()) ? &kFiltered[index] : nullptr;
}

bool IsRestorable( RemovedKind kind )
{
	return kind == RemovedKind::HLNpc || kind == RemovedKind::HLItem || kind == RemovedKind::HLGrenade || kind == RemovedKind::HLVoice;
}

const char *GroupName( RemovedKind kind )
{
	switch( kind )
	{
	case RemovedKind::HLWeapon: return "weapons";
	case RemovedKind::HLAmmo: return "ammo";
	case RemovedKind::HEVItem: return "hev";
	case RemovedKind::HLNpc: return "npcs";
	case RemovedKind::HLItem: return "items";
	case RemovedKind::HLGrenade: return "grenades";
	case RemovedKind::HLVoice: return "voice";
	}
	return "";
}

unsigned ParseAllowList( const char *list, int *unknown )
{
	unsigned mask = 0;
	int bad = 0;
	if( list )
	{
		char token[32];
		const char *p = list;
		while( *p )
		{
			while( *p == ' ' || *p == ',' || *p == ';' || *p == '\t' )
				p++;
			int n = 0;
			while( *p && *p != ' ' && *p != ',' && *p != ';' && *p != '\t' )
			{
				if( n < (int)sizeof( token ) - 1 )
					token[n++] = *p;
				p++;
			}
			if( !n )
				continue;
			token[n] = 0;
			if( EqualNoCase( token, "all" ))
			{
				for( int k = 0; k < kKinds; k++ )
					if( IsRestorable( (RemovedKind)k ))
						mask |= 1u << k;
				continue;
			}
			bool found = false;
			for( int k = 0; k < kKinds; k++ )
				if( IsRestorable( (RemovedKind)k ) && EqualNoCase( token, GroupName( (RemovedKind)k )))
				{
					mask |= 1u << k;
					found = true;
				}
			if( !found )
				bad++;
		}
	}
	if( unknown )
		*unknown = bad;
	return mask;
}

const RemovedClass *Blocks( const char *classname, unsigned allowMask )
{
	const RemovedClass *r = FindAny( classname );
	if( !r )
		return nullptr;
	if( IsRestorable( r->kind ) && ( allowMask & ( 1u << (int)r->kind )))
		return nullptr;
	return r;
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
	for( int i = 0; i < 3; i++ )
		g_bombSites[i] = 0;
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


bool IsBombSiteClass( const char *classname, bool mapLoading )
{
	if( !classname || !*classname )
		return false;
	if( EqualNoCase( classname, "func_bomb_target" ) || EqualNoCase( classname, "info_bomb_target" ))
		return true;
	return mapLoading && EqualNoCase( classname, "weapon_c4" );
}

bool ShouldRemove( const char *classname, bool keepsBombSites, bool mapLoading )
{
	return !keepsBombSites && IsBombSiteClass( classname, mapLoading );
}

bool LoadingMapEntities( void ) { return g_loadingMapEntities; }
void SetLoadingMapEntities( bool loading ) { g_loadingMapEntities = loading; }

void NoteBombSiteRemoved( const char *classname )
{
	if( !classname )
		return;
	if( EqualNoCase( classname, "func_bomb_target" ))
		g_bombSites[0]++;
	else if( EqualNoCase( classname, "info_bomb_target" ))
		g_bombSites[1]++;
	else if( EqualNoCase( classname, "weapon_c4" ))
		g_bombSites[2]++;
}

int BombSiteRemoved( BombSiteKind kind )
{
	const int i = (int)kind;
	return ( i >= 0 && i < 3 ) ? g_bombSites[i] : 0;
}

}
