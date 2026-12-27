/*
tf_chat.cpp - Tactical Force P15co.1: see tf_chat.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_chat.h"
#include "tf_tdm_rules.h"
#include <string.h>
#include <ctype.h>

namespace tf_chat
{
const char *const kFloodNote = "You are sending messages too fast (at most 10 in 5 s). Wait a moment.";
const char *const kNoTeamNote = "You have no team: your message was not sent. Use Everyone.";

bool AcceptChar( int c )
{
	return c >= 32 && c <= 126;
}

std::string Sanitize( const char *text )
{
	std::string out;
	if( !text )
		return out;
	for( const unsigned char *p = (const unsigned char *)text; *p; p++ )
	{
		if( !AcceptChar( *p ))
			continue;
		out += *p == '"' ? '\'' : (char)*p;
	}
	size_t b = out.find_first_not_of( ' ' );
	if( b == std::string::npos )
		return std::string();
	out.erase( 0, b );
	if( (int)out.size() > kMaxText )
		out.resize( kMaxText );
	out.erase( out.find_last_not_of( ' ' ) + 1 );
	return out;
}

bool TeamChannelAllowed( bool modeHasTeams, tf_teams::Team own )
{
	return modeHasTeams && ( own == tf_teams::Team::Rebel || own == tf_teams::Team::SpecialForce );
}

bool Receives( Channel c, bool modeHasTeams, tf_teams::Team sender, tf_teams::Team reader )
{
	if( c == Channel::Everyone )
		return true;
	if( !modeHasTeams )
		return false;
	return sender != tf_teams::Team::Unassigned && sender == reader;
}

bool NoteReaches( const Audience &a, int readerSlot, tf_teams::Team readerTeam )
{
	switch( a.kind )
	{
	case Audience::Kind::All: return true;
	case Audience::Kind::One: return readerSlot == a.slot;
	case Audience::Kind::Team: return a.team != tf_teams::Team::Unassigned && readerTeam == a.team && ( a.exceptSlot == 0 || readerSlot != a.exceptSlot );
	}
	return false;
}

void FloodGate::Reset()
{
	m_n = 0;
	m_lastNote = 0.0f;
	m_noteSent = false;
}

bool FloodGate::Allow( float now )
{
	if( m_n > 0 && now < m_t[m_n - 1] )	// the clock went back (a new map): start over
		Reset();
	int drop = 0;
	while( drop < m_n && now - m_t[drop] >= kFloodWindow )
		drop++;
	if( drop )
	{
		for( int i = drop; i < m_n; i++ )
			m_t[i - drop] = m_t[i];
		m_n -= drop;
	}
	if( m_n >= kFloodCount )
		return false;
	m_t[m_n++] = now;
	return true;
}

bool FloodGate::NoteDue( float now )
{
	if( m_noteSent && now < m_lastNote )
		m_noteSent = false;
	if( m_noteSent && now - m_lastNote < kFloodNoteGap )
		return false;
	m_noteSent = true;
	m_lastNote = now;
	return true;
}

namespace
{
void PutLong( unsigned char *b, unsigned v )
{
	b[0] = (unsigned char)( v & 0xFF );
	b[1] = (unsigned char)( ( v >> 8 ) & 0xFF );
	b[2] = (unsigned char)( ( v >> 16 ) & 0xFF );
	b[3] = (unsigned char)( ( v >> 24 ) & 0xFF );
}
unsigned GetLong( const unsigned char *b )
{
	return (unsigned)b[0] | ( (unsigned)b[1] << 8 ) | ( (unsigned)b[2] << 16 ) | ( (unsigned)b[3] << 24 );
}
}

// layout: byte kind, byte flags (bit0 team, bit1 bot), byte sender slot, long chat id, byte team, string name, string text
int EncodeLine( const Line &l, unsigned char *buf, int cap )
{
	const int maxText = l.kind == LineKind::Note ? kMaxNoteText : kMaxText;
	if( !buf || (int)l.name.size() > kMaxName || (int)l.text.size() > maxText || l.teamId < 0 || l.teamId > 2 || l.senderSlot < 0 || l.senderSlot > 255 )
		return 0;
	const int need = 8 + (int)l.name.size() + 1 + (int)l.text.size() + 1;
	if( need > cap || need > kWireMaxBytes )
		return 0;
	int n = 0;
	buf[n++] = (unsigned char)l.kind;
	buf[n++] = (unsigned char)( ( l.team ? 1 : 0 ) | ( l.bot ? 2 : 0 ));
	buf[n++] = (unsigned char)l.senderSlot;
	PutLong( buf + n, l.chatId );
	n += 4;
	buf[n++] = (unsigned char)l.teamId;
	memcpy( buf + n, l.name.c_str(), l.name.size() + 1 );
	n += (int)l.name.size() + 1;
	memcpy( buf + n, l.text.c_str(), l.text.size() + 1 );
	n += (int)l.text.size() + 1;
	return n;
}

bool DecodeLine( const unsigned char *buf, int len, Line &out )
{
	if( !buf || len < 10 )
		return false;
	if( buf[0] > 1 )
		return false;
	Line l;
	l.kind = (LineKind)buf[0];
	l.team = ( buf[1] & 1 ) != 0;
	l.bot = ( buf[1] & 2 ) != 0;
	l.senderSlot = buf[2];
	l.chatId = GetLong( buf + 3 );
	l.teamId = buf[7];
	// bytes: 0 kind, 1 flags, 2 slot, 3..6 chat id, 7 team, 8.. name
	if( buf[7] > 2 )
		return false;
	int p = 8;
	int e = p;
	while( e < len && buf[e] ) e++;
	if( e >= len || e - p > kMaxName )
		return false;
	l.name.assign( (const char *)buf + p, e - p );
	p = e + 1;
	e = p;
	while( e < len && buf[e] ) e++;
	if( e >= len || e - p > ( l.kind == LineKind::Note ? kMaxNoteText : kMaxText ))
		return false;
	l.text.assign( (const char *)buf + p, e - p );
	out = l;
	return true;
}

// layout: byte op, long session, byte your slot, long your chat id, byte entry count, then per entry byte slot, long chat id, byte flags (bit0 bot)
int EncodeRoster( const RosterMsg &m, unsigned char *buf, int cap )
{
	const int count = (int)m.entries.size();
	const int need = 11 + count * 6;
	if( !buf || count > kRosterChunk || need > cap || m.yourSlot < 0 || m.yourSlot > 255 || (int)m.op > 2 )
		return 0;
	int n = 0;
	buf[n++] = (unsigned char)m.op;
	PutLong( buf + n, m.session );
	n += 4;
	buf[n++] = (unsigned char)m.yourSlot;
	PutLong( buf + n, m.yourChatId );
	n += 4;
	buf[n++] = (unsigned char)count;
	for( const RosterEntry &e : m.entries )
	{
		if( e.slot < 0 || e.slot > 255 )
			return 0;
		buf[n++] = (unsigned char)e.slot;
		PutLong( buf + n, e.chatId );
		n += 4;
		buf[n++] = (unsigned char)( e.bot ? 1 : 0 );
	}
	return n;
}

bool DecodeRoster( const unsigned char *buf, int len, RosterMsg &out )
{
	if( !buf || len < 11 || buf[0] > 2 )
		return false;
	const int count = buf[10];
	if( count > kRosterChunk || len < 11 + count * 6 )
		return false;
	RosterMsg m;
	m.op = (RosterOp)buf[0];
	m.session = GetLong( buf + 1 );
	m.yourSlot = buf[5];
	m.yourChatId = GetLong( buf + 6 );
	for( int i = 0; i < count; i++ )
	{
		const unsigned char *p = buf + 11 + i * 6;
		RosterEntry e;
		e.slot = p[0];
		e.chatId = GetLong( p + 1 );
		e.bot = ( p[5] & 1 ) != 0;
		m.entries.push_back( e );
	}
	out = m;
	return true;
}

float FloatAlpha( float age )
{
	if( age >= kFloatSeconds )
		return 0.0f;
	const float fadeStart = kFloatSeconds - kFloatFadeSeconds;
	if( age <= fadeStart )
		return 1.0f;
	return ( kFloatSeconds - age ) / kFloatFadeSeconds;
}

Rgb NameColour( int teamId, Rgb noTeam )
{
	tf_tdm_rules::Rgb c = { 0, 0, 0 };
	if( teamId > 0 && tf_tdm_rules::HudColour( tf_teams::FromInt( teamId ), c ))
		return { c.r, c.g, c.b };
	return noTeam;
}

unsigned BotChatId( const char *name )
{
	unsigned h = 2166136261u;
	for( const unsigned char *p = (const unsigned char *)( name ? name : "" ); *p; p++ )
	{
		h ^= *p;
		h *= 16777619u;
	}
	return 0x80000000u | ( h & 0x7FFFFFFFu );
}

namespace
{
bool Empty( const char *s ) { return !s || !s[0]; }
bool Is( const char *s, const char *want )
{
	if( !s )
		return false;
	for( ; *s && *want; s++, want++ )
		if( tolower( (unsigned char)*s ) != tolower( (unsigned char)*want ))
			return false;
	return !*s && !*want;
}
}

KeyChange MigrateKeys( const KeyFacts &f )
{
	KeyChange c = { false, false, false };
	c.enterToChat = ( Empty( f.enter ) || Is( f.enter, "+attack" )) && !f.chatBoundElsewhere;
	c.unbindY = Is( f.y, "messagemode" );
	c.unbindU = Is( f.u, "messagemode2" );
	return c;
}
}
