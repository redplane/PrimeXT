/*
tf_npc_break_server.h - Tactical Force P14g: the engine side of "an NPC shoots a destroyable obstacle out of its way" (server)
Turns an entity into a tf_npc_break::BreakableInfo, resolves a nav blocker back to its entity, and answers the per-NPC link view of the
search (which breakable links this NPC may use and what they cost). The rules themselves are pure (game_shared/npc/tf_npc_break).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "nav/tf_nav_graph.h"
#include "nav/tf_nav_search.h"
#include "npc/tf_npc_break.h"

namespace tf_npc_break_server
{
constexpr int kMaxAllies = 16;

tf_npc_break::BreakableInfo InfoOf( CBaseEntity *e );		// all false / 0 when the entity is not a breakable
tf_nav::Blocker BlockerOf( CBaseEntity *e );
CBaseEntity *Resolve( const tf_nav::Blocker &b );		// nullptr when the entity is gone or its slot was reused
bool Gone( const tf_nav::Blocker &b );				// freed, reused, no longer solid or no longer takes damage
void BoxOf( CBaseEntity *e, tf_nav::Vec3 &mn, tf_nav::Vec3 &mx );

// What the search needs to know about one NPC (filled by CNpcHuman)
struct Context
{
	Vector pos;			// feet
	bool defends;			// Defend mission: only obstacles inside the area and its leash
	tf_nav::Vec3 anchor;
	float leash;
	float dps;			// damage per second of its current weapon (0 = none)
	float runSpeed;
	float maxHealth;
	bool allowBreak;		// tf_npc_break and a weapon with ammunition
	tf_nav::Vec3 allies[kMaxAllies];
	int allyCount;
};

// The break view: a link with a blocker is usable when the NPC may shoot that entity, and costs the time to break it in walking distance
class NpcLinkCost : public tf_nav::ILinkCost
{
public:
	explicit NpcLinkCost( const Context &c ) : m_c( c ) {}
	bool Allowed( int from, int slot ) const override;
	float ExtraCost( int from, int slot ) const override;
private:
	const Context &m_c;
};

// true when the NPC may shoot this entity now (qualifies, explosive rule, defend area)
bool MayBreak( const Context &c, CBaseEntity *e );
// the first breakable link of a path (nodes in order); false when there is none
bool FirstBreakable( const tf_nav::Path &p, tf_nav::Blocker &out, int &from, int &to );

// the decision counters of the roll (the trial command and the logs)
void NoteDecision( bool broke );
void ResetDecisions( void );
int Decisions( void );
int DecisionBreaks( void );
}
