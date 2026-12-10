/*
tf_menu_hooks.cpp - Tactical Force P15ax.1: the mod's hooks into the menu library at menu start-up
Registers at load time: the main menu corner text (the player's own Tactical Force version) and the TFVERSION menu log line.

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
	char line[160];
	if( tf_version::InfoLine( "menu", kind, line, sizeof( line )))
		Con_Printf( "%s\n", line );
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
