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
Pool Build( const tf_weapon_attach::Support *rows, int count, RollFn roll, void *user )
{
	// P15de.1 (R6): one variant per support row (a class and one of its items), each with that one item: the 9 scope guns get an ACOG and an 8x variant.
	// The draw then gives Default or one of them with equal chance. `roll` is kept in the signature (the P15db per-slot pick) but no longer needed.
	(void)roll; (void)user;
	Pool pool;
	if( !rows || count <= 0 )
		return pool;
	for( int i = 0; i < count; i++ )
	{
		const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( rows[i].item );
		if( !rows[i].classname || !it )
			continue;
		Variant var;
		var.classname = rows[i].classname;
		var.attach.item[(int)it->slot] = rows[i].item;
		bool dup = false;
		for( const Variant &v : pool.variants )
			dup = dup || ( v.classname == var.classname && tf_weapon_attach::Same( v.attach, var.attach ));
		if( dup )
			continue;	// a repeated support row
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
