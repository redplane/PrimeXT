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
	static const tf_chat_mute::MuteSet none;
	return Floating( now, none, out, cap );
}

int History::Floating( float now, const tf_chat_mute::MuteSet &m, const Entry **out, int cap ) const
{
	if( !out || cap <= 0 )
		return 0;
	const int limit = cap < tf_chat::kFloatLines ? cap : tf_chat::kFloatLines;
	const Entry *found[tf_chat::kFloatLines];
	int n = 0;
	// walk back from the newest while the lines are young; a muted line is skipped (it neither floats nor takes one of the six places)
	for( int i = Count() - 1; i >= 0 && n < limit && now - m_lines[i].at < tf_chat::kFloatSeconds; i-- )
		if( !Muted( m_lines[i], m ))
			found[n++] = &m_lines[i];
	for( int i = 0; i < n; i++ )
		out[i] = found[n - 1 - i];
	return n;
}

bool Shows( const Entry &e, Filter f )
{
	if( f == Filter::All )
		return true;
	return e.line.kind == tf_chat::LineKind::Player && e.line.team;
}

bool Muted( const Entry &e, const tf_chat_mute::MuteSet &m )
{
	return m.Has( e.line.chatId );
}

bool Shows( const Entry &e, Filter f, const tf_chat_mute::MuteSet &m )
{
	return Shows( e, f ) && !Muted( e, m );
}

int View( const History &h, Filter f, const Entry **out, int cap )
{
	static const tf_chat_mute::MuteSet none;
	return View( h, f, none, out, cap );
}

int View( const History &h, Filter f, const tf_chat_mute::MuteSet &m, const Entry **out, int cap )
{
	if( !out || cap <= 0 )
		return 0;
	int n = 0;
	for( int i = 0; i < h.Count() && n < cap; i++ )
		if( Shows( h.At( i ), f, m ))
			out[n++] = &h.At( i );
	return n;
}

void ScrollView::SetTotals( int totalRows, int visibleRows )
{
	total = totalRows < 0 ? 0 : totalRows;
	visible = visibleRows < 0 ? 0 : visibleRows;
	if( offset > MaxOffset())
		offset = MaxOffset();
	if( offset < 0 )
		offset = 0;
}

void ScrollView::Added( int rows )
{
	if( rows <= 0 )
		return;
	if( offset > 0 )
		offset += rows;	// scrolled up: the same lines stay where they are
	total += rows;
	if( offset > MaxOffset())
		offset = MaxOffset();
}

void ScrollView::Wheel( int notches )
{
	SetOffset( offset + notches * kWheelRows );
}

void ScrollView::SetOffset( int rows )
{
	offset = rows < 0 ? 0 : ( rows > MaxOffset() ? MaxOffset() : rows );
}

bool ScrollView::Thumb( int trackH, int minThumbH, int &y, int &h ) const
{
	if( MaxOffset() <= 0 || trackH <= 0 || total <= 0 )
		return false;
	h = trackH * visible / total;
	if( h < minThumbH )
		h = minThumbH;
	if( h > trackH )
		h = trackH;
	const int travel = trackH - h;
	y = (int)( (long long)travel * ( MaxOffset() - offset ) / MaxOffset());
	return true;
}

void ScrollView::DragTo( int thumbTopY, int trackH, int minThumbH )
{
	int y, h;
	if( !Thumb( trackH, minThumbH, y, h ))
		return;
	const int travel = trackH - h;
	if( travel <= 0 )
		return;
	const int top = thumbTopY < 0 ? 0 : ( thumbTopY > travel ? travel : thumbTopY );
	SetOffset( MaxOffset() - (int)( ( (long long)top * MaxOffset() + travel / 2 ) / travel ));
}

int TextColumnWidth( int listWidth, int timeColumnWidth, int scrollBarWidth, int padding )
{
	const int w = listWidth - timeColumnWidth - scrollBarWidth - padding;
	return w > 1 ? w : 1;
}

int WrapRows( int ( *widthOf )( const char *, int, void * ), void *ctx, const char *text, int width, int *breaks, int cap )
{
	if( !widthOf || !breaks || cap <= 0 )
		return 0;
	const int len = text ? (int)strlen( text ) : 0;
	if( len == 0 )
	{
		breaks[0] = 0;
		return 1;
	}
	int start = 0, rows = 0;
	while( start < len && rows < cap )
	{
		if( rows > 0 )
			while( start < len && text[start] == ' ' )
				start++;	// a continuation row never starts on the space the previous row ended with
		if( start >= len )
			break;
		// the largest end whose text (trailing spaces not counted) fits; the first character always fits
		int end = start + 1;
		while( end < len )
		{
			int measure = end + 1;
			while( measure > start + 1 && text[measure - 1] == ' ' )
				measure--;
			if( widthOf( text + start, measure - start, ctx ) > width )
				break;
			end++;
		}
		if( end < len )
		{
			// the row stops inside the text: go back to the last word boundary (an end right after a space) when there is one
			int boundary = -1;
			for( int e = end; e > start; e-- )
				if( text[e - 1] == ' ' || text[e] == ' ' )
				{
					boundary = e;
					break;
				}
			if( boundary > start )
				end = boundary;
			while( end < len && text[end] == ' ' )
				end++;	// the spaces after the word stay with this row
		}
		breaks[rows++] = end;
		start = end;
	}
	if( rows == cap && start < len )
		breaks[rows - 1] = len;	// capacity reached: the last row takes the rest
	return rows;
}
}
