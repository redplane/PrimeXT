/*
tf_bot_route_learn_server.cpp - Tactical Force P15cx.2 (H158): see tf_bot_route_learn_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "filesystem_utils.h"
#include "bot/tf_bot_route_learn_server.h"
#include "bot/tf_bot_flank_run.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <stdio.h>
#include <vector>

namespace tf_bot_route_learn_server
{
namespace
{
tf_bot_route_learn::Store g_store;
tf_bot_route_learn::Key g_key;
char g_map[32] = "";
bool g_loaded = false, g_keyValid = false, g_dirty = false;
int g_gen = -1;

void PathOf( char *out, int size ) { snprintf( out, size, "maps/%s.tfroutes", g_map ); }

bool BuildKey( void )
{
	g_keyValid = false;
	char path[96];
	snprintf( path, sizeof( path ), "maps/%s.bsp", g_map );
	std::vector<uint8_t> bsp;
	if( !fs::LoadFileToBuffer( path, bsp ) || bsp.empty())
		return false;
	memset( &g_key, 0, sizeof( g_key ));
	strncpy( g_key.mapName, g_map, sizeof( g_key.mapName ) - 1 );
	g_key.bspSize = (int32_t)bsp.size();
	g_key.bspHash = tf_bot_route_learn::Store::Fnv1a64( bsp.data(), bsp.size());
	g_key.navSource = (uint32_t)tf_nav_world::Source();
	// the navigation data: the node floors and the link count (the same graph gives the same hash)
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	std::vector<int32_t> flat;
	flat.reserve( (size_t)gr.Count() * 3 + 1 );
	flat.push_back( gr.Count());
	for( int i = 0; i < gr.Count(); i++ )
	{
		const tf_nav::Node &n = gr.At( i );
		flat.push_back( (int32_t)n.floor.x );
		flat.push_back( (int32_t)n.floor.y );
		flat.push_back( (int32_t)n.floor.z );
	}
	g_key.navHash = tf_bot_route_learn::Store::Fnv1a64( (const uint8_t *)flat.data(), flat.size() * sizeof( int32_t ));
	g_keyValid = true;
	return true;
}
}

void Reset( void )
{
	g_loaded = false;
	g_keyValid = false;
	g_dirty = false;
	g_gen = -1;
	g_store.Clear();
	g_map[0] = 0;
}

tf_bot_route_learn::Store &Data( void ) { return g_store; }
void MarkDirty( void ) { g_dirty = true; }

bool Ensure( void )
{
#ifdef TF_DEV_TESTS
	if( tf_bot_flank_server::SfOld() || !tf_bot_flank_server::RescueOn())
		return false;
#endif
	const char *map = STRING( gpGlobals->mapname );
	if( g_loaded && g_gen == tf_nav_world::Generation() && !strncmp( g_map, map, sizeof( g_map ) - 1 ))
		return g_keyValid;
	strncpy( g_map, map, sizeof( g_map ) - 1 );
	g_map[sizeof( g_map ) - 1] = 0;
	g_loaded = true;
	g_gen = tf_nav_world::Generation();
	g_store.Clear();
	g_dirty = false;
	if( !BuildKey())
	{
		ALERT( at_console, "TFBOTFLANK route-learn load map=%s new why=no-bsp\n", g_map );
		return false;
	}
	char path[96];
	PathOf( path, sizeof( path ));
	std::vector<uint8_t> buf;
	const char *why = "missing";
	int records = 0;
	if( fs::LoadFileToBuffer( path, buf ) && !buf.empty())
	{
		tf_bot_route_learn::Why w = tf_bot_route_learn::Why::None;
		const tf_bot_route_learn::Check c = g_store.Parse( buf.data(), buf.size(), g_key, &w );
		if( c == tf_bot_route_learn::Check::Valid )
		{
			why = nullptr;
			records = g_store.Count();
		}
		else
		{
			why = tf_bot_route_learn::WhyName( w );
			g_dirty = true;		// a new file is written at the round end
		}
	}
	if( why )
		ALERT( at_console, "TFBOTFLANK route-learn load map=%s new why=%s\n", g_map, why );
	else
		ALERT( at_console, "TFBOTFLANK route-learn load map=%s records=%d\n", g_map, records );
	return true;
}

bool Save( const char *why )
{
	if( !g_loaded || !g_keyValid )
		return false;
	std::vector<uint8_t> bytes;
	g_store.Serialize( g_key, bytes );
	char path[96];
	PathOf( path, sizeof( path ));
	fs::File f( path, "wb" );
	if( !f.IsOpen())
	{
		ALERT( at_console, "TFBOTFLANK route-learn save map=%s failed why=cannot-open (the record stays in memory)\n", g_map );
		return false;
	}
	const int32_t wrote = f.Write( bytes.data(), (int32_t)bytes.size());
	f.Close();
	if( wrote != (int32_t)bytes.size())
	{
		ALERT( at_console, "TFBOTFLANK route-learn save map=%s failed why=short-write\n", g_map );
		return false;
	}
	g_dirty = false;
	ALERT( at_console, "TFBOTFLANK route-learn save map=%s records=%d bytes=%d why=%s\n", g_map, g_store.Count(), (int)bytes.size(), why ? why : "" );
	return true;
}

void LevelShutdown( void )
{
	if( g_loaded && g_dirty )
		Save( "map-end" );
}

#ifdef TF_DEV_TESTS
void DevReset( void )
{
	if( !Ensure())
		return;
	g_store.Clear();
	Save( "dev-reset" );
}

void DevCorrupt( void )
{
	char path[96];
	PathOf( path, sizeof( path ));
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( path, buf ) || buf.size() < 100 )
		return;
	buf[90] ^= 0xFF;
	fs::File f( path, "wb" );
	if( f.IsOpen())
	{
		f.Write( buf.data(), (int32_t)buf.size());
		f.Close();
	}
}
#endif
}
