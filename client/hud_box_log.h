/*
hud_box_log.h - log each HUD panel box once (Tactical Force P15bz.1)

HUD_DrawPanelBox prints one "TFHUD box" line per distinct (name, rect) and again only after the screen size changed. The old
four-slot cache keyed by the name's first letter thrashed ("tdm" and "health" share slot 0) and printed 3-4 lines per frame.
Pure, no engine calls: compiled in both builds, tested by tf_hud_selftest (TestBoxLogOnce).
*/
#pragma once
#include <string.h>

namespace hud_box_log
{
constexpr int kMaxEntries = 16;
struct Rect4 { int x, y, w, h; };

namespace detail
{
struct Entry { char name[24]; Rect4 rect; };
struct State
{
	Entry entries[kMaxEntries];
	int count;
	int next;	// the slot replaced when the table is full (the oldest)
	int screenW, screenH;
};
inline State &Table( void )
{
	static State s = { {}, 0, 0, -1, -1 };
	return s;
}
}

inline void Reset( void )
{
	detail::State &s = detail::Table();
	s.count = 0;
	s.next = 0;
	s.screenW = -1;
	s.screenH = -1;
}

// true when ( name, rect ) has not been logged at this screen size; records it. A new screen size clears the table.
inline bool ShouldLog( const char *name, const Rect4 &rect, int screenW, int screenH )
{
	detail::State &s = detail::Table();
	if( s.screenW != screenW || s.screenH != screenH )
	{
		s.count = 0;
		s.next = 0;
		s.screenW = screenW;
		s.screenH = screenH;
	}
	for( int i = 0; i < s.count; i++ )
	{
		const detail::Entry &e = s.entries[i];
		if( strncmp( e.name, name, sizeof( e.name ) - 1 ) == 0 && e.rect.x == rect.x && e.rect.y == rect.y && e.rect.w == rect.w && e.rect.h == rect.h )
			return false;
	}
	int slot;
	if( s.count < kMaxEntries ) slot = s.count++;
	else
	{
		slot = s.next;
		s.next = ( s.next + 1 ) % kMaxEntries;
	}
	detail::Entry &e = s.entries[slot];
	strncpy( e.name, name, sizeof( e.name ) - 1 );
	e.name[sizeof( e.name ) - 1] = '\0';
	e.rect = rect;
	return true;
}
}
