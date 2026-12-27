/*
tf_chat_history.cpp - Tactical Force P15co.1: see tf_chat_history.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_chat_history.h"
#include <string.h>

namespace tf_chat_history
{
void History::Add( const tf_chat::Line &l, const char *clock, float at )
{
	Entry e;
	e.line = l;
	memset( e.clock, 0, sizeof( e.clock ));
	if( clock )
		strncpy( e.clock, clock, sizeof( e.clock ) - 1 );
	e.at = at;
	e.seq = m_next++;
	m_lines.push_back( e );
	while( (int)m_lines.size() > kCapacity )
		m_lines.pop_front();
}

void History::Clear()
{
	m_lines.clear();
	m_next = 1;
}

int History::Floating( float now, const Entry **out, int cap ) const
{
	if( !out || cap <= 0 )
		return 0;
	const int limit = cap < tf_chat::kFloatLines ? cap : tf_chat::kFloatLines;
	int first = Count();	// walk back from the newest while the lines are young
	int n = 0;
	while( first > 0 && n < limit && now - m_lines[first - 1].at < tf_chat::kFloatSeconds )
	{
		first--;
		n++;
	}
	for( int i = 0; i < n; i++ )
		out[i] = &m_lines[first + i];
	return n;
}
}
