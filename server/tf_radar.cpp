/*
tf_radar.cpp - minimap radar data for Tactical Force (P9)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "basemonster.h"
#include "gamerules.h"
#include "game.h"
#include "user_messages.h"
#include "tf_radar.h"
#include "tf_bomb_vis.h"
#include "tf_bomb_rules.h"
#include "tf_radar_order.h"
#include "tf_teams.h"
#include <algorithm>
#include <math.h>

#define TFRADAR_MAX_PLAYERS	32	// the engine limit of client slots

CTFRadar g_TFRadar;

cvar_t tf_radar = { "tf_radar", "1", FCVAR_SERVER };
cvar_t tf_radar_hz = { "tf_radar_hz", "5", FCVAR_SERVER };
cvar_t tf_radar_fov = { "tf_radar_fov", "100", FCVAR_SERVER };

#ifdef TF_DEV_TESTS
static void Cmd_TestRadar_f( void );
#endif

void TFRadar_RegisterCvars( void )
{
	CVAR_REGISTER( &tf_radar );
	CVAR_REGISTER( &tf_radar_hz );
	CVAR_REGISTER( &tf_radar_fov );
#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_test_radar", Cmd_TestRadar_f );
#endif
}

static short ClampCoord( float v )
{
	if( v > 32767.0f ) return 32767;
	if( v < -32767.0f ) return -32767;
	return (short)v;
}

static void WriteEntry( int entindex, int flags, const Vector &pos )
{
	WRITE_SHORT( entindex );
	WRITE_BYTE( flags );
	WRITE_SHORT( ClampCoord( pos.x ));
	WRITE_SHORT( ClampCoord( pos.y ));
	WRITE_SHORT( ClampCoord( pos.z ));
}

static int g_lastBombState[TFRADAR_MAX_PLAYERS + 1];	// per client: -1 no bomb exists, 0 it exists and the client got no entry, else the BombKind sent (log on change)
static const char *BombKindName( int k ) { return k == 1 ? "carried" : ( k == 2 ? "dropped" : ( k == 3 ? "planted" : "none" )); }

void CTFRadar::Reset( void )
{
	for( int &s : g_lastBombState )
		s = -2;
	m_flNext = 0.0f;
	m_iTraces = 0;
	m_flLogTime = 0.0f;
}

static bool SameSide( CBasePlayer *a, CBasePlayer *b )
{
	if( a == b )
		return true;
	if( !g_pGameRules->IsTeamplay( ))
		return false;
	return !Q_stricmp( a->m_szTeamName, b->m_szTeamName );
}

/*
==================
IsSpottedBy

the target's centre is inside the viewer's view cone and a clear line exists from the viewer's eye to
the target's eye, or to its centre if the first line is blocked
==================
*/
static bool SpottedBy( CBaseEntity *viewer, CBaseEntity *target, int &traces )
{
	Vector eye = viewer->EyePosition();
	Vector toTarget = target->Center() - eye;
	float dist = toTarget.Length();

	if( dist < 1.0f )
		return true;

	// view cone pre-check (cheap): no trace when the target is outside of it
	UTIL_MakeVectors( viewer->pev->v_angle );
	float cosHalf = cosf( bound( 30.0f, tf_radar_fov.value, 180.0f ) * 0.5f * (float)M_PI / 180.0f );
	if( DotProduct( gpGlobals->v_forward, toTarget * ( 1.0f / dist )) < cosHalf )
		return false;

	TraceResult tr;
	traces++;
	UTIL_TraceLine( eye, target->EyePosition(), ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
	if( tr.flFraction == 1.0f || tr.pHit == target->edict( ))
		return true;

	traces++;
	UTIL_TraceLine( eye, target->Center(), ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
	return tr.flFraction == 1.0f || tr.pHit == target->edict();
}

bool CTFRadar::IsSpottedBy( CBaseEntity *viewer, CBaseEntity *target )
{
	return SpottedBy( viewer, target, m_iTraces );
}

// P15e: the same test for the bomb visibility rule (design 3.9), no state
bool TFRadar_IsSpottedBy( CBaseEntity *viewer, CBaseEntity *target )
{
	int traces = 0;
	return SpottedBy( viewer, target, traces );
}

// P15e: the same cone and line for a point (an item lying on the floor: its origin is on the floor surface, so the line goes to the point 4 u above it)
bool TFRadar_IsPointSpottedBy( CBaseEntity *viewer, const Vector &point, CBaseEntity *target )
{
	const Vector eye = viewer->EyePosition();
	const Vector toPoint = point - eye;
	const float dist = toPoint.Length();
	if( dist < 1.0f )
		return true;
	UTIL_MakeVectors( viewer->pev->v_angle );
	const float cosHalf = cosf( bound( 30.0f, tf_radar_fov.value, 180.0f ) * 0.5f * (float)M_PI / 180.0f );
	if( DotProduct( gpGlobals->v_forward, toPoint * ( 1.0f / dist )) < cosHalf )
		return false;
	TraceResult tr;
	UTIL_TraceLine( eye, point, ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
	return tr.flFraction == 1.0f || ( target && tr.pHit == target->edict());
}

void CTFRadar::SendTo( CBasePlayer *client, const std::vector<CBaseEntity *> &teammates, const std::vector<CBaseEntity *> &spotted, const BombNow &bomb )
{
	// the bomb entry first, then nearest first, at most TFRADAR_MAX_ENTRIES (tf_radar_order)
	struct Entry { CBaseEntity *ent; int flags; Vector origin; };
	std::vector<Entry> entries;
	std::vector<tf_radar_order::Item> order;
	const int self = ENTINDEX( client->edict( ));

	const int team = (int)client->m_tfTeam;
	const bool alive = client->IsAlive();
	const tf_bomb_rules::BombKind rk = bomb.exists ? (tf_bomb_rules::BombKind)bomb.kind : tf_bomb_rules::BombKind::None;
	const bool knows = bomb.exists && tf_bomb_vis::AllowsClient( client, (tf_bomb_vis::Kind)( bomb.kind - 1 ));
	int bombSent = bomb.exists ? 0 : -1;

	auto add = [&]( CBaseEntity *ent, int flags, const Vector &origin, bool bombEntry )
	{
		Entry e = { ent, flags, origin };
		entries.push_back( e );
		tf_radar_order::Item it = { ( origin - client->pev->origin ).Length(), bombEntry, (int)entries.size() - 1 };
		order.push_back( it );
	};

	for( size_t i = 0; i < teammates.size(); i++ )
	{
		int flags = TFRADAR_FLAG_TEAMMATE;
		if( bomb.carrier && teammates[i] == bomb.carrier )
			flags |= tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, false, false );
		add( teammates[i], flags, teammates[i]->pev->origin, ( flags & TFRADAR_FLAG_BOMB ) != 0 );
	}

	for( size_t i = 0; i < spotted.size(); i++ )
	{
		int flags = TFRADAR_FLAG_SPOTTED | ( spotted[i]->MyMonsterPointer() ? TFRADAR_FLAG_MONSTER : 0 );
		if( bomb.carrier && spotted[i] == bomb.carrier )
			flags |= tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, false, true );
		add( spotted[i], flags, spotted[i]->pev->origin, ( flags & TFRADAR_FLAG_BOMB ) != 0 );
	}

	if( bomb.exists )
	{
		if( bomb.kind == (int)tf_bomb_rules::BombKind::Carried )
		{
			if( bomb.carrier == client )	// the carrier is not in his own list: one entry of his own
			{
				const int f = tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, true, false );
				if( f )
					add( client, f, client->pev->origin, true );
			}
		}
		else if( bomb.ent )
		{
			const int f = tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, false, false );
			if( f )
				add( bomb.ent, f, bomb.ent->pev->origin, true );
		}
		for( size_t i = 0; i < entries.size(); i++ )
			if( entries[i].flags & TFRADAR_FLAG_BOMB )
				bombSent = bomb.kind;
	}

	tf_radar_order::Order( order, TFRADAR_MAX_ENTRIES );

	if( self >= 1 && self <= TFRADAR_MAX_PLAYERS && g_lastBombState[self] != bombSent )
	{
		g_lastBombState[self] = bombSent;
		ALERT( at_aiconsole, "TFRADARBOMB client=%d team=%d alive=%d bomb=%s entry=%s\n", self, team, alive ? 1 : 0, bomb.exists ? BombKindName( bomb.kind ) : "none", bombSent > 0 ? "sent" : "none" );
	}

	MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgTFRadar, NULL, client->pev );
		WRITE_BYTE( (int)order.size( ));
		for( size_t i = 0; i < order.size(); i++ )
		{
			const Entry &e = entries[order[i].id];
			WriteEntry( ENTINDEX( e.ent->edict( )), e.flags, e.origin );
		}
	MESSAGE_END();
}

void CTFRadar::Think( void )
{
	if( !g_pGameRules || tf_radar.value == 0.0f || gpGlobals->time < m_flNext )
		return;

	m_flNext = gpGlobals->time + 1.0f / bound( 1.0f, tf_radar_hz.value, 20.0f );

	// the sides: a team in teamplay, otherwise every player is a side of one
	CBasePlayer *players[TFRADAR_MAX_PLAYERS + 1];
	int numPlayers = 0;

	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !FBitSet( p->pev->flags, FL_FAKECLIENT ))
			players[numPlayers++] = p;
	}

	if( numPlayers == 0 )
		return;

	const bool monstersCount = !g_pGameRules->IsMultiplayer() || g_pGameRules->IsCoOp();
	std::vector<CBaseEntity *> monsters;

	if( monstersCount )
	{
		for( int i = gpGlobals->maxClients + 1; i < gpGlobals->maxEntities; i++ )
		{
			edict_t *e = INDEXENT( i );
			if( FNullEnt( e ) || e->free )
				continue;
			CBaseEntity *ent = CBaseEntity::Instance( e );
			if( ent && ent->MyMonsterPointer() && ent->IsAlive() && !FBitSet( ent->pev->effects, EF_NODRAW ))
				monsters.push_back( ent );
		}
	}

	// results are shared by the clients of one side
	BombNow bomb;
	{
		CBaseEntity *bombEnt = nullptr;
		tf_bomb_vis::Kind bombKind;
		CBasePlayer *bombCarrier = nullptr;
		if( tf_bomb_vis::Current( bombEnt, bombKind, bombCarrier ))
		{
			bomb.exists = true;
			bomb.kind = (int)bombKind + 1;	// tf_bomb_vis::Kind 0 / 1 / 2 -> BombKind 1 / 2 / 3
			bomb.ent = bombEnt;
			bomb.carrier = bombCarrier;
		}
	}

	std::vector<CBaseEntity *> sideSpotted[TFRADAR_MAX_PLAYERS + 1];
	bool sideDone[TFRADAR_MAX_PLAYERS + 1] = { false };
	int sideOf[TFRADAR_MAX_PLAYERS + 1];

	for( int i = 0; i < numPlayers; i++ )
	{
		sideOf[i] = i;
		for( int j = 0; j < i; j++ )
		{
			if( SameSide( players[i], players[j] ))
			{
				sideOf[i] = sideOf[j];
				break;
			}
		}
	}

	for( int c = 0; c < numPlayers; c++ )
	{
		CBasePlayer *client = players[c];
		int side = sideOf[c];

		if( !client->IsAlive() )
		{
			std::vector<CBaseEntity *> none;
			SendTo( client, none, none, bomb );
			continue;
		}

		if( !sideDone[side] )
		{
			sideDone[side] = true;

			// candidates: living players of other sides, plus hostile monsters (SP and coop)
			std::vector<CBaseEntity *> candidates;
			for( int i = 0; i < numPlayers; i++ )
			{
				if( sideOf[i] != side && players[i]->IsAlive( ))
					candidates.push_back( players[i] );
			}

			for( size_t i = 0; i < monsters.size(); i++ )
			{
				if( monsters[i]->MyMonsterPointer()->IRelationship( client ) > R_NO )
					candidates.push_back( monsters[i] );
			}

			for( size_t k = 0; k < candidates.size(); k++ )
			{
				for( int v = 0; v < numPlayers; v++ )
				{
					if( sideOf[v] != side || !players[v]->IsAlive( ))
						continue;
					if( IsSpottedBy( players[v], candidates[k] ))
					{
						sideSpotted[side].push_back( candidates[k] );
						break; // the first viewer that sees it is enough
					}
				}
			}
		}

		// teammates (teamplay only), excluding the client itself
		std::vector<CBaseEntity *> teammates;
		if( g_pGameRules->IsTeamplay( ))
		{
			for( int i = 0; i < numPlayers; i++ )
			{
				if( i != c && sideOf[i] == side && players[i]->IsAlive( ))
					teammates.push_back( players[i] );
			}
		}

		SendTo( client, teammates, sideSpotted[side], bomb );
	}

	// developer 2: trace budget of the radar (E6)
	if( gpGlobals->time - m_flLogTime >= 1.0f )
	{
		if( m_iTraces > 0 )
			ALERT( at_aiconsole, "TFRadar: %i traces in the last %.1f s\n", m_iTraces, gpGlobals->time - m_flLogTime );
		m_flLogTime = gpGlobals->time;
		m_iTraces = 0;
	}
}

#ifdef TF_DEV_TESTS
/*
=================
tf_test_radar <client#> <teammate_far|enemy|oversize|truncated|bomb_carried|bomb_carried_enemy|bomb_dropped|bomb_planted|clear>

Debug-only. Sends hand-made TFRadar messages to one client to prove the client side parser
(P9): a far teammate (pinned to the rim), a spotted enemy, 100 entries (more than the 64 cap), a
message that declares more entries than it carries, and an empty one.
=================
*/
static void Cmd_TestRadar_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_radar <client#> <teammate_far|enemy|oversize|truncated|bomb_carried|bomb_carried_enemy|bomb_dropped|bomb_planted|clear>\n" );
		return;
	}

	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 1 )));
	const char *what = CMD_ARGV( 2 );

	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "tf_test_radar: client %s not found\n", CMD_ARGV( 1 ));
		return;
	}

	Vector org = pent->v.origin;

	MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgTFRadar, NULL, &pent->v );
	if( !strcmp( what, "teammate_far" ))
	{
		WRITE_BYTE( 1 );
		WriteEntry( 20, TFRADAR_FLAG_TEAMMATE, org + Vector( 4000, 0, 0 ));
	}
	else if( !strcmp( what, "enemy" ))
	{
		WRITE_BYTE( 1 );
		WriteEntry( 21, TFRADAR_FLAG_SPOTTED, org + Vector( 0, 400, 0 ));
	}
	else if( !strcmp( what, "oversize" ))
	{
		WRITE_BYTE( 100 );
		for( int i = 0; i < 100; i++ )
			WriteEntry( 30 + i, ( i & 1 ) ? TFRADAR_FLAG_TEAMMATE : TFRADAR_FLAG_SPOTTED, org + Vector( (float)( i * 20 ), 0, 0 ));
	}
	else if( !strcmp( what, "truncated" ))
	{
		WRITE_BYTE( 10 );	// declares 10, carries 2 and a half
		WriteEntry( 40, TFRADAR_FLAG_TEAMMATE, org + Vector( 300, 0, 0 ));
		WriteEntry( 41, TFRADAR_FLAG_SPOTTED, org + Vector( 0, 300, 0 ));
		WRITE_SHORT( 42 );
		WRITE_BYTE( 1 );
	}
	else if( !strcmp( what, "bomb_carried" ))	// P15i: a teammate carrying the bomb (blue dot with the bomb mark), and the client itself carrying it
	{
		WRITE_BYTE( 2 );
		WriteEntry( 22, TFRADAR_FLAG_TEAMMATE | TFRADAR_FLAG_BOMB | ( 1 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 300, 150, 0 ));
		WriteEntry( ENTINDEX( pent ), TFRADAR_FLAG_TEAMMATE | TFRADAR_FLAG_BOMB | ( 1 << TFRADAR_BOMB_KIND_SHIFT ), org );
	}
	else if( !strcmp( what, "bomb_carried_enemy" ))	// a spotted carrier (the Special Force view): an orange diamond with the bomb mark
	{
		WRITE_BYTE( 1 );
		WriteEntry( 23, TFRADAR_FLAG_SPOTTED | TFRADAR_FLAG_BOMB | ( 1 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 0, 350, 0 ));
	}
	else if( !strcmp( what, "bomb_dropped" ))
	{
		WRITE_BYTE( 1 );
		WriteEntry( 24, TFRADAR_FLAG_BOMB | ( 2 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 500, 0, 0 ));
	}
	else if( !strcmp( what, "bomb_planted" ))	// one near, one beyond the radar range (pinned to the rim)
	{
		WRITE_BYTE( 2 );
		WriteEntry( 25, TFRADAR_FLAG_BOMB | ( 3 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( -400, 200, 0 ));
		WriteEntry( 26, TFRADAR_FLAG_BOMB | ( 3 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 0, 4000, 0 ));
	}
	else
	{
		WRITE_BYTE( 0 );	// clear (also the answer to an unknown case name)
	}
	MESSAGE_END();

	ALERT( at_console, "tf_test_radar: %s sent to client %s\n", what, CMD_ARGV( 1 ));
}
#endif // TF_DEV_TESTS
