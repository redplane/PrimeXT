/*
tf_npc_break_server.cpp - Tactical Force P14g: the engine side of breaking an obstacle (see tf_npc_break_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/tf_npc_break_server.h"
#include "func_break.h"
#include "func_pushable.h"
#include "nav/tf_nav_world.h"
#include "npc/tf_npc_mission.h"
#include <string.h>

namespace
{
int g_decisions = 0, g_decisionBreaks = 0;
}

namespace tf_npc_break_server
{
tf_npc_break::BreakableInfo InfoOf( CBaseEntity *e )
{
	tf_npc_break::BreakableInfo b = {};
	if( !e || !e->pev )
		return b;
	const char *cls = STRING( e->pev->classname );
	CBreakable *br = dynamic_cast<CBreakable *>( e );
	if( !br )
		return b;
	const bool isBreakable = !strcmp( cls, "func_breakable" );
	const bool isPushable = !strcmp( cls, "func_pushable" ) && ( e->pev->spawnflags & SF_PUSH_BREAKABLE ) != 0;
	b.isBreakable = isBreakable;
	b.isPushableBreakable = isPushable;
	b.triggerOnly = ( e->pev->spawnflags & SF_BREAK_TRIGGER_ONLY ) != 0;
	b.takesDamage = e->pev->takedamage != DAMAGE_NO && e->pev->solid != SOLID_NOT;
	b.health = e->pev->health;
	b.material = (int)br->m_Material;
	b.explodeMagnitude = (float)br->ExplosionMagnitude();
	return b;
}

tf_nav::Blocker BlockerOf( CBaseEntity *e )
{
	tf_nav::Blocker b = { e->entindex(), e->edict()->serialnumber };
	return b;
}

CBaseEntity *Resolve( const tf_nav::Blocker &b )
{
	if( b.entIndex <= 0 || b.entIndex >= gpGlobals->maxEntities )
		return nullptr;
	edict_t *ed = INDEXENT( b.entIndex );
	if( FNullEnt( ed ) || ed->free || ed->serialnumber != b.serial )
		return nullptr;
	return CBaseEntity::Instance( ed );
}

bool Gone( const tf_nav::Blocker &b )
{
	CBaseEntity *e = Resolve( b );
	return !e || e->pev->takedamage == DAMAGE_NO || e->pev->solid == SOLID_NOT;
}

void BoxOf( CBaseEntity *e, tf_nav::Vec3 &mn, tf_nav::Vec3 &mx )
{
	mn = tf_nav::MakeVec3( e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z );
	mx = tf_nav::MakeVec3( e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z );
}

bool MayBreak( const Context &c, CBaseEntity *e )
{
	if( !c.allowBreak || !e )
		return false;
	const tf_npc_break::BreakableInfo info = InfoOf( e );
	if( !tf_npc_break::Qualifies( info, c.maxHealth ))
		return false;
	tf_nav::Vec3 mn, mx;
	BoxOf( e, mn, mx );
	if( c.defends )
	{
		const tf_nav::Vec3 centre = tf_nav::MakeVec3(( mn.x + mx.x ) * 0.5f, ( mn.y + mx.y ) * 0.5f, mn.z );
		if( !tf_npc_mission::InsideArea( c.anchor, c.leash, centre ))
			return false;
	}
	return tf_npc_break::ExplosiveSafe( tf_nav::MakeVec3( c.pos.x, c.pos.y, c.pos.z ), mn, mx, info.explodeMagnitude, c.allies, c.allyCount );
}

bool NpcLinkCost::Allowed( int from, int slot ) const
{
	tf_nav::Blocker b;
	if( !tf_nav_world::Blockers().Get( from, slot, b ))
		return true;
	CBaseEntity *e = Resolve( b );
	if( !e || Gone( b ))
		return true;			// already broken: the link is open (the table is cleaned by the next frame check)
	return MayBreak( m_c, e );
}

float NpcLinkCost::ExtraCost( int from, int slot ) const
{
	tf_nav::Blocker b;
	if( !tf_nav_world::Blockers().Get( from, slot, b ))
		return 0.0f;
	CBaseEntity *e = Resolve( b );
	if( !e || Gone( b ))
		return 0.0f;
	return tf_npc_break::BreakCost( e->pev->health, m_c.dps, m_c.runSpeed );
}

bool FirstBreakable( const tf_nav::Path &p, tf_nav::Blocker &out, int &from, int &to )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	for( int i = 0; i + 1 < p.count; i++ )
	{
		if( !g.Valid( p.nodes[i] ))
			continue;
		const tf_nav::Node &n = g.At( p.nodes[i] );
		for( int s = 0; s < n.linkCount; s++ )
			if( n.links[s].to == p.nodes[i + 1] && tf_nav_world::Blockers().Get( p.nodes[i], s, out ) && !Gone( out ))
			{
				from = p.nodes[i];
				to = p.nodes[i + 1];
				return true;
			}
	}
	return false;
}

void NoteDecision( bool broke )
{
	g_decisions++;
	if( broke )
		g_decisionBreaks++;
}
void ResetDecisions( void ) { g_decisions = g_decisionBreaks = 0; }
int Decisions( void ) { return g_decisions; }
int DecisionBreaks( void ) { return g_decisionBreaks; }
}
