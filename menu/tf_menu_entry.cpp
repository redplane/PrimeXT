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
#include "tf_create_server_menu.h"
#include "ModHooks.h"
#include <chrono>
#include <vector>
#include <string.h>
#include <stdio.h>

void UI_TFCreateServer_Menu( void );	// menu/tf_create_server_menu.cpp

namespace
{
void CreateServer_f( void )
{
	Con_Printf( "TFMENU menu_tfcreateserver\n" );
	UI_TFCreateServer_Menu();	// P15ax.4: the form (it sets public 1 when OK starts the server)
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

// tf_dev_createserver <action> [value]: open, room, mode, map, target, players, password, ok, loadouts, cancel, state
void CreateServerDev_f( void )
{
	const char *action = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	const char *value = EngFuncs::CmdArgc() > 2 ? EngFuncs::CmdArgv( 2 ) : "";
	const std::string r = tf_create_server_menu::Dev( action, value );
	Con_Printf( "TFCREATE %s %s\n", action, r.c_str());
}

// tf_dev_later <seconds> "<command>": the command runs that many seconds (wall clock) from now, also while a game is running and across a server restart
// (the menu DLL stays loaded): an evidence run schedules what it wants to see after the OK of the form, because a wait in a config blocks the
// command buffer and so the server start
struct Later { double due; std::string cmd; };
std::vector<Later> g_later;
double NowSeconds( void ) { return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count(); }

void LaterPump( void )
{
	if( g_later.empty())
		return;
	const double now = NowSeconds();
	for( size_t i = 0; i < g_later.size(); )
	{
		if( g_later[i].due <= now )
		{
			const std::string c = g_later[i].cmd + "\n";
			g_later.erase( g_later.begin() + i );
			EngFuncs::ClientCmd( false, c.c_str());
		}
		else
			i++;
	}
}

void Later_f( void )
{
	if( EngFuncs::CmdArgc() < 3 )
	{
		Con_Printf( "usage: tf_dev_later <seconds> <command>\n" );
		return;
	}
	g_later.push_back( { NowSeconds() + atof( EngFuncs::CmdArgv( 1 )), EngFuncs::CmdArgv( 2 ) } );
	ModHooks::SetFrameCallback( LaterPump );
}
}

ADD_COMMAND( tf_dev_createserver, CreateServerDev_f );
ADD_COMMAND( tf_dev_later, Later_f );
ADD_COMMAND( tf_dev_menukey, MenuKey_f );
ADD_COMMAND( tf_dev_menudump, MenuDump_f );
#endif
