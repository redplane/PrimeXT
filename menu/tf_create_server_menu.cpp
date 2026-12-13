/*
tf_create_server_menu.cpp - Tactical Force P15ax.4: the Create server form

Rows (label on the left, control on the right): Room name, Mode, Map, Type, Target, Players, Password; buttons OK, Loadouts, Cancel.
OK starts a listen server like the stock create-game screen did: exec the listen server config, then the form's values win over the config.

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
#include "Action.h"
#include "Field.h"
#include "CheckBox.h"
#include "DropDown.h"
#include "Switch.h"
#include "PicButton.h"
#include "YesNoMessageBox.h"
#include "tf_create_server.h"
#include "tf_create_server_menu.h"
#include "tf_vip_rules.h"

void UI_TFLoadout_Create( void );	// tf_loadout_menu.cpp (command menu_tfloadout_create)
#include <algorithm>
#include <deque>
#include <string>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace cs = tf_create_server;

namespace
{
const int kRowX = 290, kCtlX = 500, kCtlW = 500, kRowH = 52, kFirstY = 210;

bool IEqual( const std::string &a, const std::string &b )
{
	if( a.size() != b.size()) return false;
	for( size_t i = 0; i < a.size(); i++ )
		if( tolower( (unsigned char)a[i] ) != tolower( (unsigned char)b[i] )) return false;
	return true;
}
bool ILess( const std::string &a, const std::string &b )
{
	return _stricmp( a.c_str(), b.c_str()) < 0;
}
}

class CTFCreateServerMenu : public CMenuFramework
{
public:
	CTFCreateServerMenu() : CMenuFramework( "CTFCreateServerMenu" ) { }
	void Show() override;

	// handlers: the widgets and tf_dev_createserver call exactly these. true = done, false = refused (reason in m_reason)
	void OnModeOrMap( void );
	bool Start( bool confirmed );
	bool SetMode( const char *name );
	bool SetMap( const char *name );
	bool SetTarget( int t );
	bool SetPlayers( int p );
	void OpenLoadouts( bool now = false );	// now: the screen opens at once (the test build's tf_dev_createserver loadouts); the button queues the command
	void DevNoMaps( void );	// test build: the form as on an install without a map
	std::string State( void );

	std::string m_reason;

	CMenuAction title, lblRoom, lblMode, lblMap, lblType, lblTarget, lblPlayers, lblPassword;
	CMenuField room, password;
	CMenuDropDownStr mode, map;
	CMenuCheckBox type;
	CMenuSwitch target, players;
	CMenuPicButton *ok, *loadouts;
	CMenuYesNoMessageBox confirm;

private:
	void _Init() override;
	void _VidInit() override;

	void RefreshMaps( const char *selectMap );
	void LoadSaved( void );
	void SaveChoices( void );
	cs::Mode CurrentMode( void ) { cs::Mode m; cs::ModeFromSaved( mode.GetItem(), m ); return m; }
	const char *CurrentMap( void ) { const char *m = map.GetItem(); return m ? m : ""; }
	bool MapInstalled( const std::string &m );

	std::deque<std::string> m_names;	// the drop-down keeps pointers to its texts: a deque never moves its strings
	std::vector<std::string> m_maps;	// the installed maps, sorted
	cvar_t *cvRoom = nullptr, *cvMode = nullptr, *cvMap = nullptr, *cvTarget = nullptr, *cvPlayers = nullptr;
};

static CTFCreateServerMenu *Me( CMenuBaseItem *item ) { return static_cast<CTFCreateServerMenu *>( item->Parent()); }
static void CbOk( CMenuBaseItem *s, void * ) { Me( s )->Start( false ); }
static void CbLoadouts( CMenuBaseItem *s, void * ) { Me( s )->OpenLoadouts(); }
static void CbChanged( CMenuBaseItem *s, void * ) { Me( s )->OnModeOrMap(); }
static void CbConfirmed( CMenuBaseItem *s, void * ) { Me( s )->Start( true ); }
static void CbTypeKeep( CMenuBaseItem *s, void * ) { static_cast<CMenuCheckBox *>( s )->bChecked = true; }	// bomb defuse is always played in rounds

void CTFCreateServerMenu::_Init( void )
{
	// the title is text, not the stock "Create game" picture
	title.szName = "Create server";
	title.iFlags |= QMF_INACTIVE;
	title.eTextAlignment = QM_LEFT;
	title.SetCharSize( QM_BIGFONT );
	AddItem( title );

	cvRoom = EngFuncs::CvarRegister( "ui_tf_cs_room", cs::kDefaultRoomName, FCVAR_ARCHIVE );
	cvMode = EngFuncs::CvarRegister( "ui_tf_cs_mode", cs::ModeName( cs::Mode::Default ), FCVAR_ARCHIVE );
	cvMap = EngFuncs::CvarRegister( "ui_tf_cs_map", "", FCVAR_ARCHIVE );
	cvTarget = EngFuncs::CvarRegister( "ui_tf_cs_target", "9", FCVAR_ARCHIVE );
	cvPlayers = EngFuncs::CvarRegister( "ui_tf_cs_players", "8", FCVAR_ARCHIVE );

	ok = AddButton( "OK", "Start the server", PC_OK, CbOk );
	loadouts = AddButton( "Loadouts", "Set up your profiles and weapon loadouts", PC_CUSTOMIZE, CbLoadouts );
	AddButton( "Cancel", "Back to Multiplayer", PC_CANCEL, VoidCb( &CTFCreateServerMenu::Hide ));

	CMenuAction *labels[] = { &lblRoom, &lblMode, &lblMap, &lblType, &lblTarget, &lblPlayers, &lblPassword };
	static const char *const names[] = { "Room name", "Mode", "Map", "Type", "Target", "Players", "Password" };
	for( int i = 0; i < 7; i++ )
	{
		labels[i]->szName = names[i];
		labels[i]->iFlags |= QMF_INACTIVE;
		labels[i]->eTextAlignment = QM_LEFT;
		AddItem( labels[i] );
	}

	room.szName = "";
	room.iMaxLength = cs::kNameMaxBytes;
	password.szName = "";
	password.iMaxLength = cs::kPasswordMaxChars;
	password.bHideInput = true;

	for( cs::Mode m : { cs::Mode::Default, cs::Mode::TeamDeathmatch, cs::Mode::FreeForAll } )
		mode.AddItem( cs::ModeName( m ), cs::ModeName( m ));
	mode.onChanged = CbChanged;
	map.onChanged = CbChanged;

	type.szName = "Rounds";
	type.bChecked = true;
	type.onChanged = CbTypeKeep;

	for( int t : cs::kTargets )
	{
		m_names.push_back( std::to_string( t ));
		target.AddSwitch( m_names.back().c_str());
	}
	for( int p : cs::kPlayers )
	{
		m_names.push_back( std::to_string( p ));
		players.AddSwitch( m_names.back().c_str());
	}

	confirm.onPositive = CbConfirmed;
	confirm.SetMessage( "Starting a new game will exit any current game, OK to exit?" );
	confirm.Link( this );

	// mainui draws the items in the order they were added, so a drop-down's open list is drawn over
	// only the controls added BEFORE it. Visual rows top to bottom: room, mode, map, type, target,
	// players, password. Mode's list covers map and everything below; map's list covers type, target,
	// players, password. So: the plain controls first, then map, then mode (last, topmost).
	AddItem( room );
	AddItem( type );
	AddItem( target );
	AddItem( players );
	AddItem( password );
	AddItem( map );
	AddItem( mode );
}

void CTFCreateServerMenu::_VidInit( void )
{
	CMenuAction *labels[] = { &lblRoom, &lblMode, &lblMap, &lblType, &lblTarget, &lblPlayers, &lblPassword };
	CMenuBaseItem *ctls[] = { &room, &mode, &map, &type, &target, &players, &password };
	for( int i = 0; i < 7; i++ )
	{
		const int y = kFirstY + i * kRowH;
		labels[i]->SetRect( kRowX, y, 200, 36 );
		ctls[i]->SetRect( kCtlX, y, kCtlW, 36 );
	}
	title.SetRect( 72, 90, 700, 70 );
	type.SetRect( kCtlX, kFirstY + 3 * kRowH, 36, 36 );	// the box is square; its text "Rounds" follows it
}

bool CTFCreateServerMenu::MapInstalled( const std::string &m )
{
	for( const std::string &x : m_maps )
		if( IEqual( x, m ))
			return true;
	return false;
}

void CTFCreateServerMenu::RefreshMaps( const char *selectMap )
{
	m_maps.clear();
	uiStatic.needMapListUpdate = true;
	char *afile = nullptr;
	if( EngFuncs::CreateMapsList( true ) && ( afile = (char *)EngFuncs::COM_LoadFile( "maps.lst", NULL )) != NULL )
	{
		char *pfile = afile;
		char token[1024];
		while(( pfile = EngFuncs::COM_ParseFile( pfile, token, sizeof( token ))) != NULL )
		{
			m_maps.push_back( token );
			if(( pfile = EngFuncs::COM_ParseFile( pfile, token, sizeof( token ))) == NULL )
				break;	// the title is not shown
		}
		EngFuncs::COM_FreeFile( afile );
	}
	std::sort( m_maps.begin(), m_maps.end(), ILess );
	m_maps.erase( std::unique( m_maps.begin(), m_maps.end(), IEqual ), m_maps.end());

	map.Clear();
	if( m_maps.empty())
	{
		m_names.push_back( "No map installed" );
		map.AddItem( m_names.back().c_str(), "" );
		ok->SetGrayed( false );	// OK stays pressable: it answers with the message
		return;
	}
	int sel = 0;
	for( size_t i = 0; i < m_maps.size(); i++ )
	{
		char label[256];
		cs::MapEntry( m_maps[i].c_str(), label, sizeof( label ));
		m_names.push_back( label );
		map.AddItem( m_names.back().c_str(), m_maps[i].c_str());
		if( selectMap && IEqual( m_maps[i], selectMap ))
			sel = (int)i;
	}
	map.SelectItem( sel, false );
}

void CTFCreateServerMenu::LoadSaved( void )
{
	room.SetBuffer( EngFuncs::GetCvarString( "ui_tf_cs_room" ));
	cs::Mode m;
	cs::ModeFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_mode" ), m );
	mode.SelectItem( (int)m, false );
	RefreshMaps( EngFuncs::GetCvarString( "ui_tf_cs_map" ));
	const int t = cs::TargetFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_target" ));
	for( int i = 0; i < cs::kTargetCount; i++ )
		if( cs::kTargets[i] == t ) target.SetState( i );
	const int p = cs::PlayersFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_players" ));
	for( int i = 0; i < cs::kPlayerCount; i++ )
		if( cs::kPlayers[i] == p ) players.SetState( i );
	type.bChecked = true;
}

void CTFCreateServerMenu::SaveChoices( void )
{
	EngFuncs::CvarSetString( "ui_tf_cs_room", room.GetBuffer());
	EngFuncs::CvarSetString( "ui_tf_cs_mode", cs::ModeName( CurrentMode()));
	EngFuncs::CvarSetString( "ui_tf_cs_map", CurrentMap());
	EngFuncs::CvarSetString( "ui_tf_cs_target", std::to_string( cs::kTargets[target.GetState()] ).c_str());
	EngFuncs::CvarSetString( "ui_tf_cs_players", std::to_string( cs::kPlayers[players.GetState()] ).c_str());
}

void CTFCreateServerMenu::Show( void )
{
	CMenuFramework::Show();	// the first Show builds the widgets (_Init); the saved values go in after it
	LoadSaved();
	password.SetBuffer( "" );	// the password is not remembered
	OnModeOrMap();
}

// Type and Target are active only for Mode Default on a map whose Default game play is bomb defuse
void CTFCreateServerMenu::OnModeOrMap( void )
{
	const bool active = cs::RoundsActive( CurrentMode(), CurrentMap());
	type.SetGrayed( !active );
	target.SetGrayed( !active );
	type.bChecked = true;
}

bool CTFCreateServerMenu::SetMode( const char *name )
{
	cs::Mode m;
	if( !cs::ModeFromSaved( name, m ))
		return false;
	mode.SelectItem( (int)m, false );
	OnModeOrMap();
	return true;
}

bool CTFCreateServerMenu::SetMap( const char *name )
{
	for( size_t i = 0; i < m_maps.size(); i++ )
		if( IEqual( m_maps[i], name ? name : "" ))
		{
			map.SelectItem( (int)i, false );
			OnModeOrMap();
			return true;
		}
	return false;
}

bool CTFCreateServerMenu::SetTarget( int t )
{
	for( int i = 0; i < cs::kTargetCount; i++ )
		if( cs::kTargets[i] == t ) { target.SetState( i ); return true; }
	return false;
}

bool CTFCreateServerMenu::SetPlayers( int p )
{
	for( int i = 0; i < cs::kPlayerCount; i++ )
		if( cs::kPlayers[i] == p ) { players.SetState( i ); return true; }
	return false;
}

void CTFCreateServerMenu::DevNoMaps( void )
{
	m_maps.clear();
	map.Clear();
	m_names.push_back( "No map installed" );
	map.AddItem( m_names.back().c_str(), "" );
	OnModeOrMap();
}

void CTFCreateServerMenu::OpenLoadouts( bool now )
{
	const char *ctx = tf_vip_rules::BanContextForCreate( CurrentMode() == cs::Mode::Default, CurrentMap());	// P15ba.4: banned weapons are marked for an as_ map
	EngFuncs::CvarSetString( tf_vip_rules::kBanCvar, ctx );
	Con_Printf( "TFCREATE loadouts ban=%s\n", ctx[0] ? ctx : "none" );
	if( now )
		UI_TFLoadout_Create();	// the test build's tf_dev_createserver loadouts: at once (a queued command would run after the rest of the script)
	else
		EngFuncs::ClientCmd( false, "menu_tfloadout_create\n" );
}

std::string CTFCreateServerMenu::State( void )
{
	char buf[640];
	const bool active = cs::RoundsActive( CurrentMode(), CurrentMap());
	char label[256] = "";
	cs::MapEntry( CurrentMap(), label, sizeof( label ));
	snprintf( buf, sizeof( buf ), "TFCREATESTATE room=\"%s\" mode=%s map=%s label=\"%s\" type=%s target=%s players=%d password=%s",
		room.GetBuffer(), cs::ModeSetting( CurrentMode())[0] ? cs::ModeSetting( CurrentMode()) : "default", CurrentMap(), label,
		active ? "on" : "grey", active ? std::to_string( cs::kTargets[target.GetState()] ).c_str() : "grey",
		cs::kPlayers[players.GetState()], password.GetBuffer()[0] ? "set" : "empty" );
	return buf;
}

bool CTFCreateServerMenu::Start( bool confirmed )
{
	cs::Form f;
	f.room = room.GetBuffer();
	f.mode = CurrentMode();
	f.map = CurrentMap();
	f.target = cs::kTargets[target.GetState()];
	f.players = cs::kPlayers[players.GetState()];
	f.password = password.GetBuffer();
	cs::StartPlan plan;
	const cs::StartCheck check = cs::Plan( f, !m_maps.empty() && MapInstalled( f.map ), plan );
	if( check == cs::StartCheck::NoMap )
	{
		m_reason = "no-map";
		Con_Printf( "TFCREATE start refused no-map\n" );
		UI_ShowMessageBox( "No map installed: add a map to tactical-force/maps." );
		return false;
	}
	if( check == cs::StartCheck::BadPassword )
	{
		m_reason = "bad-password";
		Con_Printf( "TFCREATE start refused bad-password\n" );
		UI_ShowMessageBox( "The password may use up to 32 letters, digits and symbols, without spaces, \\, \" or ;." );
		return false;
	}
	if( CL_IsActive() && !confirmed )
	{
		m_reason = "confirm";
		confirm.Show();
		return false;
	}

	SaveChoices();
	if( EngFuncs::GetCvarFloat( "host_serverstate" ))
		EngFuncs::HostEndGame( EngFuncs::GetCvarFloat( "maxplayers" ) == 1.0f ? "end of the game" : "starting new server" );

	EngFuncs::CvarSetValue( "deathmatch", 1.0f );
	EngFuncs::PlayBackgroundTrack( NULL, NULL );

	char cmd[1024];
	snprintf( cmd, sizeof( cmd ), "exec %s\n", EngFuncs::GetCvarString( "lservercfgfile" ));
	EngFuncs::ClientCmd( true, cmd );

	// the form wins over a config file: set after the exec
	EngFuncs::CvarSetString( "hostname", plan.hostname.c_str());
	EngFuncs::CvarSetString( "sv_password", plan.password.c_str());
	EngFuncs::CvarSetString( "tf_mode", plan.modeSetting.c_str());
	if( cs::RoundsActive( f.mode, f.map.c_str()))
		EngFuncs::CvarSetString( "tf_rounds_target", std::to_string( plan.target ).c_str());
	EngFuncs::CvarSetValue( "public", 1.0f );	// listed on the LAN and the Internet; no private option
	EngFuncs::CvarSetValue( "sv_nat", 0.0f );
	EngFuncs::CvarSetValue( "maxplayers", (float)plan.players );

	Con_Printf( "TFCREATE start map=%s mode=%s target=%d players=%d room=\"%s\" password=%s\n", plan.map.c_str(),
		plan.modeSetting.empty() ? "default" : plan.modeSetting.c_str(), plan.target, plan.players, plan.hostname.c_str(), plan.password.empty() ? "empty" : "set" );

	// hack as the stock screen: wait three frames so the old server shuts down, reapply maxplayers and start the map
	char mapEsc[256];
	Com_EscapeCommand( mapEsc, plan.map.c_str(), sizeof( mapEsc ));
	snprintf( cmd, sizeof( cmd ), "disconnect;menu_connectionprogress localserver;wait;wait;wait;maxplayers %i;latch;map %s\n", plan.players, mapEsc );
	EngFuncs::ClientCmd( false, cmd );
	m_reason = "started";
	return true;
}

ADD_MENU( menu_tfcreateserverform, CTFCreateServerMenu, UI_TFCreateServer_Menu );

#ifdef TF_DEV_TESTS
std::string tf_create_server_menu::Dev( const char *action, const char *value )
{
	CTFCreateServerMenu *m = menu_tfcreateserverform;
	if( !m )
		return "refused no-menu";
	const std::string a = action ? action : "";
	const std::string v = value ? value : "";
	if( a == "open" ) { UI_TFCreateServer_Menu(); return "ok"; }
	if( a == "state" ) return "ok " + m->State();
	if( a == "room" ) { m->room.SetBuffer( v.c_str()); return "ok"; }
	if( a == "password" ) { m->password.SetBuffer( v.c_str()); return "ok"; }
	if( a == "mode" ) return m->SetMode( v.c_str()) ? "ok" : "refused unknown-mode";
	if( a == "map" ) return m->SetMap( v.c_str()) ? "ok" : "refused unknown-map";
	if( a == "target" ) return m->SetTarget( atoi( v.c_str())) ? "ok" : "refused bad-target";
	if( a == "players" ) return m->SetPlayers( atoi( v.c_str())) ? "ok" : "refused bad-players";
	if( a == "loadouts" ) { m->OpenLoadouts( true ); return "ok"; }
	if( a == "opendrop" ) { if( v == "mode" ) m->mode.MenuOpen(); else m->map.MenuOpen(); return "ok"; }	// opendrop [mode]: open the Mode list (default: the Map list)
	if( a == "nomap" ) { m->DevNoMaps(); return "ok"; }
	if( a == "cancel" ) { m->Hide(); return "ok"; }
	if( a == "ok" ) { const bool r = m->Start( true ); return r ? "ok started" : "refused " + m->m_reason; }
	return "refused unknown-action";
}
#endif
