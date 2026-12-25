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
#include <stdio.h>
#include <string.h>
#include <string>

// The game DLL cannot open a menu box: when a server must not start (a Zombie match without its files) it puts the text in the cvar tf_menu_error (registered below) and sends the host back to the
// main menu with `disconnect`. This frame hook waits until the client is out of the game, then shows the text in a message box at the main menu and clears the cvar. Called by DevFrame too
// (the test build's own frame hook replaces this one).
void TF_MenuErrorPoll( void )
{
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
