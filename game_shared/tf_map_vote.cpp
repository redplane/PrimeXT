/*
tf_map_vote.cpp - Tactical Force P15ca.17: see tf_map_vote.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_map_vote.h"
#include "tf_game_mode.h"
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

namespace tf_map_vote
{
const char *StageName( Stage s )
{
	switch( s )
	{
	case Stage::None: return "none";
	case Stage::Result: return "result";
	case Stage::Play: return "play";
	case Stage::Map: return "map";
	case Stage::Show: return "show";
	case Stage::Finished: return "finished";
	}
	return "";
}

Timeline MakeTimeline( float now, float holdUntil )
{
	Timeline t;
	t.begin = holdUntil > now ? holdUntil : now;
	t.playEnd = t.begin + kResultSeconds + kPlaySeconds;
	t.mapEnd = t.playEnd + kMapSeconds;
	t.showEnd = t.mapEnd + kShowSeconds;
	return t;
}

float ResultEnd( const Timeline &t )
{
	return t.begin + kResultSeconds;
}

Stage StageAt( const Timeline &t, float now )
{
	if( now < t.begin ) return Stage::None;
	if( now < ResultEnd( t )) return Stage::Result;
	if( now < t.playEnd ) return Stage::Play;
	if( now < t.mapEnd ) return Stage::Map;
	if( now < t.showEnd ) return Stage::Show;
	return Stage::Finished;
}

void CloseStage( Timeline &t, Stage s, float newEnd )
{
	float *end = nullptr;
	if( s == Stage::Play ) end = &t.playEnd;
	else if( s == Stage::Map ) end = &t.mapEnd;
	else return;
	if( newEnd >= *end )
		return;
	const float d = *end - newEnd;
	if( s == Stage::Play )
	{
		t.playEnd -= d;
		t.mapEnd -= d;
		t.showEnd -= d;
	}
	else
	{
		t.mapEnd -= d;
		t.showEnd -= d;
	}
}

float EarlyClose( float end, float now, int humans, int voted )
{
	if( humans <= 0 || voted < humans )
		return end;
	const float c = now + kEarlyCloseSeconds;
	return c < end ? c : end;
}

namespace
{
std::string Lower( const std::string &s )
{
	std::string r = s;
	for( char &c : r )
		c = (char)tolower( (unsigned char)c );
	return r;
}
}

std::vector<tf_create_server::GamePlay> PlayOptions( const std::vector<std::string> &installedMaps )
{
	std::vector<tf_create_server::GamePlay> out;
	for( int g = 0; g < (int)tf_create_server::GamePlay::Count; g++ )
	{
		const tf_create_server::GamePlay play = (tf_create_server::GamePlay)g;
		for( const std::string &m : installedMaps )
			if( tf_create_server::MapFits( play, m.c_str()))
			{
				out.push_back( play );
				break;
			}
	}
	return out;
}

std::vector<std::string> PickMaps( tf_create_server::GamePlay g, const std::vector<std::string> &installedMaps, const char *currentMap, unsigned seed )
{
	const std::string cur = Lower( currentMap ? currentMap : "" );
	std::vector<std::string> fit, others;
	std::vector<std::string> seen;
	std::string currentName;	// the installed spelling of the current map
	for( const std::string &m : installedMaps )
	{
		if( !tf_create_server::MapFits( g, m.c_str()))
			continue;
		const std::string l = Lower( m );
		if( std::find( seen.begin(), seen.end(), l ) != seen.end())
			continue;
		seen.push_back( l );
		if( l == cur )
		{
			currentName = m;
			continue;
		}
		fit.push_back( m );
	}
	// P15cd.1: the current map (when it fits the game play) is the first option, then up to kMaxMapOptions - 1 others
	const size_t room = currentName.empty() ? (size_t)kMaxMapOptions : (size_t)kMaxMapOptions - 1;
	// a partial Fisher-Yates shuffle with a small deterministic generator (the same seed gives the same maps)
	unsigned state = seed ? seed : 0x9e3779b9u;
	auto next = [&state]() { state = state * 1664525u + 1013904223u; return state >> 8; };
	const size_t take = fit.size() < room ? fit.size() : room;
	for( size_t i = 0; i < take; i++ )
	{
		const size_t j = i + next() % ( fit.size() - i );
		std::swap( fit[i], fit[j] );
	}
	fit.resize( take );
	std::sort( fit.begin(), fit.end(), []( const std::string &a, const std::string &b ) { return Lower( a ) < Lower( b ); } );
	if( !currentName.empty())
		fit.insert( fit.begin(), currentName );
	return fit;
}

tf_create_server::GamePlay CurrentPlay( const char *tfModeSetting )
{
	if( tfModeSetting )
	{
		if( !strcmp( tfModeSetting, "tdm" )) return tf_create_server::GamePlay::TeamDeathmatch;
		if( !strcmp( tfModeSetting, "ffa" )) return tf_create_server::GamePlay::FreeForAll;
		if( tf_game_mode::IsGhostSetting( tfModeSetting )) return tf_create_server::GamePlay::Ghost;	// P15cf.2
		if( tf_game_mode::IsZombieSetting( tfModeSetting )) return tf_create_server::GamePlay::Zombie;	// P15ci.1
	}
	return tf_create_server::GamePlay::Default;
}

TallyResult Tally( const int *votes, int voters, int options, int currentOption, float roll )
{
	TallyResult r = { -1, TallyWhy::NoneRandom };
	if( options <= 0 )
		return r;
	if( roll < 0.0f ) roll = 0.0f;
	if( roll >= 1.0f ) roll = 0.999999f;
	int counts[32] = {};
	const int n = options < 32 ? options : 32;
	int best = 0;
	for( int i = 0; votes && i < voters; i++ )
		if( votes[i] >= 0 && votes[i] < n )
		{
			counts[votes[i]]++;
			if( counts[votes[i]] > best )
				best = counts[votes[i]];
		}
	if( best == 0 )
	{
		if( currentOption >= 0 && currentOption < options )
			return { currentOption, TallyWhy::NoneCurrent };
		int w = (int)( roll * options );
		if( w >= options ) w = options - 1;
		return { w, TallyWhy::NoneRandom };
	}
	int tied[32], nt = 0;
	for( int i = 0; i < n; i++ )
		if( counts[i] == best )
			tied[nt++] = i;
	if( nt == 1 )
		return { tied[0], TallyWhy::Votes };
	for( int i = 0; i < nt; i++ )
		if( tied[i] == currentOption )
			return { currentOption, TallyWhy::TieCurrent };
	int k = (int)( roll * nt );
	if( k >= nt ) k = nt - 1;
	return { tied[k], TallyWhy::TieRandom };
}

const char *TallyWhyName( TallyWhy w )
{
	switch( w )
	{
	case TallyWhy::Votes: return "votes";
	case TallyWhy::TieCurrent: return "tie-current";
	case TallyWhy::TieRandom: return "tie-random";
	case TallyWhy::NoneCurrent: return "none-current";
	case TallyWhy::NoneRandom: return "none-random";
	}
	return "";
}

int Encode( Stage s, float secondsLeft, int myVote, int winner, const int *counts, int n, const std::string *context, const std::vector<std::string> *options, unsigned char *out, int cap )
{
	if( !out || n < 0 || n > kMaxOptions || (int)s > (int)Stage::Finished )
		return -1;
	const bool strings = context && options && (int)options->size() == n;
	int len = 5 + n;
	if( strings )
	{
		len += (int)context->size() + 1;
		for( const std::string &o : *options )
			len += (int)o.size() + 1;
	}
	if( len > cap )
		return -1;
	int q = (int)( secondsLeft * 4.0f + 0.5f );
	q = q < 0 ? 0 : ( q > 255 ? 255 : q );
	int p = 0;
	out[p++] = (unsigned char)( (int)s | ( strings ? kStringsFlag : 0 ));
	out[p++] = (unsigned char)q;
	out[p++] = (unsigned char)( myVote < 0 ? 0 : ( myVote > 255 ? 255 : myVote ));
	out[p++] = (unsigned char)( winner < 0 ? 0 : ( winner > 255 ? 255 : winner ));
	out[p++] = (unsigned char)n;
	for( int i = 0; i < n; i++ )
	{
		const int c = counts ? counts[i] : 0;
		out[p++] = (unsigned char)( c < 0 ? 0 : ( c > 255 ? 255 : c ));
	}
	if( strings )
	{
		memcpy( out + p, context->c_str(), context->size() + 1 );
		p += (int)context->size() + 1;
		for( const std::string &o : *options )
		{
			memcpy( out + p, o.c_str(), o.size() + 1 );
			p += (int)o.size() + 1;
		}
	}
	return p;
}

bool Decode( const unsigned char *in, int len, Stage &s, float &secondsLeft, int &myVote, int &winner, std::vector<int> &counts, bool &hasStrings, std::string &context, std::vector<std::string> &options )
{
	counts.clear();
	options.clear();
	context.clear();
	hasStrings = false;
	if( !in || len < 5 )
		return false;
	const int st = in[0] & ~kStringsFlag;
	if( st > (int)Stage::Finished )
		return false;
	const int n = in[4];
	if( n > kMaxOptions || len < 5 + n )
		return false;
	s = (Stage)st;
	hasStrings = ( in[0] & kStringsFlag ) != 0;
	secondsLeft = in[1] / 4.0f;
	myVote = in[2];
	winner = in[3];
	int p = 5;
	for( int i = 0; i < n; i++ )
		counts.push_back( in[p++] );
	if( !hasStrings )
		return true;
	auto readString = [&]( std::string &dst ) -> bool
	{
		int e = p;
		while( e < len && in[e] )
			e++;
		if( e >= len )
			return false;	// no terminator
		dst.assign( (const char *)in + p, e - p );
		p = e + 1;
		return true;
	};
	if( !readString( context ))
		goto bad;
	for( int i = 0; i < n; i++ )
	{
		std::string o;
		if( !readString( o ))
			goto bad;
		options.push_back( o );
	}
	return true;
bad:
	counts.clear();
	options.clear();
	context.clear();
	hasStrings = false;
	return false;
}

std::string StateText( const State &st )
{
	std::string t = std::to_string( st.seq ) + " " + std::to_string( (int)st.stage ) + " " + std::to_string( (int)( st.secondsLeft * 10.0f + 0.5f ))
		+ " " + std::to_string( st.myVote ) + " " + std::to_string( st.winner );
	for( int c : st.counts )
		t += " " + std::to_string( c );
	return t;
}

bool ParseStateText( const char *text, State &out )
{
	out = State{ 0, Stage::None, 0.0f, 0, 0, {} };
	if( !text )
		return false;
	int v[5 + kMaxOptions];
	int n = 0;
	const char *p = text;
	while( *p )
	{
		while( *p == ' ' )
			p++;
		if( !*p )
			break;
		char *end = nullptr;
		const long x = strtol( p, &end, 10 );
		if( end == p || ( *end && *end != ' ' ) || n >= 5 + kMaxOptions )
			return false;
		v[n++] = (int)x;
		p = end;
	}
	if( n < 5 || v[1] < 0 || v[1] > (int)Stage::Finished || v[2] < 0 )
		return false;
	out.seq = v[0];
	out.stage = (Stage)v[1];
	out.secondsLeft = v[2] / 10.0f;
	out.myVote = v[3];
	out.winner = v[4];
	for( int i = 5; i < n; i++ )
		out.counts.push_back( v[i] );
	return true;
}

std::vector<std::string> SplitOptions( const char *text )
{
	std::vector<std::string> out;
	if( !text || !text[0] )
		return out;
	std::string cur;
	for( const char *p = text; *p; p++ )
	{
		if( *p == ';' )
		{
			out.push_back( cur );
			cur.clear();
		}
		else
			cur += *p;
	}
	out.push_back( cur );
	return out;
}
}
