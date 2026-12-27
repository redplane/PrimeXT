/*
tf_chat_history.h - Tactical Force P15co.1: the chat lines the client keeps for this map (a ring of 100) and the floating view of the newest six
Pure (no engine calls). P15co.2 adds the open-box view (the filter All / Team only), the scroll state and the word wrap; P15co.3 the mute filter.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_chat.h"
#include "tf_chat_mute.h"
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
	// P15co.3: the same without the lines of a muted sender (and the notes about a muted player): they do not float and do not count towards the six
	int Floating( float now, const tf_chat_mute::MuteSet &m, const Entry **out, int cap ) const;
private:
	std::deque<Entry> m_lines;
	int m_next = 1;
};

// P15co.2: the history filter of the open box. Team only shows the (TEAM) lines the player was sent (his own team lines carry the flag too); a note and an Everyone line are hidden.
// Free For All, the classic mode and a spectator are sent no team line, so Team only is an empty list there (not an error).
enum class Filter : unsigned char { All = 0, TeamOnly = 1 };
bool Shows( const Entry &e, Filter f );
// P15co.3: a muted sender's lines and the notes about a muted player (the note's chat id is its subject; a note about nobody has id 0 and is never hidden) are hidden for the muter
bool Muted( const Entry &e, const tf_chat_mute::MuteSet &m );
bool Shows( const Entry &e, Filter f, const tf_chat_mute::MuteSet &m );
// the entries the filter shows, oldest first (out[0] is the oldest); at most cap; returns how many
int View( const History &h, Filter f, const Entry **out, int cap );
int View( const History &h, Filter f, const tf_chat_mute::MuteSet &m, const Entry **out, int cap );

// the scroll state of the open box: offset = rows scrolled up from the bottom (0 = at the bottom, the newest row visible)
struct ScrollView
{
	int offset = 0;
	int total = 0;		// wrapped rows in the view
	int visible = 0;	// rows that fit the list
	static constexpr int kWheelRows = 3;
	void Open() { offset = 0; }	// the box opens (or the filter changes) on the newest line
	void Added( int rows );		// rows were appended at the bottom: at the bottom the view follows, scrolled up the same lines stay in place
	void Wheel( int notches );	// positive = up (older), negative = down; 3 rows per notch
	void SetOffset( int rows );	// the scroll bar
	void SetTotals( int totalRows, int visibleRows );	// clamps the offset into 0 .. max( 0, total - visible )
	bool AtBottom() const { return offset == 0; }
	int MaxOffset() const { return total > visible ? total - visible : 0; }
	// the scroll bar thumb in a track of trackH pixels: top y (0 = the top of the track) and height, the thumb at the bottom of the track when at the bottom of the list; false = nothing to scroll
	bool Thumb( int trackH, int minThumbH, int &y, int &h ) const;
	void DragTo( int thumbTopY, int trackH, int minThumbH );	// the thumb dragged so its top is at thumbTopY: sets the offset
};

// the width of the text column of the list: the list minus the time column, the scroll bar and the paddings (the time column is never part of the text width)
int TextColumnWidth( int listWidth, int timeColumnWidth, int scrollBarWidth, int padding );

// the rows of a text wrapped to width pixels at word boundaries: breaks[i] is the end (exclusive offset) of row i, row i starts where row i - 1 ended (row 0 at 0); a space that ends a row stays
// in that row (draw trims it). A word wider than the width breaks at the edge (at least one character per row). widthOf( s, n, ctx ) measures the n characters at s.
// Returns the row count (at most cap; an empty text is 1 row with break 0).
int WrapRows( int ( *widthOf )( const char *, int, void * ), void *ctx, const char *text, int width, int *breaks, int cap );
}
