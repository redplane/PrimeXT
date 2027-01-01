/*
tf_variant_pool_server.cpp - Tactical Force P15db.5: see tf_variant_pool_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_variant_pool_server.h"
#include "tf_attach_server.h"
#include "tf_variant_pool.h"
#include <string.h>

namespace tf_variant_pool_server
{
namespace
{
tf_variant_pool::Pool g_pool;
#ifdef TF_DEV_TESTS
float g_devRoll = -1.0f;
#endif

float RollOne( void * )
{
	return RANDOM_FLOAT( 0.0f, 0.999999f );
}

bool IsBot( const CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }
}

void BeginMap( void )
{
	g_pool = tf_variant_pool::Pool();
	if( !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;		// single-player: bots and Gun game do not exist, no pool
	g_pool = tf_variant_pool::BuildFromTable( RollOne, nullptr );
	ALERT( at_console, "TFVARIANT pool map=%s n=%d list=%s\n", STRING( gpGlobals->mapname ), (int)g_pool.variants.size(), tf_variant_pool::ListText( g_pool ).c_str());
}

void EndMap( void )
{
	if( g_pool.variants.empty())
		return;
	g_pool = tf_variant_pool::Pool();
	ALERT( at_console, "TFVARIANT pool cleared\n" );
}

int PoolSize( void )
{
	return (int)g_pool.variants.size();
}

const char *NameOf( int index )
{
	if( index < 0 || index >= (int)g_pool.variants.size())
		return "";
	return g_pool.variants[index].name.c_str();
}

CBasePlayerItem *FindGiven( CBasePlayer *pl, const char *classname )
{
	if( !pl || !classname )
		return nullptr;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( it->pev && !strcmp( STRING( it->pev->classname ), classname ))
				return it;
	return nullptr;
}

int DrawAndMount( CBasePlayer *pl, CBasePlayerItem *item, const char *why, int forced )
{
	if( !pl || !item || !item->pev )
		return -1;
	const char *cls = STRING( item->pev->classname );
	const int n = tf_variant_pool::CountFor( g_pool, cls );
	if( n == 0 )
		return -1;	// a gun with no pool variant (the HK USP): always Default, no roll consumed
	float roll = -1.0f;
	int idx = forced;
	if( forced == kDraw )
	{
		roll = RANDOM_FLOAT( 0.0f, 0.999999f );
#ifdef TF_DEV_TESTS
		if( g_devRoll >= 0.0f )
			roll = g_devRoll;
#endif
		idx = tf_variant_pool::Draw( g_pool, cls, roll );
	}
	else if( forced >= (int)g_pool.variants.size() || ( forced >= 0 && g_pool.variants[forced].classname != cls ))
		idx = -1;	// a kept index the new pool does not hold for this gun: Default
	ALERT( at_console, "TFVARIANT draw player=%d bot=%d gun=%s variant=%s why=%s roll=%s\n", pl->entindex(), IsBot( pl ) ? 1 : 0, cls,
		idx >= 0 ? g_pool.variants[idx].name.c_str() : "Default", why ? why : "?", forced == kDraw ? UTIL_VarArgs( "%.3f", roll ) : "kept" );
	if( idx >= 0 )
		tf_attach_server::Mount( pl, item, g_pool.variants[idx].attach, why );
	return idx;
}

#ifdef TF_DEV_TESTS
void DevSetRoll( float roll )
{
	g_devRoll = roll;
}
#endif
}
