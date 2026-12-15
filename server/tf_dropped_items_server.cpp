/*
tf_dropped_items_server.cpp - dropped items are bounded (Tactical Force P15bd.1), see tf_dropped_items_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_dropped_items_server.h"
#include <string.h>
#include <stdio.h>
#ifdef TF_DEV_TESTS
#include "tf_dropped_items_test.h"
#endif

using namespace tf_dropped_items;

namespace tf_dropped_server
{
namespace
{
constexpr int kMaxBoxes = 2048;
float g_nextBackstop = 0.0f;
float g_lastTime = 0.0f;
int   g_backstopFired = 0;
int   g_forcedUsed = -1;
edict_t *g_vipStandIn = nullptr;

#ifdef TF_DEV_TESTS
float g_nextCensus = 0.0f;
bool  g_censusStarted = false;
int   g_peak = 0;
#endif

bool DroppedByVip( CWeaponBox *box )
{
	return DropperIsVip( box->pev->owner );
}
}

bool DropperIsVip( edict_t *owner )
{
	if( FNullEnt( owner ))
		return false;
	if( g_vipStandIn && owner == g_vipStandIn )
		return true;
	CBaseEntity *e = CBaseEntity::Instance( owner );
	if( !e || !e->IsPlayer() || !g_pGameRules || !g_pGameRules->Mode())
		return false;
	return g_pGameRules->Mode()->IsVip( (CBasePlayer *)e );
}

namespace
{
int Used()
{
	return g_forcedUsed >= 0 ? g_forcedUsed : NUMBER_OF_ENTITIES();
}

// every weaponbox in the world still alive (not FL_KILLME) goes into boxes[]; returns the count
int Collect( CWeaponBox **boxes, int maxBoxes )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
		if( n < maxBoxes )
			boxes[n++] = (CWeaponBox *)e;
	return n;
}

int PendingFree()
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
		if( e->pev->flags & FL_KILLME )
			n += 1 + ((CWeaponBox *)e)->TF_PackedItemCount();
	return n;
}

void Backstop( void )
{
	static CWeaponBox *boxes[kMaxBoxes];
	static Candidate cand[kMaxBoxes];
	static int map[kMaxBoxes];
	static int out[kMaxBoxes];

	const int maxEnt = gpGlobals->maxEntities;
	const int used = Used();
	const int pending = PendingFree();
	if( maxEnt - used + pending >= MarginEdicts( maxEnt ))
		return;

	const int nb = Collect( boxes, kMaxBoxes );
	int n = 0;
	for( int i = 0; i < nb; i++ )
	{
		if( !Counts( FactsFor( boxes[i] )))
			continue;
		cand[n].dropTime = boxes[i]->m_flTFDropTime;
		cand[n].seq = boxes[i]->m_iTFDropSeq;
		cand[n].edicts = 1 + boxes[i]->TF_PackedItemCount();
		map[n] = i;
		n++;
	}
	const int r = ChooseBackstopRemovals( cand, n, used, maxEnt, pending, out, kMaxBoxes );
	g_backstopFired++;
	for( int i = 0; i < r; i++ )
		Remove( boxes[map[out[i]]], Reason::LowEdicts );
	ALERT( at_console, "TFDROPCLEAN backstop used=%d max=%d margin=%d removed=%d left=%d\n", used, maxEnt, MarginEdicts( maxEnt ), r, n - r );
}
}

ItemFacts FactsFor( CWeaponBox *box )
{
	ItemFacts f;
	f.droppedBox = box->m_bTFDropped;
	f.pendingRemoval = ( box->pev->flags & FL_KILLME ) != 0;
	f.holdsBomb = box->TF_IsBomb();
	f.droppedByVip = DroppedByVip( box );
	return f;
}

int CountDropped( void )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
		if( Counts( FactsFor( (CWeaponBox *)e )))
			n++;
	return n;
}

void LogRemoval( CWeaponBox *box, Reason why )
{
	if( !box )
		return;
	const char *cls = "?";
	for( int i = 0; i < MAX_ITEM_TYPES && cls[0] == '?'; i++ )
		if( box->m_rgpPlayerItems[i] )
			cls = STRING( box->m_rgpPlayerItems[i]->pev->classname );
	ALERT( at_aiconsole, "TFDROPCLEAN remove box=%d weapon=%s age=%.1f reason=%s count=%d\n", ENTINDEX( box->edict()), cls,
		box->m_bTFDropped ? gpGlobals->time - box->m_flTFDropTime : -1.0f, ReasonName( why ), CountDropped());
}

bool Remove( CWeaponBox *box, Reason why )
{
	if( !box )
		return false;
	if( box->pev->flags & FL_KILLME )
	{
		ALERT( at_aiconsole, "TFDROPCLEAN skipped box=%d (already being removed) reason=%s\n", ENTINDEX( box->edict()), ReasonName( why ));
		return false;
	}
	LogRemoval( box, why );
	box->TF_RemoveNow();
	return true;
}

void OnDropped( CWeaponBox *box )
{
	if( !box || ( box->pev->flags & FL_KILLME ))
		return;

	static CWeaponBox *boxes[kMaxBoxes];
	static Candidate cand[kMaxBoxes];
	static int map[kMaxBoxes];
	static int out[kMaxBoxes];

	const int nb = Collect( boxes, kMaxBoxes );
	int highest = 0;
	for( int i = 0; i < nb; i++ )
		if( boxes[i] != box && boxes[i]->m_iTFDropSeq > highest )
			highest = boxes[i]->m_iTFDropSeq;

	box->m_bTFDropped = true;
	box->m_flTFDropTime = gpGlobals->time;
	box->m_iTFDropSeq = NextSeq( highest );

	int n = 0;
	for( int i = 0; i < nb; i++ )
	{
		if( !Counts( FactsFor( boxes[i] )))
			continue;
		cand[n].dropTime = boxes[i]->m_flTFDropTime;
		cand[n].seq = boxes[i]->m_iTFDropSeq;
		cand[n].edicts = 1 + boxes[i]->TF_PackedItemCount();
		map[n] = i;
		n++;
	}
	const int r = ChooseCapRemovals( cand, n, kMaxDroppedItems, out, kMaxBoxes );
	for( int i = 0; i < r; i++ )
		Remove( boxes[map[out[i]]], Reason::Cap );

	Backstop();
}

void StartFrame( void )
{
#ifdef TF_DEV_TESTS
	TF_DroppedItems_TestFrame();
#endif
	if( gpGlobals->time < g_lastTime )
	{
		g_nextBackstop = 0.0f;	// a new map: the timers start again
		g_backstopFired = 0;
#ifdef TF_DEV_TESTS
		g_nextCensus = 0.0f;
		g_censusStarted = false;
		g_peak = 0;
#endif
	}
	g_lastTime = gpGlobals->time;

	if( gpGlobals->time >= g_nextBackstop )
	{
		g_nextBackstop = gpGlobals->time + kBackstopPeriod;
		Backstop();
#ifdef TF_DEV_TESTS
		const int used = NUMBER_OF_ENTITIES();
		if( used > g_peak )
			g_peak = used;
#endif
	}

#ifdef TF_DEV_TESTS
	if( !g_censusStarted && gpGlobals->time >= 5.0f )
	{
		g_censusStarted = true;
		g_nextCensus = gpGlobals->time + kCensusPeriod;
		Census( "start" );
	}
	else if( g_censusStarted && gpGlobals->time >= g_nextCensus )
	{
		g_nextCensus = gpGlobals->time + kCensusPeriod;
		Census( "minute" );
	}
#endif
}

#ifdef TF_DEV_TESTS
void DevForceUsed( int used ) { g_forcedUsed = used; }
void DevBackstopNow( void ) { Backstop(); }
void DevVipStandIn( edict_t *pent ) { g_vipStandIn = pent; }
int  DevBackstopFired( void ) { return g_backstopFired; }

void Census( const char *why )
{
	struct Cls { char name[40]; int n; };
	static Cls cls[512];
	int nCls = 0;
	int boxes = 0, loose = 0, carried = 0, grenades = 0, exempt = 0, dropped = 0;

	for( int i = 1; i < gpGlobals->maxEntities; i++ )
	{
		edict_t *e = INDEXENT( i );
		if( !e || e->free || !e->v.classname )
			continue;
		const char *name = STRING( e->v.classname );
		int c = 0;
		for( ; c < nCls; c++ )
			if( !strcmp( cls[c].name, name ))
				break;
		if( c == nCls && nCls < 512 )
		{
			strncpy( cls[nCls].name, name, sizeof( cls[nCls].name ) - 1 );
			cls[nCls].name[sizeof( cls[nCls].name ) - 1] = 0;
			cls[nCls].n = 0;
			nCls++;
		}
		if( c < nCls )
			cls[c].n++;

		if( !strcmp( name, "grenade" ))
			grenades++;
		else if( !strncmp( name, "weapon_", 7 ) && !( e->v.flags & FL_KILLME ))
		{
			if( e->v.movetype == MOVETYPE_FOLLOW )
				carried++;
			else if( FNullEnt( e->v.owner ) || strcmp( STRING( e->v.owner->v.classname ), "weaponbox" ))
				loose++;
		}
	}
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
	{
		boxes++;
		const ItemFacts f = FactsFor( (CWeaponBox *)e );
		if( Counts( f ))
			dropped++;
		else if( f.holdsBomb || f.droppedByVip )
			exempt++;
	}

	// the 8 classes with the most entities
	char top[512];
	top[0] = 0;
	for( int k = 0; k < 8; k++ )
	{
		int best = -1;
		for( int c = 0; c < nCls; c++ )
			if( cls[c].n > 0 && ( best < 0 || cls[c].n > cls[best].n ))
				best = c;
		if( best < 0 )
			break;
		char part[64];
		_snprintf( part, sizeof( part ), "%s%s:%d", k ? "," : "", cls[best].name, cls[best].n );
		strncat( top, part, sizeof( top ) - strlen( top ) - 1 );
		cls[best].n = 0;
	}

	const int used = NUMBER_OF_ENTITIES();
	if( used > g_peak )
		g_peak = used;
	ALERT( at_console, "TFEDICTS t=%.1f why=%s used=%d peak=%d max=%d free=%d dropped=%d exempt=%d boxes=%d loose=%d carried=%d grenades=%d top=%s\n",
		gpGlobals->time, why, used, g_peak, gpGlobals->maxEntities, gpGlobals->maxEntities - used, dropped, exempt, boxes, loose, carried, grenades, top );
	g_peak = used;
}

static void Cmd_Edicts_f( void ) { Census( "cmd" ); }

void RegisterCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_edicts", Cmd_Edicts_f );
}
#endif
}
