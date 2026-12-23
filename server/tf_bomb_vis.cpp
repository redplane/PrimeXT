/*
tf_bomb_vis.cpp - Tactical Force P15e (design 3.9): who may know where the bomb is (see tf_bomb_vis.h)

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
#include "gamerules/tf_mode.h"
#include "tf_bomb_vis.h"
#include "tf_bomb.h"
#include "tf_bomb_rules.h"
#include "tf_radar.h"
#include "tf_teams.h"
#include "entities/tf_planted_c4.h"

namespace
{
float g_nextUpdate = 0.0f;
bool g_sfSees[3] = { false, false, false };	// by Kind
bool g_sfDefusing = false;
bool g_loggedSees[3] = { false, false, false };
bool g_loggedDefusing = false;
int g_seer[3] = { 0, 0, 0 };		// P15cf.1: the first living Special Force player who saw a bomb of that Kind (the last computed answer; 0 = nobody)
float g_lastSent[33];
int g_lastAllowed[33][3];	// per client and Kind: -1 unknown, 0 refused, 1 allowed (the log of 'who is sent the entity')

bool BombDefuse( void )
{
	return g_pGameRules && g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::BombDefuse;
}

bool CarriesBomb( CBasePlayer *p )
{
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( it->TF_IsBomb())
				return true;
	return false;
}

// the bomb or a dropped C4 lies on the floor: the line goes to the point 4 u above its origin (design 3.9)
int g_lastSeerFound = 0;
bool AnySpecialForceSees( CBaseEntity *target, bool isPlayer = false )
{
	g_lastSeerFound = 0;
	const Vector point = target->pev->origin + Vector( 0, 0, 4 );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && ( isPlayer ? TFRadar_IsSpottedBy( p, target ) : TFRadar_IsPointSpottedBy( p, point, target )))
		{
			g_lastSeerFound = i;
			return true;
		}
	}
	return false;
}
}

namespace tf_bomb_vis
{
const char *KindName( Kind k )
{
	switch( k )
	{
	case Kind::Carried: return "carried";
	case Kind::Dropped: return "dropped";
	case Kind::Planted: return "planted";
	}
	return "?";
}

void Reset( void )
{
	g_nextUpdate = 0.0f;
	for( int k = 0; k < 3; k++ )
	{
		g_sfSees[k] = g_loggedSees[k] = false;
		g_seer[k] = 0;
	}
	g_sfDefusing = g_loggedDefusing = false;
	for( float &t : g_lastSent )
		t = -100.0f;
	for( int c = 0; c < 33; c++ )
		for( int k = 0; k < 3; k++ )
			g_lastAllowed[c][k] = -1;
}

void Update( void )
{
	if( !BombDefuse() || gpGlobals->time < g_nextUpdate )
		return;
	g_nextUpdate = gpGlobals->time + 0.1f;

	bool sees[3] = { false, false, false };
	int seer[3] = { 0, 0, 0 };
	Vector at[3] = { g_vecZero, g_vecZero, g_vecZero };	// for the log only

	// the planted bomb
	CPlantedC4 *planted = tf_bomb::Planted();
	const bool defusing = planted && planted->IsArmed() && planted->DefuseActive();
	if( planted && planted->GetState() != CPlantedC4::Exploded )	// armed or defused (the dead model obeys the same rule); a blown bomb is gone
	{
		sees[(int)Kind::Planted] = AnySpecialForceSees( planted );
		seer[(int)Kind::Planted] = sees[(int)Kind::Planted] ? g_lastSeerFound : 0;
		at[(int)Kind::Planted] = planted->pev->origin;
	}

	// a dropped C4: a weaponbox holding it, or a map pickup lying in the world
	CBaseEntity *e = nullptr;
	while( ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		if( e->TF_BombKind() == 1 )
		{
			at[(int)Kind::Dropped] = e->pev->origin;
			if( AnySpecialForceSees( e ))
			{
				sees[(int)Kind::Dropped] = true;
				seer[(int)Kind::Dropped] = g_lastSeerFound;
				break;
			}
		}
	e = nullptr;
	while( !sees[(int)Kind::Dropped] && ( e = UTIL_FindEntityByClassname( e, "weapon_c4" )) != nullptr )
		if( e->TF_BombKind() == 1 && AnySpecialForceSees( e ))
		{
			sees[(int)Kind::Dropped] = true;
			seer[(int)Kind::Dropped] = g_lastSeerFound;
		}

	// a carried C4: the carrier (a Rebel player) is in a Special Force player's sight
	for( int i = 1; i <= gpGlobals->maxClients && !sees[(int)Kind::Carried]; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		if( CarriesBomb( p ) && AnySpecialForceSees( p, true ))
		{
			sees[(int)Kind::Carried] = true;
			seer[(int)Kind::Carried] = g_lastSeerFound;
		}
	}

	for( int k = 0; k < 3; k++ )
	{
		g_sfSees[k] = sees[k];
		g_seer[k] = seer[k];
		const bool d = k == (int)Kind::Planted && defusing;
		if(( sees[k] != g_loggedSees[k] ) || ( k == (int)Kind::Planted && d != g_loggedDefusing ))
		{
			g_loggedSees[k] = sees[k];
			if( k == (int)Kind::Planted )
				g_loggedDefusing = d;
			ALERT( at_aiconsole, "TFBOMBVIS sf=%d why=%s kind=%s at=(%.0f %.0f %.0f)\n", ( sees[k] || d ) ? 1 : 0, sees[k] ? "seen" : ( d ? "defusing" : "hidden" ), KindName( (Kind)k ), at[k].x, at[k].y, at[k].z );
		}
	}
	g_sfDefusing = defusing;
}

bool Current( CBaseEntity *&ent, Kind &kind, CBasePlayer *&carrier )
{
	ent = nullptr;
	carrier = nullptr;
	kind = Kind::Carried;
	if( !BombDefuse())
		return false;

	CPlantedC4 *planted = tf_bomb::Planted();
	if( planted && planted->GetState() != CPlantedC4::Exploded )
	{
		ent = planted;
		kind = Kind::Planted;
		return true;
	}

	CBaseEntity *e = nullptr;
	while( ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		if( e->TF_BombKind() == 1 )
		{
			ent = e;
			kind = Kind::Dropped;
			return true;
		}
	e = nullptr;
	while( ( e = UTIL_FindEntityByClassname( e, "weapon_c4" )) != nullptr )
		if( e->TF_BombKind() == 1 )
		{
			ent = e;
			kind = Kind::Dropped;
			return true;
		}

	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::Rebel && CarriesBomb( p ))
		{
			carrier = p;
			kind = Kind::Carried;
			return true;
		}
	}
	return false;
}

bool SpecialForceSees( Kind k )
{
	return g_sfSees[(int)k];
}

int SeenBy( Kind k )
{
	return g_sfSees[(int)k] ? g_seer[(int)k] : 0;
}

bool AllowsClient( CBasePlayer *client, Kind k )
{
	if( !BombDefuse())
		return true;
	if( !client )
		return false;
	return tf_bomb_rules::KnowsBomb( (int)client->m_tfTeam, g_sfSees[(int)k], k == Kind::Planted && g_sfDefusing );
}

bool AllowsEntity( CBaseEntity *ent, CBasePlayer *client )
{
	if( !ent )
		return true;
	const int kind = ent->TF_BombKind();
	if( kind != 1 && kind != 2 )
		return true;
	const Kind k = kind == 2 ? Kind::Planted : Kind::Dropped;
	const bool allowed = AllowsClient( client, k );
	const int ci = client ? client->entindex() : 0;
	if( ci >= 1 && ci < 33 && g_lastAllowed[ci][(int)k] != ( allowed ? 1 : 0 ))
	{
		g_lastAllowed[ci][(int)k] = allowed ? 1 : 0;	// logged on change only: the entity of this client is sent / not sent from now on
		ALERT( at_aiconsole, "TFBOMBVIS entity client=%d team=%d kind=%s %s at=(%.0f %.0f %.0f)\n", ci, (int)client->m_tfTeam, KindName( k ), allowed ? "sent" : "withheld", ent->pev->origin.x, ent->pev->origin.y, ent->pev->origin.z );
	}
	return allowed;
}

void NoteSent( int clientIndex, float now )
{
	if( clientIndex >= 1 && clientIndex < 33 )
		g_lastSent[clientIndex] = now;
}

bool WasSent( int clientIndex, float now )
{
	if( clientIndex < 1 || clientIndex >= 33 )
		return false;
	return now - g_lastSent[clientIndex] < 0.35f;
}
}
