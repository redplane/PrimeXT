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
void Memory::Reset( void )
{
	m_n = 0;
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
		if( src == KnowSource::Seen )
			e.firstSeen = fresh ? e.firstSeen : now;
		else
			e.firstSeen = 0.0f;
		e.src = src;
		e.pos = pos;
		e.time = now;
		e.carriesC4 = carriesC4;
		return;
	}
	if( m_n >= kMax )
	{
		int oldest = 0;
		for( int i = 1; i < m_n; i++ )
			if( m_e[i].time < m_e[oldest].time )
				oldest = i;
		for( int i = oldest; i < m_n - 1; i++ )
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
	const Entry *seen = nullptr, *other = nullptr;
	for( int i = 0; i < m_n; i++ )
	{
		const Entry &e = m_e[i];
		if( e.src == KnowSource::Seen && now - e.time <= kSeenStale )
		{
			if( !seen || e.time > seen->time ) seen = &e;
		}
		else if( !other || e.time > other->time )
			other = &e;
	}
	return seen ? seen : other;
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
