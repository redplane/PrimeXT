/*
tf_dropdown_rule.h - Tactical Force P15bt.1: the rules of the menu drop-down lists (pure, no mainui include; built into the menu and the client self-test)

At most one list is open on a screen. A left press while a list is open:
  inside the open list (its button or its item rows)  -> passed on (an item selects and closes, its own button closes);
  on another drop-down's closed button                -> the open list closes, the press and the release go on, so the clicked list opens
                                                         in the same click (option B, decided by the human 2026-12-16);
  anywhere else                                       -> the open list closes and the press and its release are swallowed (nothing else happens).
Escape with a list open closes only the list; with none open it is left to the screen.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_dropdown_rule
{
enum class PressAction : unsigned char
{
	PassOn,				// hand the press on to the screen unchanged
	CloseAllThenPassOn,	// close the open list, then hand the press on (a click on another drop-down: it opens)
	CloseAllAndSwallow	// close the open list, the screen sees neither the press nor its release
};

PressAction OnMousePress( bool anyOpen, bool cursorInOpenList, bool cursorOnOtherDropDownButton );
bool EscapeClosesList( bool anyOpen );	// true = close the lists and swallow Escape
bool SwallowRelease( bool pressSwallowed, bool isLeftMouse );	// the release of a swallowed press is swallowed too

// After a key the screen passed on: the index of the one list to keep open, -1 = none.
// Exactly one newly opened -> it; two or more newly opened -> the lowest of them; none newly opened -> the lowest open one (-1 when none is open).
int KeepAfterKey( const bool *openBefore, const bool *openAfter, int count );
}
