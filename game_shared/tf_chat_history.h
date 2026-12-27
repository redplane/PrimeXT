/*
tf_chat_history.h - Tactical Force P15co.1: the chat lines the client keeps for this map (a ring of 100) and the floating view of the newest six
Pure (no engine calls). P15co.2 adds the open-box view, the filter and the scroll; P15co.3 the mute filter of Floating.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_chat.h"
#include <deque>

namespace tf_chat_history
{
struct Entry
{
	tf_chat::Line line;
	char clock[6];		// "HH:MM" of the local wall clock when the line arrived
	float at;		// client time when it arrived
	int seq;		// 1, 2, 3 ... since the last Clear
};

class History
{
public:
	static constexpr int kCapacity = 100;
	void Add( const tf_chat::Line &l, const char *clock, float at );
	void Clear();
	int Count() const { return (int)m_lines.size(); }
	const Entry &At( int i ) const { return m_lines[i]; }	// 0 = the oldest kept
	// the lines to float now: at most min( cap, kFloatLines ), none older than kFloatSeconds, oldest first (the newest is the last)
	int Floating( float now, const Entry **out, int cap ) const;
private:
	std::deque<Entry> m_lines;
	int m_next = 1;
};
}
