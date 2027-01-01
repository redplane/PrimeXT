/*
tf_variant_names.cpp - Tactical Force P15db.1: see tf_variant_names.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_variant_names.h"
#include <string.h>
#include <stdio.h>

namespace tf_variant_names
{
bool AnyName( const Names &n )
{
	return n.name[0][0] || n.name[1][0];
}

const char *BadName( Bad b )
{
	switch( b )
	{
	case Bad::Args: return "args";
	case Bad::Version: return "version";
	case Bad::Wire: return "wire";
	default: return "none";
	}
}

Request ParseRequest( int argc, const char *const *argv )
{
	using namespace tf_loadout_choice;
	Request r;
	if( argc != kArgCount || !argv || !argv[0] || !argv[1] || !argv[2] || !argv[3] || !argv[4] )
	{
		r.bad = Bad::Args;
		return r;
	}
	if( strlen( argv[1] ) != 1 || argv[1][0] - '0' != kNamesVersion )
	{
		r.bad = Bad::Version;
		return r;
	}
	const size_t wl = strlen( argv[2] );
	if( wl == 0 || wl > (size_t)kMaxWireLength )
	{
		r.bad = Bad::Wire;
		return r;
	}
	memcpy( r.wire, argv[2], wl + 1 );
	const Parsed p = ParseWire( r.wire, nullptr );
	for( int i = 0; i < 2; i++ )
	{
		const char *n = argv[3 + i];
		if( !n[0] )
			continue;		// Default
		const VariantName v = CheckVariantName( n );
		if( v != VariantName::Ok )
		{
			r.why[i] = v;
			continue;
		}
		if( p.malformed != Malformed::None || tf_weapon_attach::IsEmpty( p.loadout.attach[i] ))
		{
			r.noAttachment[i] = true;	// a name belongs to a variant, and a variant has an attachment
			continue;
		}
		memcpy( r.names.name[i], n, strlen( n ) + 1 );
	}
	return r;
}

void Table::Put( const char *wire, const Names &n )
{
	if( !wire )
		return;
	int at = -1;
	for( int i = 0; i < m_count; i++ )
		if( !strcmp( m_entry[i].wire, wire ))
			at = i;
	if( at < 0 )
	{
		at = m_count < kMaxNameSets ? m_count++ : kMaxNameSets - 1;	// a full table drops its oldest
	}
	for( int i = at; i > 0; i-- )
		m_entry[i] = m_entry[i - 1];
	snprintf( m_entry[0].wire, sizeof( m_entry[0].wire ), "%s", wire );
	m_entry[0].names = n;
}

const Names *Table::Find( const char *wire ) const
{
	if( !wire )
		return nullptr;
	for( int i = 0; i < m_count; i++ )
		if( !strcmp( m_entry[i].wire, wire ))
			return &m_entry[i].names;
	return nullptr;
}

bool Format( char *out, int size, const char *wire, const Names &n )
{
	if( !out || size <= 0 || !wire )
		return false;
	const int len = snprintf( out, size, "%s %d \"%s\" \"%s\" \"%s\"", kCommand, kNamesVersion, wire, n.name[0], n.name[1] );
	return len > 0 && len < size;
}
}
