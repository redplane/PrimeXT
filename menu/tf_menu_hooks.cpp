/*
tf_menu_hooks.cpp - Tactical Force P15ax.1: the mod's hooks into the menu library at menu start-up
Registers at load time: the main menu corner text (the player's own Tactical Force version) and the TFVERSION menu log line;
at menu start (P15bj.1) a stale spray logo (logos/remapped.*) is removed.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "ModHooks.h"
#include "tf_version.h"
#include "tf_chat.h"
#include <stdio.h>
#include <string.h>
#include <string>

// P15co.1: the chat key. Enter (default of the "tf_chat" action) opens the chat box; the old y / u chat binds go. An existing config is changed once (ui_tf_keys_rev, archived):
// tf_chat::MigrateKeys decides from the current bindings, anything the player chose himself is kept. Called by the frame hook, which first runs after config.cfg was executed.
static int FindKey( const char *name )
{
	for( int i = 0; ; i++ )
	{
		const char *n = EngFuncs::KeynumToString( i );
		if( !n || !strcmp( n, "<OUT OF RANGE>" ))
			return -1;
		if( !strcmp( n, name ))	// exact: the engine names the key codes of the capital letters too (a letter key is the lower-case one)
			return i;
	}
}

static void TF_MenuKeysMigrate( void )
{
	static bool done = false;
	if( done )
		return;
	done = true;
	if( EngFuncs::GetCvarFloat( "ui_tf_keys_rev" ) >= 1.0f )
		return;
	const int enter = FindKey( "ENTER" ), y = FindKey( "y" ), u = FindKey( "u" );
	if( enter < 0 || y < 0 || u < 0 )
		return;
	bool elsewhere = false;
	for( int i = 0; ; i++ )
	{
		const char *n = EngFuncs::KeynumToString( i );
		if( !n || !strcmp( n, "<OUT OF RANGE>" ))
			break;
		const char *b = EngFuncs::KEY_GetBinding( i );
		if( b && !_stricmp( b, "tf_chat" ))
			elsewhere = true;
	}
	const tf_chat::KeyFacts f = { EngFuncs::KEY_GetBinding( enter ), EngFuncs::KEY_GetBinding( y ), EngFuncs::KEY_GetBinding( u ), elsewhere };
	const tf_chat::KeyChange c = tf_chat::MigrateKeys( f );
	if( c.enterToChat )
		EngFuncs::KEY_SetBinding( enter, "tf_chat" );
	if( c.unbindY )
		EngFuncs::KEY_SetBinding( y, "" );
	if( c.unbindU )
		EngFuncs::KEY_SetBinding( u, "" );
	EngFuncs::CvarSetString( "ui_tf_keys_rev", "1" );
	Con_DPrintf( "TFKEYS migrate enter=%s y=%s u=%s\n", c.enterToChat ? "chat" : "kept", c.unbindY ? "unbound" : "kept", c.unbindU ? "unbound" : "kept" );
}

// The game DLL cannot open a menu box: when a server must not start (a Zombie match without its files) it puts the text in the cvar tf_menu_error (registered below) and sends the host back to the
// main menu with `disconnect`. This frame hook waits until the client is out of the game, then shows the text in a message box at the main menu and clears the cvar. Called by DevFrame too
// (the test build's own frame hook replaces this one).
void TF_MenuErrorPoll( void )
{
	TF_MenuKeysMigrate();	// P15co.1: once, on the first frame (config.cfg has run)
	const char *text = EngFuncs::GetCvarString( "tf_menu_error" );
	if( !text || !text[0] || EngFuncs::ClientInGame())
		return;	// nothing to show, or the host is still in the server: wait for the disconnect
	std::string box = std::string( "^3Server not started^7\n" ) + text;
	if( box.size() > 1000 )
		box.resize( 1000 );
	Con_DPrintf( "TFMENU server-error shown: %s\n", text );
	EngFuncs::CvarSetString( "tf_menu_error", "" );
	UI_ShowMessageBox( box.c_str());
}

namespace
{
// Logs the TFVERSION menu line; called by the menu library at the end of UI_Init (the engine functions are not usable at static-init time).
void MenuInit( void )
{
#ifdef TF_DEV_TESTS
	const char *kind = "test";
#else
	const char *kind = "game";
#endif
	EngFuncs::CvarRegister( "ui_tf_keys_rev", "0", FCVAR_ARCHIVE );	// P15co.1: the one-time key change of an existing config
	EngFuncs::CvarRegister( "tf_menu_error", "", 0 );	// the text of an error the server wants the main menu to show (tf_zombie_server::RefuseFrame)
	ModHooks::SetFrameCallback( TF_MenuErrorPoll );

	char line[160];
	if( tf_version::InfoLine( "menu", kind, line, sizeof( line )))
		Con_DPrintf( "%s\n", line );

	// P15bj.1: sprays are not supported. The engine uploads logos/remapped.bmp or .png (written by the old Customize screen) as the
	// player's custom decal when it joins a server; remove a stale one so nothing is sent (the server ignores it anyway)
	static const char *const kStaleLogos[] = { "logos/remapped.bmp", "logos/remapped.png" };
	for( const char *f : kStaleLogos )
		if( EngFuncs::FileExists( f, true ))
		{
			EngFuncs::DeleteFile( f );
			Con_DPrintf( "TFSPRAY removed stale %s (sprays are not supported)\n", f );
		}
}

// Runs once when the menu DLL is loaded. ModHooks keeps its text in a zero-initialised static buffer, so the order of static initialisers does not matter.
struct TFMenuHooksRegistration
{
	TFMenuHooksRegistration()
	{
		ModHooks::SetMainCornerText( tf_version::Label());
		ModHooks::SetInitCallback( MenuInit );
	}
};
const TFMenuHooksRegistration g_registration;
}
