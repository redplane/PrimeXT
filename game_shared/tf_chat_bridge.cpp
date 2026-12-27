/*
tf_chat_bridge.cpp - Tactical Force P15co.1: see tf_chat_bridge.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_chat_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace tf_chat_bridge
{
std::string EncodeState( const State &s )
{
	char buf[96];
	snprintf( buf, sizeof( buf ), "%d %d %d %d %d %u", s.seq, s.channel, s.teamAllowed ? 1 : 0, s.filter, s.mutedCount, s.ownChatId );
	return buf;
}

bool DecodeState( const char *text, State &out )
{
	if( !text )
		return false;
	int seq, channel, allowed, filter, muted, consumed = 0;
	unsigned id;
	if( sscanf( text, "%d %d %d %d %d %u%n", &seq, &channel, &allowed, &filter, &muted, &id, &consumed ) != 6 )
		return false;
	for( const char *p = text + consumed; *p; p++ )
		if( *p != ' ' )
			return false;	// trailing text
	if(( channel != 0 && channel != 1 ) || ( allowed != 0 && allowed != 1 ) || filter < 0 || muted < 0 )
		return false;
	out = { seq, channel, allowed != 0, filter, muted, id };
	return true;
}

namespace
{
void AppendClean( std::string &out, const std::string &s )
{
	for( char c : s )
		out += (unsigned char)c < 32 ? ' ' : c;
}

// splits one record at its first 8 tabs (the 9th field, the text, is the rest of the line)
bool Split( const std::string &rec, std::string *f )
{
	size_t p = 0;
	for( int i = 0; i < 8; i++ )
	{
		const size_t t = rec.find( '\t', p );
		if( t == std::string::npos )
			return false;
		f[i] = rec.substr( p, t - p );
		p = t + 1;
	}
	f[8] = rec.substr( p );
	return true;
}

bool ToNumber( const std::string &s, unsigned long long &v )
{
	if( s.empty() || s.size() > 12 )
		return false;
	for( char c : s )
		if( c < '0' || c > '9' )
			return false;
	v = strtoull( s.c_str(), NULL, 10 );
	return true;
}
}

std::string EncodeHistory( const tf_chat_history::Entry *const *view, int n )
{
	std::string out;
	if( !view )
		return out;
	char head[96];
	for( int i = 0; i < n; i++ )
	{
		const tf_chat_history::Entry &e = *view[i];
		snprintf( head, sizeof( head ), "%d\t", e.seq );
		out += head;
		AppendClean( out, e.clock );
		snprintf( head, sizeof( head ), "\t%d\t%d\t%d\t%u\t%d\t", e.line.kind == tf_chat::LineKind::Note ? 1 : 0, ( e.line.team ? 1 : 0 ) | ( e.line.bot ? 2 : 0 ), e.line.teamId, e.line.chatId, e.line.senderSlot );
		out += head;
		AppendClean( out, e.line.name );
		out += '\t';
		AppendClean( out, e.line.text );
		out += '\n';
	}
	return out;
}

int DecodeHistory( const char *text, std::vector<Record> &out )
{
	if( !text )
		return 0;
	int decoded = 0;
	const char *p = text;
	while( *p )
	{
		const char *e = strchr( p, '\n' );
		const std::string rec = e ? std::string( p, e - p ) : std::string( p );
		p = e ? e + 1 : p + rec.size();
		std::string f[9];
		unsigned long long seq, kind, flags, team, chat, slot;
		if( !Split( rec, f ) || !ToNumber( f[0], seq ) || !ToNumber( f[2], kind ) || !ToNumber( f[3], flags ) || !ToNumber( f[4], team ) || !ToNumber( f[5], chat ) || !ToNumber( f[6], slot ))
			continue;
		if( seq > 2000000000ull || kind > 1 || flags > 3 || team > 2 || chat > 0xFFFFFFFFull || slot > 255 || f[1].size() > 5 )
			continue;
		Record r;
		r.seq = (int)seq;
		memcpy( r.clock, f[1].c_str(), f[1].size() + 1 );
		r.kind = kind ? tf_chat::LineKind::Note : tf_chat::LineKind::Player;
		r.team = ( flags & 1 ) != 0;
		r.bot = ( flags & 2 ) != 0;
		r.teamId = (int)team;
		r.chatId = (unsigned)chat;
		r.senderSlot = (int)slot;
		r.name = f[7];
		r.text = f[8];
		out.push_back( r );
		decoded++;
	}
	return decoded;
}

std::string EncodeRoster( const std::vector<RosterRow> &rows )
{
	std::string out;
	char head[96];
	for( const RosterRow &r : rows )
	{
		snprintf( head, sizeof( head ), "%d\t%u\t%d\t%d\t%d\t%d\t", r.slot, r.chatId, r.bot ? 1 : 0, r.teamId, r.relation, r.muted ? 1 : 0 );
		out += head;
		AppendClean( out, r.name );
		out += '\n';
	}
	return out;
}

int DecodeRoster( const char *text, std::vector<RosterRow> &out )
{
	if( !text )
		return 0;
	int decoded = 0;
	const char *p = text;
	while( *p )
	{
		const char *e = strchr( p, '\n' );
		const std::string rec = e ? std::string( p, e - p ) : std::string( p );
		p = e ? e + 1 : p + rec.size();
		std::string f[7];
		size_t at = 0;
		bool ok = true;
		for( int i = 0; i < 6 && ok; i++ )
		{
			const size_t t = rec.find( '\t', at );
			if( t == std::string::npos ) { ok = false; break; }
			f[i] = rec.substr( at, t - at );
			at = t + 1;
		}
		if( !ok )
			continue;
		f[6] = rec.substr( at );
		unsigned long long slot, chat, flags, team, rel, muted;
		if( !ToNumber( f[0], slot ) || !ToNumber( f[1], chat ) || !ToNumber( f[2], flags ) || !ToNumber( f[3], team ) || !ToNumber( f[4], rel ) || !ToNumber( f[5], muted ))
			continue;
		if( slot > 255 || chat > 0xFFFFFFFFull || flags > 1 || team > 2 || rel > 3 || muted > 1 || f[6].empty())
			continue;
		RosterRow r;
		r.slot = (int)slot;
		r.chatId = (unsigned)chat;
		r.bot = flags != 0;
		r.teamId = (int)team;
		r.relation = (int)rel;
		r.muted = muted != 0;
		r.name = f[6];
		out.push_back( r );
		decoded++;
	}
	return decoded;
}
}
