/*
tf_bot_hostage_intel.cpp - Tactical Force P15cv.5 (H127): the per-bot knowledge of the hostages (see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "npc/npc_hostage.h"
#include "tf_hostage_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_hostage_intel.h"
#include <string.h>
#include <math.h>

namespace tf_bot_hostage_intel
{
namespace
{
struct Intel
{
	int round = -1;
	int n = 0;
	Entry e[kMax];
	float nextSight = 0.0f;
};
Intel g_intel[33];
int g_startRound = -1, g_startN = 0;
Entry g_start[kMax];

Entry *FindMut( Intel &in, int ent )
{
	for( int i = 0; i < in.n; i++ )
		if( in.e[i].ent == ent )
			return &in.e[i];
	return nullptr;
}

Entry *Learn( Intel &in, int ent, const float p[3], float now, unsigned char source )
{
	Entry *e = FindMut( in, ent );
	if( !e )
	{
		if( in.n >= kMax )
			return nullptr;
		e = &in.e[in.n++];
		e->ent = ent;
	}
	for( int a = 0; a < 3; a++ )
		e->pos[a] = p[a];
	e->at = now;
	e->source = source;
	e->gone = false;
	e->valid = true;
	e->nearSince = -1.0f;
	return e;
}

bool LivingHostage( CBaseEntity *b )
{
	CNpcHostage *h = dynamic_cast<CNpcHostage *>( b );
	return h && h->pev->deadflag == DEAD_NO && !h->Rescued() && !h->Dying() && !( h->pev->flags & FL_KILLME );
}

void Sync( Intel &in, int round )
{
	if( in.round == round )
		return;
	in.round = round;
	in.n = g_startN;
	for( int i = 0; i < g_startN; i++ )
		in.e[i] = g_start[i];
	in.nextSight = 0.0f;
}
}

void BeginRound( int round, const tf_bot::HostageView *views, int n )
{
	if( g_startRound == round )
		return;
	g_startRound = round;
	g_startN = n < kMax ? n : kMax;
	for( int i = 0; i < g_startN; i++ )
	{
		g_start[i].ent = views[i].ent;
		for( int a = 0; a < 3; a++ )
			g_start[i].pos[a] = views[i].pos[a];
		g_start[i].at = 0.0f;
		g_start[i].source = kStart;
		g_start[i].gone = false;
		g_start[i].valid = true;
		g_start[i].nearSince = -1.0f;
	}
}

void Update( CBasePlayer *bot, float now )
{
	const int slot = bot ? bot->entindex() : 0;
	if( slot <= 0 || slot >= 33 || g_startRound < 0 )
		return;
	Intel &in = g_intel[slot];
	Sync( in, g_startRound );
	if( now < in.nextSight )
		return;
	in.nextSight = now + 0.25f;
	CBaseEntity *ents[kMax];
	const int nh = tf_hostage_server::HostageEntitiesFrame( ents, kMax );
	const Vector eye = bot->EyePosition();
	bool seenEnt[kMax] = {};
	for( int i = 0; i < nh; i++ )
	{
		if( !LivingHostage( ents[i] ))
			continue;
		const Vector c = ( ents[i]->pev->absmin + ents[i]->pev->absmax ) * 0.5f;
		if(( c - eye ).Length() > tf_bot::kHostageSeeU )
			continue;
		if( tf_bot_perception::SeeCheck( bot, ents[i], false ) != tf_bot_perception::SightResult::Seen )
			continue;
		const float p[3] = { ents[i]->pev->origin.x, ents[i]->pev->origin.y, ents[i]->pev->origin.z + ents[i]->pev->mins.z };
		const int ent = ents[i]->entindex();
		Entry *old = FindMut( in, ent );
		if( !old || old->gone || old->source != kSeen || fabsf( old->pos[0] - p[0] ) > 96.0f || fabsf( old->pos[1] - p[1] ) > 96.0f )
			ALERT( at_console, "TFBOTH intel slot=%d ent=%d source=seen dist=%.0f\n", slot, ent, ( c - eye ).Length() / 39.37f );
		Entry *e = Learn( in, ent, p, now, kSeen );
		if( e )
			seenEnt[e - in.e] = true;
	}
	// the gone rule: stood within kGoneReachU of a known place for kGoneAfterS and saw no hostage there
	const Vector feet = bot->pev->origin + Vector( 0, 0, bot->pev->mins.z );
	for( int k = 0; k < in.n; k++ )
	{
		Entry &e = in.e[k];
		if( !e.valid || e.gone )
			continue;
		const float flat = sqrtf(( e.pos[0] - feet.x ) * ( e.pos[0] - feet.x ) + ( e.pos[1] - feet.y ) * ( e.pos[1] - feet.y ));
		const bool closeBy = flat <= tf_bot::kGoneReachU && fabsf( e.pos[2] - feet.z ) < 80.0f;
		if( seenEnt[k] || !closeBy )
		{
			e.nearSince = -1.0f;
			continue;
		}
		if( e.nearSince < 0.0f )
			e.nearSince = now;
		else if( now - e.nearSince >= tf_bot::kGoneAfterS )
		{
			e.gone = true;
			ALERT( at_console, "TFBOTH intel slot=%d ent=%d gone=1 source=%d\n", slot, e.ent, (int)e.source );
		}
	}
}

void NoteSound( int hostageEnt, const Vector &feet )
{
	if( g_startRound < 0 )
		return;
	const float now = gpGlobals->time;
	for( int slot = 1; slot <= gpGlobals->maxClients; slot++ )
	{
		CTfBot *b = tf_bot_manager::Find( slot );
		CBasePlayer *p = b ? (CBasePlayer *)UTIL_PlayerByIndex( slot ) : nullptr;
		if( !p || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		Intel &in = g_intel[slot];
		if( in.round != g_startRound )
			continue;
		if(( p->pev->origin - feet ).Length() > tf_bot::kHostageHearU )
			continue;
		const float f[3] = { feet.x, feet.y, feet.z };
		Learn( in, hostageEnt, f, now, kHeard );
		ALERT( at_console, "TFBOTH intel slot=%d ent=%d source=heard dist=%.0f\n", slot, hostageEnt, ( p->pev->origin - feet ).Length() / 39.37f );
	}
}

int Count( int slot ) { return slot > 0 && slot < 33 && g_intel[slot].round == g_startRound ? g_intel[slot].n : 0; }
const Entry *At( int slot, int i ) { return i >= 0 && i < Count( slot ) ? &g_intel[slot].e[i] : nullptr; }
const Entry *Find( int slot, int ent )
{
	for( int i = 0; i < Count( slot ); i++ )
		if( g_intel[slot].e[i].ent == ent )
			return &g_intel[slot].e[i];
	return nullptr;
}
bool SeenNow( int slot, int ent, float now, float within )
{
	const Entry *e = Find( slot, ent );
	return e && e->valid && !e->gone && e->source == kSeen && now - e->at <= within;
}
void MarkGone( int slot, int ent )
{
	if( slot > 0 && slot < 33 )
		if( Entry *e = FindMut( g_intel[slot], ent ))
			e->gone = true;
}
int KnownGroups( int slot, float ( *centres )[3], int *count, int maxGroups )
{
	tf_bot::IntelView v[kMax];
	const int n = Count( slot );
	for( int i = 0; i < n; i++ )
	{
		const Entry &e = g_intel[slot].e[i];
		for( int a = 0; a < 3; a++ )
			v[i].pos[a] = e.pos[a];
		v[i].gone = e.gone;
		v[i].valid = e.valid;
	}
	return tf_bot::KnownGroups( v, n, centres, count, maxGroups );
}
}
