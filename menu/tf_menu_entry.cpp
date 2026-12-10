/*
tf_menu_entry.cpp - Tactical Force P15ax.2: the entry commands of the Multiplayer screen, and the test-build menu driver

menu_tfcreateserver  Create server (P15ax.4 replaces today's create-game screen by the TF form)
menu_tfjoinserver    Join server (P15ax.6 replaces today's Internet list by the TF list)
Test build only: tf_dev_menukey <up|down|enter|escape> [count], tf_dev_menudump (so an evidence run needs no mouse and no focus).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "keydefs.h"
#include "Framework.h"
#include <string.h>
#include <stdio.h>

namespace
{
void CreateServer_f( void )
{
	Con_Printf( "TFMENU menu_tfcreateserver\n" );
	EngFuncs::CvarSetValue( "public", 1.0f );	// visible on the Internet list as well as the LAN (human decision D4, P15ax)
	UI_CreateGame_Menu();
}

void JoinServer_f( void )
{
	Con_Printf( "TFMENU menu_tfjoinserver\n" );
	UI_InternetGames_Menu();
}
}

ADD_COMMAND( menu_tfcreateserver, CreateServer_f );
ADD_COMMAND( menu_tfjoinserver, JoinServer_f );

#ifdef TF_DEV_TESTS
namespace
{
void MenuKey_f( void )
{
	const char *what = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	int count = EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : 1;
	int key = 0;
	if( !strcmp( what, "up" )) key = K_UPARROW;
	else if( !strcmp( what, "down" )) key = K_DOWNARROW;
	else if( !strcmp( what, "enter" )) key = K_ENTER;
	else if( !strcmp( what, "escape" )) key = K_ESCAPE;
	if( !key || count < 1 || count > 100 )
	{
		Con_Printf( "TFMENUKEY refused usage: tf_dev_menukey <up|down|enter|escape> [count]\n" );
		return;
	}
	for( int i = 0; i < count; i++ )
	{
		UI_KeyEvent( key, 1 );
		UI_KeyEvent( key, 0 );
	}
	Con_Printf( "TFMENUKEY %s x%d\n", what, count );
}

void MenuDump_f( void )
{
	CMenuBaseWindow *w = uiStatic.menu.Current();
	if( !w )
	{
		Con_Printf( "TFMENUITEMS menu=none\n" );
		return;
	}
	char items[1024] = "";
	const CMenuBaseItem *focus = w->ItemAtCursor();
	for( int i = 0; i < w->ItemCount(); i++ )
	{
		const CMenuBaseItem *it = w->GetItemByIndex( i );
		if( !it || !it->IsVisible() || !it->szName || !it->szName[0] )
			continue;
		if( items[0] )
			strncat( items, "|", sizeof( items ) - strlen( items ) - 1 );
		strncat( items, it->szName, sizeof( items ) - strlen( items ) - 1 );
	}
	Con_Printf( "TFMENUITEMS menu=%s focus=%s items=%s\n", w->szName ? w->szName : "", focus && focus->szName ? focus->szName : "", items );
}
}

ADD_COMMAND( tf_dev_menukey, MenuKey_f );
ADD_COMMAND( tf_dev_menudump, MenuDump_f );
#endif
