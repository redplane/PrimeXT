/*
tf_create_server.cpp - Tactical Force P15ax.4: see tf_create_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_create_server.h"
#include "tf_game_mode.h"
#include "weapons/tf_map_loadout.h"
#include <stdlib.h>
#include <string.h>

namespace tf_create_server
{
const char *ModeName( Mode m )
{
	switch( m )
	{
	case Mode::Default: return "Default";
	case Mode::TeamDeathmatch: return "Team Deathmatch";
	case Mode::FreeForAll: return "Free for all";
	}
	return "";
}

const char *ModeSetting( Mode m )
{
	switch( m )
	{
	case Mode::TeamDeathmatch: return "tdm";
	case Mode::FreeForAll: return "ffa";
	default: return "";
	}
}

bool ModeFromSaved( const char *saved, Mode &out )
{
	out = Mode::Default;
	if( !saved )
		return false;
	for( Mode m : { Mode::Default, Mode::TeamDeathmatch, Mode::FreeForAll } )
		if( !strcmp( saved, ModeName( m )))
		{
			out = m;
			return true;
		}
	return false;
}

DefaultPlay DefaultPlayFor( const char *map )
{
	if( !map || !map[0] )
		return DefaultPlay::Deathmatch;
	tf_game_mode::Missing missing = tf_game_mode::Missing::None;
	const tf_game_mode::Mode m = tf_game_mode::FromMapName( map, missing );
	if( m == tf_game_mode::Mode::BombDefuse )
		return DefaultPlay::BombDefuse;
	if( m == tf_game_mode::Mode::Elimination )
		return tf_map_loadout::RuleForMap( map ) == tf_map_loadout::MapRule::MeleeOnly ? DefaultPlay::MeleeTeamRounds : DefaultPlay::TeamRounds;
	if( m == tf_game_mode::Mode::VipAssassination )
		return DefaultPlay::VipRounds;	// P15ba.1
	return DefaultPlay::Deathmatch;
}

const char *DefaultPlayLabel( DefaultPlay p )
{
	switch( p )
	{
	case DefaultPlay::BombDefuse: return "bomb defuse";
	case DefaultPlay::Deathmatch: return "deathmatch";
	case DefaultPlay::MeleeTeamRounds: return "team rounds, melee only";
	case DefaultPlay::TeamRounds: return "team rounds";
	case DefaultPlay::VipRounds: return "VIP assassination";
	}
	return "";
}

int MapEntry( const char *map, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	const std::string s = std::string( map ? map : "" ) + ": " + DefaultPlayLabel( DefaultPlayFor( map ));
	if( (int)s.size() >= size )
	{
		out[0] = '\0';
		return 0;
	}
	memcpy( out, s.c_str(), s.size() + 1 );
	return (int)s.size();
}

bool RoundsActive( Mode m, const char *map )
{
	return m == Mode::Default && DefaultPlayFor( map ) != DefaultPlay::Deathmatch;
}

namespace
{
bool WholeNumber( const char *text, int &out )
{
	if( !text || !text[0] )
		return false;
	char *end = nullptr;
	const long v = strtol( text, &end, 10 );
	if( end == text || *end != '\0' )
		return false;
	out = (int)v;
	return true;
}
}

int TargetFromSaved( const char *saved )
{
	int v;
	if( WholeNumber( saved, v ))
		for( int t : kTargets )
			if( t == v )
				return v;
	return kDefaultTarget;
}

int PlayersFromSaved( const char *saved )
{
	int v;
	if( WholeNumber( saved, v ))
		for( int p : kPlayers )
			if( p == v )
				return v;
	return kDefaultPlayers;
}

namespace
{
std::string Trim( const std::string &s )
{
	size_t a = 0, b = s.size();
	while( a < b && s[a] == ' ' ) a++;
	while( b > a && s[b - 1] == ' ' ) b--;
	return s.substr( a, b - a );
}
}

std::string RoomName( const char *typed )
{
	std::string s;
	for( const char *p = typed ? typed : ""; *p; p++ )
	{
		const unsigned char c = (unsigned char)*p;
		if( c < 0x20 || c == 0x7f )
			continue;
		s += ( c == '\\' || c == '"' ) ? ' ' : (char)c;
	}
	s = Trim( s );
	if( (int)s.size() > kNameMaxBytes )
	{
		size_t cut = kNameMaxBytes;
		while( cut > 0 && ( (unsigned char)s[cut] & 0xC0 ) == 0x80 )
			cut--;	// do not cut a UTF-8 character in two
		s = Trim( s.substr( 0, cut ));
	}
	return s.empty() ? std::string( kDefaultRoomName ) : s;
}

PasswordCheck CheckPassword( const char *typed )
{
	if( !typed )
		return PasswordCheck::Ok;
	int n = 0;
	for( const char *p = typed; *p; p++, n++ )
	{
		const unsigned char c = (unsigned char)*p;
		if( c < '!' || c > '~' || c == '\\' || c == '"' || c == ';' )
			return PasswordCheck::BadChar;
	}
	return n > kPasswordMaxChars ? PasswordCheck::TooLong : PasswordCheck::Ok;
}

StartCheck Plan( const Form &f, bool mapInstalled, StartPlan &out )
{
	if( f.map.empty() || !mapInstalled )
		return StartCheck::NoMap;
	if( CheckPassword( f.password.c_str()) != PasswordCheck::Ok )
		return StartCheck::BadPassword;
	out.hostname = RoomName( f.room.c_str());
	out.password = f.password;
	out.modeSetting = ModeSetting( f.mode );
	out.map = f.map;
	out.target = TargetFromSaved( std::to_string( f.target ).c_str());
	out.players = PlayersFromSaved( std::to_string( f.players ).c_str());
	return StartCheck::Ok;
}
}
