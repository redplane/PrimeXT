/*
tf_chat_bridge.cpp - Tactical Force P15co.1: see tf_chat_bridge.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_chat_bridge.h"
#include <stdio.h>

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
}
