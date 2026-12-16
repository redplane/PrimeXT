/*
tf_dropdown_selftest.cpp - tf_dropdown_selftest console command (Tactical Force P15bt.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises game_shared/tf_dropdown_rule.h (the rules of the menu drop-down lists).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_dropdown_rule.h"

using namespace tf_dropdown_rule;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestPress( void )
{
	bool none = true;
	for( bool in : { false, true } )
		for( bool other : { false, true } )
			none = none && OnMousePress( false, in, other ) == PressAction::PassOn;
	Check( none, "OnMousePress: no list open -> PassOn, whatever the cursor is on" );
	Check( OnMousePress( true, true, false ) == PressAction::PassOn, "OnMousePress: open, cursor inside the list -> PassOn (item select, own button closes)" );
	Check( OnMousePress( true, true, true ) == PressAction::PassOn, "OnMousePress: open, inside wins over another button the open rows cover -> PassOn" );
	Check( OnMousePress( true, false, true ) == PressAction::CloseAllThenPassOn, "OnMousePress: open, on another drop-down's button -> CloseAllThenPassOn (option B)" );
	Check( OnMousePress( true, false, false ) == PressAction::CloseAllAndSwallow, "OnMousePress: open, anywhere else -> CloseAllAndSwallow" );
}

void TestEscape( void )
{
	Check( EscapeClosesList( true ), "EscapeClosesList: a list open -> true (the screen stays)" );
	Check( !EscapeClosesList( false ), "EscapeClosesList: none open -> false (the screen closes as before)" );
}

void TestRelease( void )
{
	Check( SwallowRelease( true, true ), "SwallowRelease: swallowed press + left release -> true" );
	Check( !SwallowRelease( true, false ), "SwallowRelease: swallowed press + another key -> false" );
	Check( !SwallowRelease( false, true ), "SwallowRelease: press not swallowed -> false" );
	Check( !SwallowRelease( false, false ), "SwallowRelease: nothing swallowed, other key -> false" );
}

void TestKeepAfterKey( void )
{
	const bool none[3] = { false, false, false };
	const bool one[3] = { false, true, false };
	const bool two[3] = { true, true, false };
	const bool zero2[3] = { true, false, true };
	Check( KeepAfterKey( none, none, 3 ) == -1, "KeepAfterKey: none open -> -1" );
	Check( KeepAfterKey( one, one, 3 ) == 1, "KeepAfterKey: one open, no change -> it" );
	Check( KeepAfterKey( one, two, 3 ) == 0, "KeepAfterKey: one open, another opens by a key -> the new one (index 0)" );
	Check( KeepAfterKey( none, one, 3 ) == 1, "KeepAfterKey: none open, one opens -> it" );
	Check( KeepAfterKey( one, none, 3 ) == -1, "KeepAfterKey: the open one closed -> -1" );
	Check( KeepAfterKey( none, zero2, 3 ) == 0, "KeepAfterKey: two newly open -> the lower index" );
	Check( KeepAfterKey( two, two, 3 ) == 0, "KeepAfterKey: two open and none new -> the lowest open (never two)" );
	Check( KeepAfterKey( none, none, 0 ) == -1 && KeepAfterKey( nullptr, none, 3 ) == -1 && KeepAfterKey( none, nullptr, 3 ) == -1, "KeepAfterKey: count 0 or a null array -> -1" );
}

void DropdownSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestPress();
	TestEscape();
	TestRelease();
	TestKeepAfterKey();
	gEngfuncs.Con_Printf( "tf_dropdown_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Dropdown_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_dropdown_selftest", DropdownSelfTest_f );
}

#endif // TF_DEV_TESTS
