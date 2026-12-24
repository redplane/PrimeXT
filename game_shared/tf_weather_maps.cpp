/*
tf_weather_maps.cpp - Tactical Force P15ck.2: the per-map weather data file (see tf_weather_maps.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_weather_maps.h"
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

namespace tf_weather_maps
{
namespace
{
std::string Lower( const char *s )
{
	std::string r( s ? s : "" );
	for( char &c : r )
		if( c >= 'A' && c <= 'Z' )
			c = (char)( c - 'A' + 'a' );
	return r;
}

bool Matches( const std::string &pattern, const std::string &name )
{
	if( pattern.empty() )
		return false;
	if( pattern.back() == '*' )
		return name.compare( 0, pattern.size() - 1, pattern, 0, pattern.size() - 1 ) == 0 && name.size() >= pattern.size() - 1;
	return pattern == name;
}
}

bool Parse( const char *json, size_t len, File &out, std::string &error )
{
	out.rows.clear();
	error.clear();
	if( !json || !len )
	{
		error = "empty";
		return false;
	}
	rapidjson::Document d;
	d.Parse( json, len );
	if( d.HasParseError() )
	{
		error = std::string( rapidjson::GetParseError_En( d.GetParseError() )) + " at " + std::to_string( d.GetErrorOffset() );
		return false;
	}
	if( !d.IsObject() )
	{
		error = "not an object";
		return false;
	}
	if( !d.HasMember( "version" ) || !d["version"].IsInt() || d["version"].GetInt() != kVersion )
	{
		error = "version is not 1";
		return false;
	}
	if( !d.HasMember( "maps" ) || !d["maps"].IsArray() )
	{
		error = "maps is not an array";
		return false;
	}
	File f;
	for( const auto &r : d["maps"].GetArray() )
	{
		if( !r.IsObject() || !r.HasMember( "match" ) || !r["match"].IsArray() || r["match"].Empty() )
		{
			error = "a row has no match array";
			return false;
		}
		Row row;
		for( const auto &m : r["match"].GetArray() )
		{
			if( !m.IsString() )
			{
				error = "a match item is not a string";
				return false;
			}
			row.match.push_back( Lower( m.GetString() ));
		}
		if( r.HasMember( "ban" ) && r["ban"].IsArray() )
			for( const auto &b : r["ban"].GetArray() )
			{
				if( !b.IsString() )
					continue;
				const std::string w = Lower( b.GetString() );
				if( w == "rain" ) { row.bans.rain = true; row.bans.storm = true; }
				else if( w == "snow" ) row.bans.snow = true;
				else if( w == "fog" ) row.bans.fog = true;
				else if( w == "storm" ) row.bans.storm = true;
			}
		if( r.HasMember( "urban" ) && r["urban"].IsBool() )
			row.bans.urban = r["urban"].GetBool();
		f.rows.push_back( row );
	}
	out = f;
	return true;
}

tf_weather_choice::Bans Lookup( const File &f, const char *mapBaseName )
{
	tf_weather_choice::Bans b;
	const std::string name = Lower( mapBaseName );
	if( name.empty() )
		return b;
	for( const Row &row : f.rows )
	{
		bool hit = false;
		for( const std::string &m : row.match )
			if( Matches( m, name ))
			{
				hit = true;
				break;
			}
		if( !hit )
			continue;
		b.rain = b.rain || row.bans.rain;
		b.snow = b.snow || row.bans.snow;
		b.fog = b.fog || row.bans.fog;
		b.storm = b.storm || row.bans.storm;
		b.urban = b.urban || row.bans.urban;
	}
	return b;
}
}
