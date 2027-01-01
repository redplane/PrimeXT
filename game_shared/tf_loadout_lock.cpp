/*
tf_loadout_lock.cpp - the pure rules of tf_loadout_lock.h (Tactical Force P15da.1)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_loadout_lock.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

namespace tf_loadout_lock
{
void Clear( ProfileSet &s )
{
	memset( &s, 0, sizeof( s ));
}

bool SameSet( const ProfileSet &a, const ProfileSet &b )
{
	for( int i = 0; i < kLoadouts; i++ )
		if( strcmp( a.wire[i], b.wire[i] ))
			return false;
	return true;
}

int IndexInSet( const ProfileSet &s, const char *wire )
{
	if( !wire )
		return -1;
	for( int i = 0; i < kLoadouts; i++ )
		if( !strcmp( s.wire[i], wire ))
			return i;
	return -1;
}

unsigned SetTag( const ProfileSet &s )
{
	unsigned h = 2166136261u;
	for( int i = 0; i < kLoadouts; i++ )
	{
		for( const unsigned char *p = (const unsigned char *)s.wire[i]; *p; p++ )
			h = ( h ^ *p ) * 16777619u;
		h = ( h ^ 0x1Fu ) * 16777619u;	// a separator, so two wires that swap places give another tag
	}
	const unsigned t = ( h ^ ( h >> 16 )) & 0xFFFFu;
	return t ? t : 1u;
}

const char *BadRequestName( BadRequest m )
{
	switch( m )
	{
	case BadRequest::Args: return "args";
	case BadRequest::Version: return "version";
	case BadRequest::TooLong: return "too-long";
	case BadRequest::Selected: return "selected";
	default: return "none";
	}
}

static bool ParseInt( const char *s, int &out )
{
	if( !s || !*s )
		return false;
	char *end = nullptr;
	const long v = strtol( s, &end, 10 );
	if( !end || *end )
		return false;
	out = (int)v;
	return true;
}

Request ParseRequest( int argc, const char *const *argv )
{
	Request r;
	Clear( r.set );
	r.malformed = BadRequest::None;
	if( argc != 6 || !argv )
	{
		r.malformed = BadRequest::Args;
		return r;
	}
	int v = 0, sel = 0;
	if( !ParseInt( argv[1], v ) || v != kRequestVersion )
	{
		r.malformed = BadRequest::Version;
		return r;
	}
	for( int i = 0; i < kLoadouts; i++ )
	{
		const char *w = argv[2 + i] ? argv[2 + i] : "";
		if( (int)strlen( w ) > tf_loadout_choice::kMaxWireLength )
		{
			Clear( r.set );
			r.malformed = BadRequest::TooLong;
			return r;
		}
		snprintf( r.set.wire[i], sizeof( r.set.wire[i] ), "%s", w );
	}
	if( !ParseInt( argv[5], sel ) || sel < 1 || sel > kLoadouts )
	{
		Clear( r.set );
		r.malformed = BadRequest::Selected;
		return r;
	}
	r.set.selected = sel - 1;
	return r;
}

int ChangesLeft( const Entry &e )
{
	const int left = kChangesPerMap - e.changes;
	return left > 0 ? left : 0;
}

DecideOut Decide( const DecideIn &in )
{
	DecideOut o = { ProfileEvent::Refused, Refusal::None, false };
	if( in.req->malformed != BadRequest::None )
	{
		o.refusal = Refusal::Malformed;
		return o;
	}
	if( !in.entry->hasSet )
	{
		o.event = ProfileEvent::Registered;
		return o;
	}
	if( SameSet( in.entry->set, in.req->set ))
	{
		o.event = ProfileEvent::Same;
		return o;
	}
	if( in.modeForbids )
	{
		o.refusal = Refusal::ModeForbids;
		return o;
	}
	if( !in.allValid )
	{
		o.refusal = Refusal::Invalid;
		return o;
	}
	if( !in.lockOff && ChangesLeft( *in.entry ) <= 0 )
	{
		o.refusal = Refusal::NoChangesLeft;
		return o;
	}
	o.event = ProfileEvent::Changed;
	o.counts = !in.lockOff;
	return o;
}

std::string IdentityKey( const char *authId, const char *address )
{
	std::string ip = address ? address : "";
	const size_t colon = ip.find( ':' );
	if( colon != std::string::npos )
		ip.resize( colon );
	return std::string( authId ? authId : "" ) + "|" + ip;
}

void Table::EnsureInit( void )
{
	if( !m_init )
	{
		m_init = true;
		for( int i = 0; i < 33; i++ )
			m_slotEntry[i] = -1;
	}
}

void Table::Reset( void )
{
	m_entries.clear();
	m_init = true;
	for( int i = 0; i < 33; i++ )
		m_slotEntry[i] = -1;
	m_serial++;
	m_next = 1;
}

int Table::EntryOf( int slot ) const
{
	if( !m_init || slot < 1 || slot > 32 )
		return -1;
	return m_slotEntry[slot];
}

Entry *Table::At( int index )
{
	if( index < 0 || index >= (int)m_entries.size())
		return nullptr;
	return &m_entries[index];
}

int Table::Attach( int slot, const char *authId, const char *address, bool *restored, bool *clash )
{
	EnsureInit();
	if( restored ) *restored = false;
	if( clash ) *clash = false;
	if( slot < 1 || slot > 32 )
		return -1;
	if( m_slotEntry[slot] >= 0 && m_slotEntry[slot] < (int)m_entries.size() && m_entries[m_slotEntry[slot]].owner == slot )
		return m_slotEntry[slot];	// already attached this map

	std::string key = IdentityKey( authId, address );
	int heldBy = -1, free = -1;
	for( int i = 0; i < (int)m_entries.size(); i++ )
	{
		if( m_entries[i].key != key )
			continue;
		if( m_entries[i].owner >= 0 )
			heldBy = i;
		else
			free = i;
	}
	if( heldBy >= 0 )	// another connected player holds the same key (two instances on one PC, a LAN): this slot gets its own entry
	{
		char suffix[16];
		snprintf( suffix, sizeof( suffix ), "#%d", slot );
		key += suffix;
		if( clash ) *clash = true;
		free = -1;
		for( int i = 0; i < (int)m_entries.size(); i++ )
			if( m_entries[i].key == key && m_entries[i].owner < 0 )
				free = i;
	}
	if( free >= 0 )
	{
		m_entries[free].owner = slot;
		m_slotEntry[slot] = free;
		if( restored ) *restored = true;
		return free;
	}

	if( (int)m_entries.size() >= kMaxEntries )	// the cap: drop the oldest entry nobody owns (never an owned one)
	{
		int oldest = -1;
		for( int i = 0; i < (int)m_entries.size(); i++ )
			if( m_entries[i].owner < 0 && ( oldest < 0 || m_entries[i].order < m_entries[oldest].order ))
				oldest = i;
		if( oldest < 0 )
			return -1;
		m_entries.erase( m_entries.begin() + oldest );
		for( int s = 1; s <= 32; s++ )	// the indexes above it moved down by one
		{
			if( m_slotEntry[s] == oldest )
				m_slotEntry[s] = -1;
			else if( m_slotEntry[s] > oldest )
				m_slotEntry[s]--;
		}
	}
	Entry e;
	Clear( e.set );
	e.key = key;
	e.owner = slot;
	e.order = m_next++;
	m_entries.push_back( e );
	m_slotEntry[slot] = (int)m_entries.size() - 1;
	return m_slotEntry[slot];
}

void Table::Detach( int slot )
{
	EnsureInit();
	if( slot < 1 || slot > 32 )
		return;
	const int i = m_slotEntry[slot];
	if( i >= 0 && i < (int)m_entries.size() && m_entries[i].owner == slot )
		m_entries[i].owner = -1;
	m_slotEntry[slot] = -1;
}

const char *RefusalText( Refusal r )
{
	switch( r )
	{
	case Refusal::NoChangesLeft: return "No profile changes left on this map";
	case Refusal::Invalid: return "That profile has an invalid loadout";
	case Refusal::ModeForbids: return "Loadouts are not used in Gun game";
	case Refusal::Malformed: return "The profile could not be read";
	default: return "";
	}
}

const char *EventName( ProfileEvent e )
{
	switch( e )
	{
	case ProfileEvent::Registered: return "register";
	case ProfileEvent::Changed: return "change";
	case ProfileEvent::Same: return "same";
	case ProfileEvent::Refused: return "refuse";
	default: return "status";
	}
}

const char *RefusalName( Refusal r )
{
	switch( r )
	{
	case Refusal::NoChangesLeft: return "no-changes-left";
	case Refusal::Invalid: return "invalid";
	case Refusal::ModeForbids: return "mode";
	case Refusal::Malformed: return "malformed";
	default: return "none";
	}
}
}
