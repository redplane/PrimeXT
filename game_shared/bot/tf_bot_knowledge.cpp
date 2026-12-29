/*
tf_bot_knowledge.cpp - Tactical Force P15o phase B: the bot memory (see tf_bot_knowledge.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_knowledge.h"

namespace tf_bot
{
int EvictionRank( const Entry &e, float now )
{
	switch( e.src )
	{
	case KnowSource::Server: return 0;
	case KnowSource::Heard: return 1;
	case KnowSource::Radar:
	case KnowSource::Team:
	case KnowSource::Bomb: return 2;
	case KnowSource::LastSeen: return 3;
	case KnowSource::Hit: return 4;
	case KnowSource::Seen: return ( now - e.time > kSeenStale ) ? 3 : 5;
	}
	return 2;
}

int NearestK( const float *dist, int n, int k, int *out )
{
	if( !dist || !out || n <= 0 || k <= 0 )
		return 0;
	bool taken[64] = {};
	if( n > 64 )
		n = 64;
	int w = 0;
	while( w < k && w < n )
	{
		int best = -1;
		for( int i = 0; i < n; i++ )
		{
			if( taken[i] )
				continue;
			const bool nan = dist[i] != dist[i];
			if( best < 0 )
				best = i;
			else if( dist[best] != dist[best] ? !nan : ( !nan && dist[i] < dist[best] ))
				best = i;		// a number beats a NaN; the strictly smaller distance wins, a tie keeps the lower index
		}
		taken[best] = true;
		out[w++] = best;
	}
	return w;
}

void Memory::Reset( void )
{
	m_n = 0;
	m_drops = 0;
	m_bomb = BombKind::None;
	m_bombHasPos = false;
}

void Memory::Note( int ent, KnowSource src, const Vec3 &pos, float now, bool carriesC4 )
{
	int idx = -1;
	for( int i = 0; i < m_n && idx < 0; i++ )
		if( ent >= 0 ? m_e[i].ent == ent : ( m_e[i].ent < 0 && m_e[i].src == src ))
			idx = i;
	if( idx >= 0 )
	{
		Entry &e = m_e[idx];
		const bool fresh = e.src == KnowSource::Seen && now - e.time <= kSeenStale;
		if( src != KnowSource::Seen && fresh )
			return;		// an own sighting is better than a radar or sound note of the same moment
		if( src == KnowSource::Server && e.src == KnowSource::Radar && now - e.time <= kRadarShotFresh )
			return;		// P15by.1: a heard shot is kept against the Server note of every tick for its fresh time
		if( src == KnowSource::Seen )
			e.firstSeen = fresh ? e.firstSeen : now;
		else
			e.firstSeen = 0.0f;
		e.src = src;
		e.pos = pos;
		e.time = now;
		e.carriesC4 = carriesC4;
		e.kept = 0;
		return;
	}
	if( m_n >= kMax )
	{
		// P15y: the lowest rank goes first, the oldest within a rank; a note that ranks below every stored entry is dropped itself
		Entry fresh = {};
		fresh.ent = ent;
		fresh.src = src;
		fresh.time = now;
		int lowest = 0, lowestRank = EvictionRank( m_e[0], now );
		for( int i = 1; i < m_n; i++ )
		{
			const int r = EvictionRank( m_e[i], now );
			if( r < lowestRank || ( r == lowestRank && m_e[i].time < m_e[lowest].time ))
			{
				lowest = i;
				lowestRank = r;
			}
		}
		m_drops++;
		if( EvictionRank( fresh, now ) < lowestRank )
		{
			m_lastDropped = src;
			return;
		}
		m_lastDropped = m_e[lowest].src;
		for( int i = lowest; i < m_n - 1; i++ )
			m_e[i] = m_e[i + 1];
		m_n--;
	}
	Entry &e = m_e[m_n++];
	e.ent = ent;
	e.src = src;
	e.pos = pos;
	e.time = now;
	e.firstSeen = src == KnowSource::Seen ? now : 0.0f;
	e.carriesC4 = carriesC4;
	e.kept = 0;
}

bool Memory::KeepSeen( int ent, float now )
{
	for( int i = 0; i < m_n; i++ )
		if( m_e[i].ent == ent )
		{
			Entry &e = m_e[i];
			if( e.src != KnowSource::Seen || now - e.time > kSeenStale || e.kept != 0 )
				return false;
			e.time = now;
			e.kept = 1;
			return true;
		}
	return false;
}

void Memory::Age( float now )
{
	int w = 0;
	for( int i = 0; i < m_n; i++ )
	{
		Entry e = m_e[i];
		if( e.src == KnowSource::Seen && now - e.time > kSeenStale )
			e.src = KnowSource::LastSeen;
		float limit = kForgetSeen;
		if( e.src == KnowSource::Hit ) limit = kForgetHit;
		else if( e.src == KnowSource::Heard ) limit = kForgetHeard;
		else if( e.src == KnowSource::Server ) limit = kForgetServer;
		if( now - e.time > limit )
			continue;
		m_e[w++] = e;
	}
	m_n = w;
}

bool Memory::CanAimAt( int ent, float now, float reaction ) const
{
	for( int i = 0; i < m_n; i++ )
		if( m_e[i].ent == ent )
			return m_e[i].src == KnowSource::Seen && now - m_e[i].time <= kSeenStale && now - m_e[i].firstSeen >= reaction;
	return false;
}

const Entry *Memory::LastKnown( int ent ) const
{
	for( int i = 0; i < m_n; i++ )
		if( m_e[i].ent == ent )
			return &m_e[i];
	return nullptr;
}

const Entry *Memory::Best( float now ) const
{
	return Best( now, true );
}

const Entry *Memory::Best( float now, bool includeServer ) const
{
	const Entry *seen = nullptr, *other = nullptr;
	for( int i = 0; i < m_n; i++ )
	{
		const Entry &e = m_e[i];
		if( e.src == KnowSource::Seen && now - e.time <= kSeenStale )
		{
			if( !seen || e.time > seen->time ) seen = &e;
		}
		else if( !includeServer && e.src == KnowSource::Server )
			continue;
		else if( !other || e.time > other->time )
			other = &e;
	}
	return seen ? seen : other;
}

const Entry *FreshShotNews( const Memory &m, float now, float after )
{
	const Entry *best = nullptr;
	for( int i = 0; i < m.Count(); i++ )
	{
		const Entry &e = m.At( i );
		if( e.src != KnowSource::Radar || now - e.time > kRadarShotFresh || !( e.time > after ))
			continue;
		if( !best || e.time > best->time )
			best = &e;
	}
	return best;
}

void Memory::NoteBomb( BombKind k, const Vec3 *pos, bool allowed, float now )
{
	( void )now;
	m_bomb = k;
	if( allowed && pos && k != BombKind::None )
	{
		m_bombPos = *pos;
		m_bombHasPos = true;
	}
	else
		m_bombHasPos = false;
}

bool Memory::BombPos( Vec3 &out ) const
{
	if( !m_bombHasPos )
		return false;
	out = m_bombPos;
	return true;
}
}
