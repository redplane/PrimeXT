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
#include "tf_handshake_client.h"
#include "tf_join_server_menu.h"
#include <chrono>
#include <vector>
#include <string.h>
#include <stdio.h>

void UI_TFCreateServer_Menu( void );	// menu/tf_create_server_menu.cpp
void TF_MenuErrorPoll( void );	// menu/tf_menu_hooks.cpp
void UI_TFJoinServer_Menu( void );	// menu/tf_join_server_menu.cpp	// menu/tf_create_server_menu.cpp

namespace
{
void CreateServer_f( void )
{
	Con_DPrintf( "TFMENU menu_tfcreateserver\n" );
	UI_TFCreateServer_Menu();	// P15ax.4: the form (it sets public 1 when OK starts the server)
}

void JoinServer_f( void )
{
	Con_DPrintf( "TFMENU menu_tfjoinserver\n" );
	UI_TFJoinServer_Menu();	// P15ax.6: the Join server list (Tactical Force servers only)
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

// tf_dev_createserver <action> [value]: open, room, play <label>, mode (alias of play: Default, Team Deathmatch, Free for all), map, target, players, roundtime <text>, kills <n>, time <n>, bots 0|1, botdiff <name|0..3>, team <Auto|Rebel|Special Force|0..2>, password, opendrop play|map|team|botdiff, closedrop, click play|map|team|botdiff|room|bots|empty|mapitem<N>, escape, nomap, ok, loadouts, cancel, state
void CreateServerDev_f( void )
{
	const char *action = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	const char *value = EngFuncs::CmdArgc() > 2 ? EngFuncs::CmdArgv( 2 ) : "";
	const std::string r = tf_create_server_menu::Dev( action, value );
	Con_Printf( "TFCREATE %s %s\n", action, r.c_str());
}

// tf_dev_joinserver <action> [a] [b]: open, refresh, tab, filter, team <name|0..2>, sort, select, join, connect, password, confirm, add, favorite, click filter|team|table|empty, escape, state, done
void JoinServerDev_f( void )
{
	const std::string action = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	const std::string a = EngFuncs::CmdArgc() > 2 ? EngFuncs::CmdArgv( 2 ) : "";
	const std::string b = EngFuncs::CmdArgc() > 3 ? EngFuncs::CmdArgv( 3 ) : "";
	const std::string r = tf_join_server_menu::Dev( action.c_str(), a.c_str(), b.c_str());
	Con_Printf( "TFJOIN %s %s\n", action.c_str(), r.c_str());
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

// every frame of the test build: the timed commands, and the handshake queue (the server list of P15ax.6 calls Frame from its own Think)
void DevFrame( void )
{
	LaterPump();
	TFHandshake().Frame();
	TF_MenuErrorPoll();
}

void Later_f( void )
{
	if( EngFuncs::CmdArgc() < 3 )
	{
		Con_Printf( "usage: tf_dev_later <seconds> <command>\n" );
		return;
	}
	g_later.push_back( { NowSeconds() + atof( EngFuncs::CmdArgv( 1 )), EngFuncs::CmdArgv( 2 ) } );
	ModHooks::SetFrameCallback( DevFrame );
}

// tf_dev_handshake <address>: one handshake (logged by the queue, TFHANDSHAKE client ...); tf_dev_handshake_burst <address> <count>: count at once
int g_burstLeft = 0, g_burstAnswered = 0, g_burstNone = 0;
void HandshakeDone( const netadr_t &adr, const CTFHandshakeQueue::Result &r, void *user )
{
	if( !user )
	Con_Printf( "TFHANDSHAKE result addr=%s state=%s tries=%d ms=%.0f version=%s gameplay=\"%s\" verdict=%s\n", EngFuncs::NET_AdrToString( adr ),
		r.state == CTFHandshakeQueue::State::Answered ? "answered" : "no-answer", r.tries, r.ms,
		r.state == CTFHandshakeQueue::State::Answered ? "ok" : "-", r.state == CTFHandshakeQueue::State::Answered ? tf_handshake::GameplayName( r.answer.gameplay ) : "-",
		r.state == CTFHandshakeQueue::State::Answered ? tf_version::VerdictName( r.verdict ) : "-" );
	if( user )
	{
		( r.state == CTFHandshakeQueue::State::Answered ? g_burstAnswered : g_burstNone )++;
		if( --g_burstLeft == 0 )
			Con_Printf( "TFHANDSHAKE burst done answered=%d no-answer=%d\n", g_burstAnswered, g_burstNone );
	}
}

void Handshake_f( void )
{
	netadr_t adr;
	if( EngFuncs::CmdArgc() < 2 || !EngFuncs::textfuncs.pNetAPI->StringToAdr( (char *)EngFuncs::CmdArgv( 1 ), &adr ))
	{
		Con_Printf( "usage: tf_dev_handshake <address>\n" );
		return;
	}
	TFHandshake().Request( adr, HandshakeDone, nullptr );
	ModHooks::SetFrameCallback( DevFrame );
}

// tf_dev_handshake_burst <address> <count> [servers]: count requests (spread over the rows of `servers` consecutive ports starting at the address, default 1)
void HandshakeBurst_f( void )
{
	const int count = EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : 0;
	const int servers = EngFuncs::CmdArgc() > 3 ? atoi( EngFuncs::CmdArgv( 3 )) : 1;
	std::string host = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	const size_t colon = host.rfind( ':' );
	int port = 27015;
	if( colon != std::string::npos )
	{
		port = atoi( host.c_str() + colon + 1 );
		host.resize( colon );
	}
	if( count < 1 || count > 5000 || servers < 1 || servers > 64 || host.empty())
	{
		Con_Printf( "usage: tf_dev_handshake_burst <address> <count 1..5000> [servers 1..64]\n" );
		return;
	}
	g_burstLeft = count;
	g_burstAnswered = g_burstNone = 0;
	for( int i = 0; i < count; i++ )
	{
		netadr_t adr;
		const std::string a = host + ":" + std::to_string( port + i % servers );
		if( !EngFuncs::textfuncs.pNetAPI->StringToAdr( (char *)a.c_str(), &adr ))
		{
			g_burstLeft--;
			continue;
		}
		TFHandshake().Request( adr, HandshakeDone, &g_burstLeft, true );	// as a list row of a server that answered info
	}
	ModHooks::SetFrameCallback( DevFrame );
}

// tf_dev_handshake_legacy <0|1>: 1 = the P15ax.5 queue (no coalescing, no pacing, no extra try)
void HandshakeLegacy_f( void )
{
	CTFHandshakeQueue::SetLegacy( EngFuncs::CmdArgc() > 1 && atoi( EngFuncs::CmdArgv( 1 )) != 0 );
	Con_Printf( "TFHANDSHAKE legacy %s\n", EngFuncs::CmdArgc() > 1 && atoi( EngFuncs::CmdArgv( 1 )) != 0 ? "on" : "off" );
}
}

ADD_COMMAND( tf_dev_createserver, CreateServerDev_f );
ADD_COMMAND( tf_dev_later, Later_f );
ADD_COMMAND( tf_dev_joinserver, JoinServerDev_f );
ADD_COMMAND( tf_dev_handshake, Handshake_f );
ADD_COMMAND( tf_dev_handshake_burst, HandshakeBurst_f );
ADD_COMMAND( tf_dev_handshake_legacy, HandshakeLegacy_f );
ADD_COMMAND( tf_dev_menukey, MenuKey_f );
ADD_COMMAND( tf_dev_menudump, MenuDump_f );
#endif
