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
constexpr float kRadarShotFresh = 3.0f;	// P15by.1: a heard shot (Radar entry) is fresh news for this long (the minimap hold); a Server note does not replace it meanwhile
constexpr int kServerKnowMax = 8;		// P15y: the Server source notes only the nearest 8 hostile players per tick (a crowded free-for-all must not flood the 16 entries)

struct Entry { int ent; KnowSource src; Vec3 pos; float time, firstSeen; bool carriesC4; unsigned char kept = 0; };	// kept: P15ct.1, a Seen entry kept one think after a refused sight trace (Note resets it)

// P15y: which entry goes first when the memory is full. Server 0 < Heard 1 < Radar / Team / Bomb 2 < LastSeen and a Seen entry stale for kSeenStale 3 < Hit 4 < a fresh Seen 5.
int EvictionRank( const Entry &e, float now );
// the k nearest of n distances: writes up to k indices into `out`, nearest first (ties: the lower index; NaN last); returns the count written (min( n, k ); 0 when k <= 0 or n <= 0)
int NearestK( const float *dist, int n, int k, int *out );

class Memory
{
public:
	static constexpr int kMax = 16;
	void Reset( void );
	// ent >= 0: one entry per entity (a Seen entry is not downgraded by an equally fresh Radar / Heard note); ent < 0 (Heard, Hit): one entry per source
	void Note( int ent, KnowSource src, const Vec3 &pos, float now, bool carriesC4 = false );
	// P15ct.1 (R3): a refused sight trace is not a failed sight: refresh the time (not pos, not firstSeen) of a fresh Seen entry once in a row; false when it cannot be kept
	bool KeepSeen( int ent, float now );
	void Age( float now );					// Seen -> LastSeen when stale; forgetting per source
	bool CanAimAt( int ent, float now, float reaction ) const;	// a fresh Seen entry, first seen at least `reaction` seconds ago
	const Entry *LastKnown( int ent ) const;
	const Entry *Best( float now, bool includeServer ) const;		// P15bc.2: as Best( now ), but a Server entry is never the "other" pick when includeServer is false
	const Entry *Best( float now ) const;		// the newest fresh Seen, else the newest other entry
	void NoteBomb( BombKind k, const Vec3 *pos, bool allowed, float now );	// allowed == false: the position is never stored
	bool BombPos( Vec3 &out ) const;
	BombKind Bomb( void ) const { return m_bomb; }
	int Count( void ) const { return m_n; }
	// P15y: a note that found the memory full dropped something (the evicted entry, or the new note when it ranks below every stored entry): how often, and what (its source)
	int Drops( void ) const { return m_drops; }
	KnowSource LastDropped( void ) const { return m_lastDropped; }
	const Entry &At( int i ) const { return m_e[i]; }

private:
	Entry m_e[kMax] = {};
	int m_n = 0;
	int m_drops = 0;
	KnowSource m_lastDropped = KnowSource::Server;
	BombKind m_bomb = BombKind::None;
	Vec3 m_bombPos = {};
	bool m_bombHasPos = false;
};

// P15by.1: the newest Radar entry (a heard shot) with now - time <= kRadarShotFresh and time > after; nullptr when there is none
const Entry *FreshShotNews( const Memory &m, float now, float after );
}
