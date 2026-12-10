/*
tf_next_map.cpp - Tactical Force P15ax.3: see tf_next_map.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_next_map.h"

namespace tf_next_map
{
std::string BaseName( const char *map )
{
	if( !map )
		return std::string();
	std::string s = map;
	const size_t slash = s.find_last_of( "/\\" );
	if( slash != std::string::npos )
		s = s.substr( slash + 1 );
	if( s.size() >= 4 )
	{
		const std::string tail = s.substr( s.size() - 4 );
		if(( tail[0] == '.' ) && ( tail[1] == 'b' || tail[1] == 'B' ) && ( tail[2] == 's' || tail[2] == 'S' ) && ( tail[3] == 'p' || tail[3] == 'P' ))
			s.resize( s.size() - 4 );
	}
	for( char &c : s )
		if( c >= 'A' && c <= 'Z' )
			c = (char)( c - 'A' + 'a' );
	return s;
}

std::string Kind( const char *map )
{
	const std::string b = BaseName( map );
	const size_t us = b.find( '_' );
	if( us == std::string::npos || us == 0 )
		return std::string();
	return b.substr( 0, us + 1 );
}

Pick Choose( const std::vector<std::string> &installed, const char *current, ValidFn valid, void *user, unsigned seed )
{
	Pick p;
	p.candidates = 0;
	p.skipped = 0;
	p.sameMap = false;
	const std::string cur = BaseName( current );
	const std::string kind = Kind( current );
	std::vector<std::string> ok;
	for( const std::string &m : installed )
	{
		const std::string base = BaseName( m.c_str());
		if( base.empty() || base == cur || Kind( base.c_str()) != kind )
			continue;
		if( valid && !valid( base.c_str(), user ))
		{
			p.skipped++;
			continue;
		}
		ok.push_back( base );
	}
	p.candidates = (int)ok.size();
	if( ok.empty())
	{
		p.next = cur;
		p.sameMap = true;
		return p;
	}
	p.next = ok[seed % ok.size()];
	return p;
}
}
