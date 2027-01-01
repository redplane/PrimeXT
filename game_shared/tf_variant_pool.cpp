/*
tf_variant_pool.cpp - Tactical Force P15db.5: see tf_variant_pool.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_variant_pool.h"
#include <string.h>

namespace tf_variant_pool
{
namespace
{
int Pick( RollFn roll, void *user, int n )
{
	const float r = roll ? roll( user ) : 0.0f;
	int k = (int)( r * (float)n );
	return k < 0 ? 0 : ( k >= n ? n - 1 : k );
}
}

Pool Build( const tf_weapon_attach::Support *rows, int count, RollFn roll, void *user )
{
	Pool pool;
	if( !rows || count <= 0 )
		return pool;
	for( int i = 0; i < count; i++ )
	{
		if( !rows[i].classname || CountFor( pool, rows[i].classname ) >= kVariantsPerGun )
			continue;	// one variant per gun
		Variant var;
		var.classname = rows[i].classname;
		for( int s = 0; s < tf_weapon_attach::kSlotKinds; s++ )
		{
			tf_weapon_attach::ItemId list[8];
			int n = 0;
			for( int j = 0; j < count && n < 8; j++ )
			{
				const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( rows[j].item );
				if( rows[j].classname && !strcmp( rows[j].classname, rows[i].classname ) && it && (int)it->slot == s )
					list[n++] = rows[j].item;
			}
			if( n > 0 )
				var.attach.item[s] = list[Pick( roll, user, n )];
		}
		if( tf_weapon_attach::IsEmpty( var.attach ))
			continue;
		var.name = tf_weapon_attach::NameFor( var.attach );
		pool.variants.push_back( var );
	}
	return pool;
}

Pool BuildFromTable( RollFn roll, void *user )
{
	std::vector<tf_weapon_attach::Support> rows;
	for( int i = 0; i < tf_weapon_attach::SupportCount(); i++ )
		rows.push_back( tf_weapon_attach::SupportAt( i ));
	return Build( rows.data(), (int)rows.size(), roll, user );
}

int CountFor( const Pool &p, const char *classname )
{
	int n = 0;
	for( const Variant &v : p.variants )
		if( classname && v.classname == classname )
			n++;
	return n;
}

int Draw( const Pool &p, const char *classname, float roll )
{
	const int n = CountFor( p, classname );
	if( n == 0 )
		return -1;
	int k = (int)( roll * (float)( n + 1 ));
	if( k < 0 ) k = 0;
	if( k > n ) k = n;
	if( k == 0 )
		return -1;
	int seen = 0;
	for( int i = 0; i < (int)p.variants.size(); i++ )
	{
		if( p.variants[i].classname != classname )
			continue;
		if( ++seen == k )
			return i;
	}
	return -1;
}

std::string ListText( const Pool &p )
{
	std::string out;
	for( const Variant &v : p.variants )
	{
		if( !out.empty() )
			out += ",";
		out += v.classname + ":" + v.name;
	}
	return out;
}
}
