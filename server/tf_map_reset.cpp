/*
tf_map_reset.cpp - Tactical Force P15j: the map back to its start at a round restart (see tf_map_reset.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_map_reset.h"
#include "tf_map_reset_rules.h"
#include <string>
#include <vector>

extern int ED_SpawnEdict( edict_t *ent );
extern void DispatchKeyValue( edict_t *pentKeyvalue, KeyValueData *pkvd );

namespace tf_map_reset
{
namespace
{
struct KV { std::string key, value; };
struct Record
{
	std::string classname, targetname;
	std::vector<KV> kvs;
	bool hasParent = false;
	EHANDLE live;
};
std::vector<Record> g_records;
std::vector<std::string> g_parents;	// every `parent` value of the map
std::vector<KV> g_current;

bool IsParentName( const std::string &name )
{
	if( name.empty()) return false;
	for( const std::string &p : g_parents )
		if( p == name ) return true;
	return false;
}

bool Alive( CBaseEntity *e )
{
	return e && e->edict() && !e->edict()->free && !( e->pev->flags & FL_KILLME );
}
}

void Begin( void ) { g_current.clear(); }

void Collect( const char *key, const char *value )
{
	if( key && value )
		g_current.push_back( KV{ key, value } );
}

void End( const char *classname, CBaseEntity *entity, bool isWorld )
{
	if( isWorld )
	{
		g_records.clear();
		g_parents.clear();
		g_current.clear();
		return;
	}
	bool hasParent = false;
	std::string targetname;
	for( const KV &kv : g_current )
	{
		if( kv.key == "parent" )
		{
			hasParent = true;
			g_parents.push_back( kv.value.substr( 0, kv.value.find( ':' )));	// "name:attachment"
		}
		else if( kv.key == "targetname" )
			targetname = kv.value;
	}
	if( IsRestorable( classname ) && entity )
	{
		Record r;
		r.classname = classname;
		r.targetname = targetname;
		r.kvs = g_current;
		r.hasParent = hasParent;
		r.live = entity;
		g_records.push_back( r );
	}
	g_current.clear();
}

void Seal( void )
{
	std::vector<Record> keep;
	for( Record &r : g_records )
		if( Alive( (CBaseEntity *)r.live ))
			keep.push_back( r );
	const size_t dropped = g_records.size() - keep.size();
	g_records.swap( keep );
	ALERT( at_console, "TFMAPRESET sealed records=%d refused=%d parents=%d\n", (int)g_records.size(), (int)dropped, (int)g_parents.size());
}

Result RestoreAll( void )
{
	Result res = { 0, 0, 0, 0 };
	res.records = (int)g_records.size();
	for( Record &r : g_records )
	{
		if( tf_map_reset::ShouldSkip( r.hasParent, IsParentName( r.targetname )))
		{
			res.skipped++;
			continue;
		}
		CBaseEntity *old = r.live;
		if( Alive( old ))
		{
			old->pev->solid = SOLID_NOT;	// the old one is gone at once (it is freed at the end of the frame)
			old->pev->effects |= EF_NODRAW;
			old->pev->targetname = 0;
			UTIL_Remove( old );
		}
		CBaseEntity *e = CreateEntityByName( r.classname.c_str());
		if( !e )
		{
			res.skipped++;
			continue;
		}
		for( const KV &kv : r.kvs )
		{
			KeyValueData kvd;
			kvd.szClassName = (char *)r.classname.c_str();
			kvd.szKeyName = (char *)kv.key.c_str();
			kvd.szValue = (char *)kv.value.c_str();
			kvd.fHandled = false;
			DispatchKeyValue( e->edict(), &kvd );
		}
		if( !ED_SpawnEdict( e->edict()) || !Alive( e ))
		{
			res.skipped++;
			continue;
		}
		r.live = e;
		res.restored++;
	}
	for( int i = 0; i < 2; i++ )
	{
		const char *cls = i == 0 ? "gib" : "grenade";
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
		{
			UTIL_Remove( e );
			res.debris++;
		}
	}
	return res;
}

int CountLive( int &total, const char *classname )
{
	int live = 0;
	total = 0;
	for( const Record &r : g_records )
	{
		if( r.classname != classname ) continue;
		total++;
	}
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, classname )) != nullptr )
		if( Alive( e ) && e->pev->solid != SOLID_NOT && !( e->pev->effects & EF_NODRAW ))
			live++;
	return live;
}
}
