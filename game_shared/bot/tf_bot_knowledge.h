/*
tf_bot_knowledge.h - Tactical Force P15o phase B: what a bot knows (engine-free). The knowledge contract of design 5.
The brain reads only this memory; tf_bot_perception fills it from the sources a human in the bot's seat has. Aiming and firing need a current own
sighting (Seen); every other source only gives a last known position to walk to or look at.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kSeenStale = 0.25f;		// a Seen entry not refreshed for this long (perception runs every 0.1 s) is only LastSeen
constexpr float kForgetSeen = 8.0f;		// LastSeen and Radar entries
constexpr float kForgetHit = 3.0f;
constexpr float kForgetHeard = 5.0f;
constexpr float kForgetServer = 0.5f;		// Q-B12: refreshed every tick anyway

struct Entry { int ent; KnowSource src; Vec3 pos; float time, firstSeen; bool carriesC4; };

class Memory
{
public:
	static constexpr int kMax = 16;
	void Reset( void );
	// ent >= 0: one entry per entity (a Seen entry is not downgraded by an equally fresh Radar / Heard note); ent < 0 (Heard, Hit): one entry per source
	void Note( int ent, KnowSource src, const Vec3 &pos, float now, bool carriesC4 = false );
	void Age( float now );					// Seen -> LastSeen when stale; forgetting per source
	bool CanAimAt( int ent, float now, float reaction ) const;	// a fresh Seen entry, first seen at least `reaction` seconds ago
	const Entry *LastKnown( int ent ) const;
	const Entry *Best( float now ) const;		// the newest fresh Seen, else the newest other entry
	void NoteBomb( BombKind k, const Vec3 *pos, bool allowed, float now );	// allowed == false: the position is never stored
	bool BombPos( Vec3 &out ) const;
	BombKind Bomb( void ) const { return m_bomb; }
	int Count( void ) const { return m_n; }
	const Entry &At( int i ) const { return m_e[i]; }

private:
	Entry m_e[kMax] = {};
	int m_n = 0;
	BombKind m_bomb = BombKind::None;
	Vec3 m_bombPos = {};
	bool m_bombHasPos = false;
};
}
