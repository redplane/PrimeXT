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
	case Stage::Weather: return "weather";
	case Stage::Team: return "team";
	}
	return "";
}

bool KnownStage( int value )
{
	return value >= (int)Stage::None && value <= (int)Stage::Team;
}

int Order( Stage s )
{
	switch( s )
	{
	case Stage::None: return 0;
	case Stage::Result: return 1;
	case Stage::Play: return 2;
	case Stage::Map: return 3;
	case Stage::Team: return 4;
	case Stage::Weather: return 5;
	case Stage::Show: return 6;
	case Stage::Finished: return 7;
	}
	return 0;
}

bool IsVoteStage( Stage s )
{
	return s == Stage::Play || s == Stage::Map || s == Stage::Team || s == Stage::Weather;
}

bool IsScreenStage( Stage s )
{
	return IsVoteStage( s ) || s == Stage::Show;
}

int MaxOptionsFor( Stage s )
{
	return s == Stage::Weather ? kMaxWeatherOptions : ( s == Stage::Play ? kMaxPlayStageOptions : kMaxOptions );	// Team: kMaxOptions (the stage sends 3); P15cr.5: Play holds the plays and the three Zombie kinds
}

Timeline MakeTimeline( float now, float holdUntil, bool weatherStage, bool teamStage )
{
	Timeline t;
	t.begin = holdUntil > now ? holdUntil : now;
	t.playEnd = t.begin + kResultSeconds + kPlaySeconds;
	t.mapEnd = t.playEnd + kMapSeconds;
	t.teamEnd = t.mapEnd + ( teamStage ? kTeamSeconds : 0.0f );
	t.weatherEnd = t.teamEnd + ( weatherStage ? kWeatherSeconds : 0.0f );
	t.showEnd = t.weatherEnd + kShowSeconds;
	return t;
}

Timeline MakeTimeline( float now, float holdUntil, bool weatherStage )
{
	return MakeTimeline( now, holdUntil, weatherStage, false );
}

Timeline MakeTimeline( float now, float holdUntil )
{
	return MakeTimeline( now, holdUntil, false );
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
	if( now < t.teamEnd ) return Stage::Team;
	if( now < t.weatherEnd ) return Stage::Weather;
	if( now < t.showEnd ) return Stage::Show;
	return Stage::Finished;
}

void CloseStage( Timeline &t, Stage s, float newEnd )
{
	float *end = nullptr;
	if( s == Stage::Play ) end = &t.playEnd;
	else if( s == Stage::Map ) end = &t.mapEnd;
	else if( s == Stage::Team ) end = &t.teamEnd;
	else if( s == Stage::Weather ) end = &t.weatherEnd;
	else return;
	if( newEnd >= *end )
		return;
	const float d = *end - newEnd;
	if( s == Stage::Play )
		t.playEnd -= d;
	if( s == Stage::Play || s == Stage::Map )
		t.mapEnd -= d;
	if( s != Stage::Weather )
		t.teamEnd -= d;
	t.weatherEnd -= d;
	t.showEnd -= d;
}

void SkipStage( Timeline &t, Stage s )
{
	if( s == Stage::Team )
	{
		const float len = t.teamEnd - t.mapEnd;
		if( len <= 0.0f )
			return;
		t.teamEnd = t.mapEnd;
		t.weatherEnd -= len;
		t.showEnd -= len;
	}
	else if( s == Stage::Weather )
	{
		const float len = t.weatherEnd - t.teamEnd;
		if( len <= 0.0f )
			return;
		t.weatherEnd = t.teamEnd;
		t.showEnd -= len;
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

WeatherChoices WeatherOptions( tf_create_server::GamePlay g, const tf_weather_choice::Bans &bans )
{
	using tf_weather_choice::HostKind;
	WeatherChoices c;
	c.times = tf_create_server::WeatherTimesFor( g );	// Random first; Ghost and Zombie: Random, Dusk, Night
	for( HostKind k : tf_create_server::WeatherKindsFor( g ))	// Random first; Snow already left out for Ghost and Zombie
	{
		if( k == HostKind::Off )
			continue;	// a vote never switches the weather off
		if(( k == HostKind::Rain && bans.rain ) || ( k == HostKind::Snow && bans.snow ) || ( k == HostKind::Fog && bans.fog ) || ( k == HostKind::Storm && ( bans.storm || bans.rain )))
			continue;
		c.kinds.push_back( k );
	}
	return c;
}

int PlayKindCount( int playCount, int optionCount )
{
	const int k = optionCount - playCount;
	return playCount >= 0 && k >= 1 && k <= kZombieKinds ? k : 0;
}

std::string PlayContext( const std::string &currentPlayName, int playCount )
{
	return currentPlayName + "|" + std::to_string( playCount );
}

bool ParsePlayContext( const std::string &ctx, std::string &currentPlayName, int &playCount )
{
	const size_t bar = ctx.find( '|' );
	if( bar == std::string::npos )
	{
		currentPlayName = ctx;
		playCount = -1;
		return true;
	}
	currentPlayName = ctx.substr( 0, bar );
	playCount = -1;
	const std::string num = ctx.substr( bar + 1 );
	if( num.empty() || num.size() > 2 )
		return false;
	int v = 0;
	for( char c : num )
	{
		if( c < '0' || c > '9' )
			return false;
		v = v * 10 + ( c - '0' );
	}
	if( v > kMaxPlayOptions )
		return false;
	playCount = v;
	return true;
}

bool PlayVoterDone( int playPick, int kindPick, int zombieOption )
{
	if( playPick < 0 )
		return false;
	if( zombieOption >= 0 && playPick == zombieOption )
		return kindPick >= 0 && kindPick < kZombieKinds;
	return true;
}

ZombieKindTally TallyZombieKind( const int *playVotes, const int *kindVotes, int voters, int zombieOption, float roll )
{
	ZombieKindTally t = { false, tf_zombie_type::kDefaultType, ZombieKindWhy::None, { 0, 0, 0 } };
	if( zombieOption < 0 || !playVotes )
		return t;
	int zombieVoters = 0;
	for( int i = 0; i < voters; i++ )
	{
		if( playVotes[i] != zombieOption )
			continue;
		zombieVoters++;
		const int k = kindVotes ? kindVotes[i] : -1;
		t.counts[k >= 0 && k < kZombieKinds ? k : (int)tf_zombie_type::ZombieType::Mix]++;	// no kind picked: counts for Mix
	}
	if( !zombieVoters )
		return t;
	int best = 0;
	for( int k = 0; k < kZombieKinds; k++ )
		if( t.counts[k] > best )
			best = t.counts[k];
	int tied[kZombieKinds], nt = 0;
	for( int k = 0; k < kZombieKinds; k++ )
		if( t.counts[k] == best )
			tied[nt++] = k;
	if( roll < 0.0f ) roll = 0.0f;
	if( roll >= 1.0f ) roll = 0.999999f;
	int pick = (int)( roll * nt );
	if( pick >= nt ) pick = nt - 1;
	t.voted = true;
	t.type = (tf_zombie_type::ZombieType)tied[nt == 1 ? 0 : pick];
	t.why = nt == 1 ? ZombieKindWhy::Votes : ZombieKindWhy::TieRandom;
	return t;
}

const char *ZombieKindWhyName( ZombieKindWhy w )
{
	switch( w )
	{
	case ZombieKindWhy::Votes: return "votes";
	case ZombieKindWhy::TieRandom: return "tie-random";
	case ZombieKindWhy::None: return "none";
	}
	return "";
}

int KindCountFor( tf_create_server::GamePlay g )
{
	switch( g )
	{
	case tf_create_server::GamePlay::Zombie: return kZombieKinds;
	case tf_create_server::GamePlay::TeamDeathmatch:
	case tf_create_server::GamePlay::FreeForAll: return kDeathmatchKinds;
	default: return 0;
	}
}

PlayRows MakePlayRows( const std::vector<tf_create_server::GamePlay> &plays )
{
	PlayRows r;
	r.playCount = (int)plays.size();
	int first = 0;
	for( tf_create_server::GamePlay g : { tf_create_server::GamePlay::Zombie, tf_create_server::GamePlay::TeamDeathmatch, tf_create_server::GamePlay::FreeForAll } )
	{
		const int at = (int)( std::find( plays.begin(), plays.end(), g ) - plays.begin());
		if( at >= (int)plays.size() || r.n >= kMaxKindRows )
			continue;
		r.row[r.n] = { at, KindCountFor( g ), first };
		first += KindCountFor( g );
		r.n++;
	}
	// P15dc.2 (D2.3): one order row per offered Team Deathmatch / Free For All play, after every kind tile
	for( tf_create_server::GamePlay g : { tf_create_server::GamePlay::TeamDeathmatch, tf_create_server::GamePlay::FreeForAll } )
	{
		const int at = (int)( std::find( plays.begin(), plays.end(), g ) - plays.begin());
		if( at >= (int)plays.size() || r.orderN >= kMaxOrderRows )
			continue;
		r.order[r.orderN] = { at, kGunGameOrders, first };
		first += kGunGameOrders;
		r.orderN++;
	}
	return r;
}

std::string PlayContext( const std::string &currentPlayName, const PlayRows &rows )
{
	if( rows.n <= 0 )
		return currentPlayName;
	std::string s = currentPlayName + "|" + std::to_string( rows.playCount ) + "|";
	for( int i = 0; i < rows.n; i++ )
		s += ( i ? "," : "" ) + std::to_string( rows.row[i].playOption ) + ":" + std::to_string( rows.row[i].kindCount );
	if( rows.orderN > 0 )
	{
		s += "|";
		for( int i = 0; i < rows.orderN; i++ )
			s += ( i ? "," : "" ) + std::to_string( rows.order[i].playOption ) + ":" + std::to_string( rows.order[i].kindCount );
	}
	return s;
}

bool ParsePlayRows( const std::string &ctx, int optionCount, const std::vector<std::string> &options, std::string &currentPlayName, PlayRows &rows )
{
	rows = PlayRows();
	currentPlayName.clear();
	const size_t bar = ctx.find( '|' );
	if( bar == std::string::npos )
	{
		currentPlayName = ctx;
		return true;
	}
	const size_t bar2 = ctx.find( '|', bar + 1 );
	const size_t bar3 = bar2 == std::string::npos ? std::string::npos : ctx.find( '|', bar2 + 1 );	// P15dc.2: the optional fourth part, the order rows
	if( bar3 != std::string::npos && ctx.find( '|', bar3 + 1 ) != std::string::npos )
		return false;
	std::string name, head = bar2 == std::string::npos ? ctx : ctx.substr( 0, bar2 );
	int playCount = -1;
	if( !ParsePlayContext( head, name, playCount ) || playCount < 0 )
		return false;
	if( bar2 == std::string::npos )
	{
		// the P15cr.5 context: one Zombie row when the option count says so
		const int k = PlayKindCount( playCount, optionCount );
		int at = -1;
		for( int i = 0; i < playCount && i < (int)options.size(); i++ )
			if( options[i] == tf_create_server::GamePlayName( tf_create_server::GamePlay::Zombie ))
				at = i;
		currentPlayName = name;
		rows.playCount = playCount;
		if( k > 0 && at >= 0 )
		{
			rows.row[0] = { at, k, 0 };
			rows.n = 1;
		}
		return true;
	}
	// "<play option>:<tile count>" items, comma separated; false on junk (an item of more than 6 characters, a non-digit, a missing part)
	struct Item { int opt, cnt; };
	auto parseItems = []( const std::string &text, Item *out, int cap, int &count ) -> bool
	{
		count = 0;
		size_t p = 0;
		while( p < text.size())
		{
			const size_t comma = text.find( ',', p );
			const std::string item = text.substr( p, comma == std::string::npos ? std::string::npos : comma - p );
			const size_t colon = item.find( ':' );
			if( colon == std::string::npos || colon == 0 || colon + 1 >= item.size() || item.size() > 6 || count >= cap )
				return false;
			int opt = 0, cnt = 0;
			for( size_t i = 0; i < item.size(); i++ )
			{
				if( i == colon )
					continue;
				if( item[i] < '0' || item[i] > '9' )
					return false;
				( i < colon ? opt : cnt ) = ( i < colon ? opt : cnt ) * 10 + ( item[i] - '0' );
			}
			out[count++] = { opt, cnt };
			if( comma == std::string::npos )
				break;
			p = comma + 1;
		}
		return true;
	};
	const std::string text = bar3 == std::string::npos ? ctx.substr( bar2 + 1 ) : ctx.substr( bar2 + 1, bar3 - bar2 - 1 );
	PlayRows r;
	r.playCount = playCount;
	int first = 0;
	Item items[kMaxKindRows], oitems[kMaxOrderRows];
	int nItems = 0, nOrders = 0;
	if( !parseItems( text, items, kMaxKindRows, nItems ))
		return false;
	for( int i = 0; i < nItems; i++ )
	{
		if( items[i].opt >= playCount || items[i].cnt < 1 || items[i].cnt > kZombieKinds || RowOfPlay( r, items[i].opt ) >= 0 )
			return false;	// a play holds one row
		r.row[r.n] = { items[i].opt, items[i].cnt, first };
		first += items[i].cnt;
		r.n++;
	}
	if( bar3 != std::string::npos )
	{
		if( r.n < 1 || !parseItems( ctx.substr( bar3 + 1 ), oitems, kMaxOrderRows, nOrders ) || nOrders < 1 )
			return false;
		for( int i = 0; i < nOrders; i++ )
		{
			if( oitems[i].opt >= playCount || oitems[i].cnt < 1 || oitems[i].cnt > kGunGameOrders || RowOfPlay( r, oitems[i].opt ) < 0 || OrderRowOfPlay( r, oitems[i].opt ) >= 0 )
				return false;	// an order row belongs to a play that has a kind row, and a play holds one
			r.order[r.orderN] = { oitems[i].opt, oitems[i].cnt, first };
			first += oitems[i].cnt;
			r.orderN++;
		}
	}
	if( r.n > 0 && playCount + first != optionCount )
		return false;	// the rows must account for every option after the plays
	currentPlayName = name;
	rows = r;
	return true;
}

int RowOfPlay( const PlayRows &rows, int playPick )
{
	if( playPick < 0 )
		return -1;
	for( int i = 0; i < rows.n; i++ )
		if( rows.row[i].playOption == playPick )
			return i;
	return -1;
}

int RowOfKind( const PlayRows &rows, int kindPos )
{
	if( kindPos < 0 )
		return -1;
	for( int i = 0; i < rows.n; i++ )
		if( kindPos >= rows.row[i].firstKind && kindPos < rows.row[i].firstKind + rows.row[i].kindCount )
			return i;
	return -1;
}

bool PlayVoterDone( int playPick, int kindPos, const PlayRows &rows )
{
	if( playPick < 0 )
		return false;
	const int r = RowOfPlay( rows, playPick );
	return r < 0 || RowOfKind( rows, kindPos ) == r;
}

KindTally TallyKindRow( const PlayRow &row, const int *playVotes, const int *kindPos, int voters, int noPickKind, float roll )
{
	KindTally t = { false, 0, KindWhy::None, { 0, 0, 0, 0 } };
	if( !playVotes || row.kindCount < 1 || row.kindCount > kZombieKinds )
		return t;
	if( noPickKind < 0 || noPickKind >= row.kindCount )
		noPickKind = row.kindCount - 1;
	int n = 0;
	for( int i = 0; i < voters; i++ )
	{
		if( playVotes[i] != row.playOption )
			continue;
		n++;
		const int k = kindPos ? kindPos[i] - row.firstKind : -1;
		t.counts[kindPos && kindPos[i] >= row.firstKind && k < row.kindCount ? k : noPickKind]++;
	}
	if( !n )
		return t;
	int best = 0;
	for( int k = 0; k < row.kindCount; k++ )
		if( t.counts[k] > best )
			best = t.counts[k];
	int tied[kZombieKinds], nt = 0;
	for( int k = 0; k < row.kindCount; k++ )
		if( t.counts[k] == best )
			tied[nt++] = k;
	if( roll < 0.0f ) roll = 0.0f;
	if( roll >= 1.0f ) roll = 0.999999f;
	int pick = (int)( roll * nt );
	if( pick >= nt ) pick = nt - 1;
	t.voted = true;
	t.kind = tied[nt == 1 ? 0 : pick];
	t.why = nt == 1 ? KindWhy::Votes : KindWhy::TieRandom;
	return t;
}

const char *KindWhyName( KindWhy w )
{
	switch( w )
	{
	case KindWhy::Votes: return "votes";
	case KindWhy::TieRandom: return "tie-random";
	case KindWhy::None: return "none";
	}
	return "";
}

int TotalKinds( const PlayRows &rows )
{
	int t = 0;
	for( int i = 0; i < rows.n; i++ )
		t += rows.row[i].kindCount;
	return t;
}

int OrderRowOfPlay( const PlayRows &rows, int playPick )
{
	if( playPick < 0 )
		return -1;
	for( int i = 0; i < rows.orderN; i++ )
		if( rows.order[i].playOption == playPick )
			return i;
	return -1;
}

int OrderRowOfPos( const PlayRows &rows, int pos )
{
	if( pos < 0 )
		return -1;
	for( int i = 0; i < rows.orderN; i++ )
		if( pos >= rows.order[i].firstKind && pos < rows.order[i].firstKind + rows.order[i].kindCount )
			return i;
	return -1;
}

bool OrderRowShown( tf_create_server::GamePlay g, int kindInRow )
{
	return tf_create_server::DeathmatchTypeRowShown( g ) && ( kindInRow == (int)tf_deathmatch_type::DeathmatchType::GunGame || kindInRow == (int)tf_deathmatch_type::DeathmatchType::Random );
}

unsigned char PackPlayVote( int playPick, int kindInRow, int orderPick )
{
	const int p = ( playPick < 0 || playPick > 7 ) ? 0 : playPick;
	const int k = ( kindInRow < 0 || kindInRow > 7 ) ? 0 : kindInRow;
	const int o = ( orderPick < 0 || orderPick > 3 ) ? 0 : orderPick;
	return (unsigned char)( p | ( k << 3 ) | ( o << 6 ));
}

void UnpackPlayVote( unsigned char v, int &playPick, int &kindInRow, int &orderPick )
{
	playPick = v & 0x07;
	kindInRow = ( v >> 3 ) & 0x07;
	orderPick = ( v >> 6 ) & 0x03;
}

int KindInRowOf( const PlayRows &rows, int playPick, int kindPos )
{
	const int r = RowOfPlay( rows, playPick );
	if( r < 0 || RowOfKind( rows, kindPos ) != r )
		return -1;
	return kindPos - rows.row[r].firstKind;
}

bool PlayVoterDone( int playPick, int kindPos, int orderPick, const PlayRows &rows )
{
	if( !PlayVoterDone( playPick, kindPos, rows ))
		return false;
	const int o = OrderRowOfPlay( rows, playPick );
	if( o < 0 )
		return true;
	const int k = KindInRowOf( rows, playPick, kindPos );
	if( k != (int)tf_deathmatch_type::DeathmatchType::GunGame && k != (int)tf_deathmatch_type::DeathmatchType::Random )
		return true;	// a Default kind needs no order
	return OrderRowOfPos( rows, orderPick ) == o;
}

OrderTally TallyOrderRow( const PlayRows &rows, int orderRow, const int *playVotes, const int *kindPos, const int *orderPicks, int voters, float roll )
{
	OrderTally t = { false, tf_gungame_order::kDefaultOrder, KindWhy::None, { 0, 0 } };
	if( !playVotes || orderRow < 0 || orderRow >= rows.orderN )
		return t;
	const PlayRow &o = rows.order[orderRow];
	int n = 0;
	for( int i = 0; i < voters; i++ )
	{
		if( playVotes[i] != o.playOption )
			continue;
		const int k = kindPos ? KindInRowOf( rows, playVotes[i], kindPos[i] ) : -1;
		if( k == (int)tf_deathmatch_type::DeathmatchType::Default )
			continue;	// a Default voter has no say in the order
		n++;
		const int pos = orderPicks ? orderPicks[i] - o.firstKind : -1;
		t.counts[orderPicks && orderPicks[i] >= o.firstKind && pos < o.kindCount && pos < kGunGameOrders ? pos : (int)tf_gungame_order::Order::Random]++;
	}
	if( !n )
		return t;
	int best = 0;
	for( int k = 0; k < kGunGameOrders; k++ )
		if( t.counts[k] > best )
			best = t.counts[k];
	int tied[kGunGameOrders], nt = 0;
	for( int k = 0; k < kGunGameOrders; k++ )
		if( t.counts[k] == best )
			tied[nt++] = k;
	if( roll < 0.0f ) roll = 0.0f;
	if( roll >= 1.0f ) roll = 0.999999f;
	int pick = (int)( roll * nt );
	if( pick >= nt ) pick = nt - 1;
	t.voted = true;
	t.order = (tf_gungame_order::Order)tied[nt == 1 ? 0 : pick];
	t.why = nt == 1 ? KindWhy::Votes : KindWhy::TieRandom;
	return t;
}

std::string PlayKindOrderLabel( tf_create_server::GamePlay g, int kind, int order )
{
	if( order < 0 || order >= kGunGameOrders || !OrderRowShown( g, kind ))
		return PlayKindLabel( g, kind );
	const tf_gungame_order::Order o = (tf_gungame_order::Order)order;
	if( kind == (int)tf_deathmatch_type::DeathmatchType::GunGame )
		return std::string( tf_create_server::GamePlayName( g )) + " (Gun game, " + tf_gungame_order::Label( o ) + ")";
	return std::string( tf_create_server::GamePlayName( g )) + " (Random, " + tf_gungame_order::Label( o ) + " order)";	// the order applies only if Random draws Gun game
}

const char *PlayKindName( tf_create_server::GamePlay g, int kind )
{
	if( kind < 0 || kind >= KindCountFor( g ))
		return "";
	if( g == tf_create_server::GamePlay::Zombie )
		return tf_zombie_type::Label( (tf_zombie_type::ZombieType)kind );
	return tf_deathmatch_type::Label( (tf_deathmatch_type::DeathmatchType)kind );
}

std::string PlayKindLabel( tf_create_server::GamePlay g, int kind )
{
	if( kind < 0 || kind >= KindCountFor( g ))
		return "";
	char buf[48];
	if( g == tf_create_server::GamePlay::Zombie )
		tf_zombie_type::DisplayLabel( (tf_zombie_type::ZombieType)kind, buf, (int)sizeof( buf ));
	else
		tf_deathmatch_type::DisplayLabel( tf_create_server::GamePlayName( g ), (tf_deathmatch_type::DeathmatchType)kind, buf, (int)sizeof( buf ));
	return buf;
}

std::string PlayLabel( tf_create_server::GamePlay g, bool typeVoted, tf_zombie_type::ZombieType t )
{
	if( g == tf_create_server::GamePlay::Zombie && typeVoted && t < tf_zombie_type::ZombieType::Count )
	{
		char buf[48];
		tf_zombie_type::DisplayLabel( t, buf, (int)sizeof( buf ));
		return buf;
	}
	return tf_create_server::GamePlayName( g );
}

std::string WithPlayLabel( const std::string &ctx, const std::string &label )
{
	return label.empty() ? ctx : ctx + "~" + label;
}

std::string SplitPlayLabel( const std::string &ctx, std::string &label )
{
	label.clear();
	const size_t tilde = ctx.rfind( '~' );
	if( tilde == std::string::npos )
		return ctx;
	const std::string l = ctx.substr( tilde + 1 );
	for( tf_create_server::GamePlay g : { tf_create_server::GamePlay::Zombie, tf_create_server::GamePlay::TeamDeathmatch, tf_create_server::GamePlay::FreeForAll } )
		for( int k = 0; k < KindCountFor( g ); k++ )
		{
			if( l == PlayKindLabel( g, k ))
			{
				label = l;
				return ctx.substr( 0, tilde );
			}
			for( int o = 0; o < kGunGameOrders; o++ )	// P15dc.2: "Team Deathmatch (Gun game, Sequential)", "Free For All (Random, Sequential order)"
				if( l == PlayKindOrderLabel( g, k, o ) && l != PlayKindLabel( g, k ))
				{
					label = l;
					return ctx.substr( 0, tilde );
				}
		}
	return ctx;	// a map name with a '~' and no known label stays whole
}

unsigned char PackWeatherVote( int timePick, int kindPick )
{
	const int t = ( timePick < 0 || timePick > 15 ) ? 0 : timePick;
	const int k = ( kindPick < 0 || kindPick > 15 ) ? 0 : kindPick;
	return (unsigned char)( t | ( k << 4 ));
}

void UnpackWeatherVote( unsigned char v, int &timePick, int &kindPick )
{
	timePick = v & 0x0f;
	kindPick = ( v >> 4 ) & 0x0f;
}

std::string WeatherContext( const std::string &map, int timeCount )
{
	return map + "|" + std::to_string( timeCount );
}

bool ParseWeatherContext( const std::string &ctx, std::string &map, int &timeCount )
{
	map.clear();
	timeCount = 0;
	const size_t bar = ctx.find( '|' );
	if( bar == std::string::npos || bar + 1 >= ctx.size() || ctx.size() - bar - 1 > 2 )
		return false;
	for( size_t i = bar + 1; i < ctx.size(); i++ )
		if( ctx[i] < '0' || ctx[i] > '9' )
			return false;
	const int n = atoi( ctx.c_str() + bar + 1 );
	if( n > kMaxWeatherTimes )
		return false;
	map = ctx.substr( 0, bar );
	timeCount = n;
	return true;
}

std::string WeatherShowContext( const std::string &map, const std::string &timeLabel, const std::string &kindLabel )
{
	return map + "|" + timeLabel + "|" + kindLabel;
}

bool ParseWeatherShowContext( const std::string &ctx, std::string &map, std::string &timeLabel, std::string &kindLabel )
{
	map.clear();
	timeLabel.clear();
	kindLabel.clear();
	const size_t a = ctx.find( '|' );
	const size_t b = a == std::string::npos ? std::string::npos : ctx.find( '|', a + 1 );
	if( b == std::string::npos || ctx.find( '|', b + 1 ) != std::string::npos )
		return false;
	map = ctx.substr( 0, a );
	timeLabel = ctx.substr( a + 1, b - a - 1 );
	kindLabel = ctx.substr( b + 1 );
	return true;
}

const char *WeatherWhyName( WeatherWhy w )
{
	switch( w )
	{
	case WeatherWhy::Votes: return "votes";
	case WeatherWhy::TieRandom: return "tie-random";
	case WeatherWhy::NoneRandom: return "none-random";
	case WeatherWhy::RandomTile: return "random-tile";
	}
	return "";
}

namespace
{
// one row (HostTime::Random and HostKind::Random are both 0): the winning value, voted = a real choice won
template<typename T>
T TallyRow( const std::vector<T> &opts, const int *votes, int voters, float roll, bool &voted, WeatherWhy &why )
{
	voted = false;
	why = WeatherWhy::NoneRandom;
	const T random = (T)0;
	if( opts.empty())
		return random;
	const TallyResult r = Tally( votes, voters, (int)opts.size(), -1, roll );
	if( r.winner < 0 || r.why == TallyWhy::NoneRandom )
		return random;	// nobody voted: the P15ck.2 rules decide
	const T w = opts[r.winner];
	if( w == random )
	{
		why = WeatherWhy::RandomTile;
		return random;
	}
	voted = true;
	why = r.why == TallyWhy::Votes ? WeatherWhy::Votes : WeatherWhy::TieRandom;
	return w;
}
}

WeatherTally TallyWeather( const WeatherChoices &c, const int *timeVotes, const int *kindVotes, int voters, float rollTime, float rollKind )
{
	WeatherTally t;
	t.time = TallyRow( c.times, timeVotes, voters, rollTime, t.timeVoted, t.whyTime );
	t.kind = TallyRow( c.kinds, kindVotes, voters, rollKind, t.kindVoted, t.whyKind );
	return t;
}

std::string TeamContext( const std::string &map, tf_create_server::GamePlay play )
{
	return map + "|" + tf_create_server::GamePlayName( play );
}

bool ParseTeamContext( const std::string &ctx, std::string &map, std::string &playName )
{
	map.clear();
	playName.clear();
	const size_t bar = ctx.find( '|' );
	if( bar == std::string::npos || ctx.find( '|', bar + 1 ) != std::string::npos )
		return false;
	map = ctx.substr( 0, bar );
	playName = ctx.substr( bar + 1 );
	return true;
}

std::string WithYourTeam( const std::string &ctx, const char *teamLabel )
{
	if( !teamLabel || !teamLabel[0] )
		return ctx;
	return ctx + "^" + teamLabel;
}

std::string SplitYourTeam( const std::string &ctx, std::string &teamLabel )
{
	teamLabel.clear();
	const size_t caret = ctx.rfind( '^' );
	if( caret == std::string::npos )
		return ctx;
	const std::string label = ctx.substr( caret + 1 );
	if( !tf_team_vote::IsTeamLabel( label ))
		return ctx;	// a map name with a '^' and no team suffix stays whole
	teamLabel = label;
	return ctx.substr( 0, caret );
}

int Encode( Stage s, float secondsLeft, int myVote, int winner, const int *counts, int n, const std::string *context, const std::vector<std::string> *options, unsigned char *out, int cap )
{
	if( !out || n < 0 || !KnownStage( (int)s ) || n > MaxOptionsFor( s ))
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
	if( !KnownStage( st ))
		return false;
	const int n = in[4];
	if( n > MaxOptionsFor( (Stage)st ) || len < 5 + n )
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
	int v[5 + kMaxStageOptions];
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
		if( end == p || ( *end && *end != ' ' ) || n >= 5 + kMaxStageOptions )
			return false;
		v[n++] = (int)x;
		p = end;
	}
	if( n < 5 || !KnownStage( v[1] ) || v[2] < 0 || n - 5 > MaxOptionsFor( (Stage)v[1] ))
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
