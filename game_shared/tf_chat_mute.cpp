/*
tf_chat_mute.cpp - Tactical Force P15co.3: see tf_chat_mute.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_chat_mute.h"
#include <algorithm>

namespace tf_chat_mute
{
const char *const kUsageText = "Usage: /mute <name> or /unmute <name>";
const char *const kSelfText = "You cannot mute yourself.";

bool MuteSet::Add( unsigned id )
{
	if( id == 0 || Has( id ))
		return false;
	m_ids.push_back( id );
	return true;
}

bool MuteSet::Remove( unsigned id )
{
	auto it = std::find( m_ids.begin(), m_ids.end(), id );
	if( it == m_ids.end())
		return false;
	m_ids.erase( it );
	return true;
}

bool MuteSet::Has( unsigned id ) const
{
	return id != 0 && std::find( m_ids.begin(), m_ids.end(), id ) != m_ids.end();
}

int MuteSet::CountAmong( const unsigned *ids, int n ) const
{
	int c = 0;
	for( int i = 0; ids && i < n; i++ )
		if( Has( ids[i] ))
			c++;
	return c;
}

namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

std::string Lowered( const std::string &s )
{
	std::string o = s;
	for( char &c : o )
		c = Lower( c );
	return o;
}

std::string Trimmed( const std::string &s )
{
	size_t a = 0, b = s.size();
	while( a < b && ( s[a] == ' ' || s[a] == '\t' )) a++;
	while( b > a && ( s[b - 1] == ' ' || s[b - 1] == '\t' )) b--;
	return s.substr( a, b - a );
}
}

Parsed ParseCommand( const char *text )
{
	Parsed p;
	if( !text || text[0] != '/' )
		return p;
	const std::string all = text + 1;
	const size_t sp = all.find( ' ' );
	p.word = sp == std::string::npos ? all : all.substr( 0, sp );
	const std::string w = Lowered( p.word );
	const std::string rest = sp == std::string::npos ? "" : Trimmed( all.substr( sp + 1 ));
	if( w == "mute" || w == "unmute" )
	{
		p.cmd = rest.empty() ? Command::Usage : ( w == "mute" ? Command::Mute : Command::Unmute );
		p.name = rest;
		return p;
	}
	p.cmd = Command::Unknown;
	return p;
}

Match Resolve( const char *query, const std::vector<Candidate> &roster, int ownSlot, int &foundIndex )
{
	foundIndex = -1;
	const std::string q = Lowered( Trimmed( query ? query : "" ));
	if( q.empty())
		return Match::Empty;
	int exact = -1, exactCount = 0, part = -1, partCount = 0;
	for( int i = 0; i < (int)roster.size(); i++ )
	{
		const std::string n = Lowered( roster[i].name );
		if( n == q )
		{
			exact = i;
			exactCount++;
		}
		else if( n.find( q ) != std::string::npos )
		{
			part = i;
			partCount++;
		}
	}
	int pick = -1;
	if( exactCount == 1 )
		pick = exact;
	else if( exactCount > 1 )
		return Match::Ambiguous;
	else if( partCount == 1 )
		pick = part;
	else if( partCount > 1 )
		return Match::Ambiguous;
	else
		return Match::NotFound;
	foundIndex = pick;
	return roster[pick].slot == ownSlot ? Match::Self : Match::Found;
}

std::string MutedText( const char *name ) { return std::string( "You muted " ) + ( name ? name : "" ) + ". Their messages are hidden."; }
std::string UnmutedText( const char *name ) { return std::string( name ? name : "" ) + " is no longer muted."; }
std::string AlreadyMutedText( const char *name ) { return std::string( name ? name : "" ) + " is already muted."; }
std::string NotMutedText( const char *name ) { return std::string( name ? name : "" ) + " is not muted."; }
std::string NotFoundText( const char *query ) { return std::string( "No player named " ) + ( query ? query : "" ) + "."; }
std::string AmbiguousText( const char *query ) { return std::string( "More than one player matches " ) + ( query ? query : "" ) + ": type more of the name."; }
std::string UnknownCommandText( const char *word ) { return std::string( "Unknown command: /" ) + ( word ? word : "" ); }
}
