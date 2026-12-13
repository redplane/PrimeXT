/*
tf_vip_rules.cpp - Tactical Force P15ba: the pure rules of VIP assassination (see tf_vip_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_vip_rules.h"

namespace tf_vip_rules
{
int PickVip( int candidates, unsigned seed )
{
	return candidates <= 0 ? -1 : (int)( seed % (unsigned)candidates );
}

tf_round_rules::VipState StateOf( bool hasVip, bool escaped, bool connected, bool sameUser, bool onSpecialForce, bool alive, GoneWhy &why )
{
	why = GoneWhy::None;
	if( escaped )
		return tf_round_rules::VipState::Escaped;
	if( !hasVip )
		return tf_round_rules::VipState::None;
	if( !connected || !sameUser )
		why = GoneWhy::Disconnected;
	else if( !onSpecialForce )
		why = GoneWhy::TeamChange;
	else if( !alive )
		why = GoneWhy::Killed;
	return why == GoneWhy::None ? tf_round_rules::VipState::Alive : tf_round_rules::VipState::Dead;
}

const char *GoneWhyName( GoneWhy w )
{
	switch( w )
	{
	case GoneWhy::Killed: return "killed";
	case GoneWhy::Disconnected: return "disconnected";
	case GoneWhy::TeamChange: return "team-change";
	default: return "";
	}
}

bool IsVipMapName( const char *map )
{
	if( !map || !map[0] )
		return false;
	const char *base = map;
	for( const char *p = map; *p; p++ )
		if( *p == '/' || *p == '\\' )
			base = p + 1;
	const char *prefix = "as_";
	for( ; *prefix; base++, prefix++ )
	{
		char c = *base;
		if( c >= 'A' && c <= 'Z' )
			c = (char)( c - 'A' + 'a' );
		if( c != *prefix )
			return false;
	}
	return true;
}
}
