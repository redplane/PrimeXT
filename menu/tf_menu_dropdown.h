/*
tf_menu_dropdown.h - Tactical Force P15bt.1: one drop-down list open at a time, a click outside or Escape closes it
mainui's CMenuDropDownStr only toggles on a left release over itself, so a click elsewhere never closed it and two open lists overlapped.
CTFDropDownStr adds a read of the open state; CTFDropDownGroup is owned by a screen, which asks it first in its KeyDown / KeyUp.
The decisions are game_shared/tf_dropdown_rule.h (self-tested by tf_dropdown_selftest).
*/
#pragma once

#include <string>
#include <vector>
#include "extdll_menu.h"
#include "BaseMenu.h"
#include "DropDown.h"

class CTFDropDownStr : public CMenuDropDownStr
{
public:
	bool IsOpen( void ) const { return m_isOpen; }
};

class CTFDropDownGroup
{
public:
	void Add( CTFDropDownStr &d, const char *tag );
	CTFDropDownStr *OpenList( void );	// the open list, or nullptr
	int OpenCount( void ) const;
	const char *OpenName( void ) const;	// the tag of the open list (the first when several), or "none"
	void CloseAll( void );
	bool KeyDown( int key );	// true = swallowed (a click outside, Escape with a list open)
	bool KeyUp( int key );	// true = the release of a swallowed click
	void BeforeKey( void );	// snapshot of the open lists, before the screen handles a key
	void AfterKey( void );	// at most one list stays open after the key (the one the key opened)

private:
	std::vector<CTFDropDownStr *> m_lists;
	std::vector<std::string> m_tags;
	std::vector<char> m_before;
	bool m_swallowRelease = false;
};
