/*
tf_join_server_menu.cpp - Tactical Force P15ax.6: the Join server screen

Only Tactical Force servers are listed: every server the engine finds (LAN broadcast, master list, info queries) and every address of History, Favorites and Add server is asked
for the handshake first (tf_handshake.h). Pending rows show "...", a server that does not answer disappears, one whose accepted versions do not include this client's is greyed.
Join asks again before it connects.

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
#include "DropDown.h"
#include "Switch.h"
#include "Table.h"
#include "FontManager.h"
#include "FontRenderer.h"
#include "PicButton.h"
#include "YesNoMessageBox.h"
#include "ModHooks.h"
#include "tf_server_list.h"
#include "tf_handshake_client.h"
#include "tf_join_server_menu.h"
#include "tf_menu_dropdown.h"
#include "tf_team_choice.h"
#include <algorithm>
#include <chrono>
#include <string>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tf_loadout_gate.h"

namespace sl = tf_server_list;

namespace
{
enum { COL_LOCK = 0, COL_FAV, COL_NAME, COL_MODE, COL_MAP, COL_VERSION, COL_PLAYERS, COL_PING, COL_COUNT };
enum { TAB_SERVERS = 0, TAB_FAVORITES, TAB_HISTORY, TAB_COUNT };
const char *const kModes[] = { "All", "Bomb defuse", "Deathmatch", "Team Deathmatch", "Free for all", "Team rounds", "Ghost", "Zombie" };
const char *const kTabFile[] = { "", "favorite_servers.lst", "history_servers.lst" };
const int kHistoryMax = 20;

double NowSec( void ) { return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct ListEntry { std::string address, prot; };
}

class CTFJoinServerMenu;
static CTFJoinServerMenu *g_menu = nullptr;

class CTFJoinModel : public CMenuBaseModel
{
public:
	CTFJoinModel( CTFJoinServerMenu *parent ) : parent( parent ) { }
	void Update() override { }
	int GetColumns() const override { return COL_COUNT; }
	int GetRows() const override;
	ECellType GetCellType( int line, int column ) override { return ( column == COL_LOCK || column == COL_FAV ) ? CELL_IMAGE_ADDITIVE : CELL_TEXT; }
	const char *GetCellText( int line, int column ) override;
	bool GetCellColors( int line, int column, unsigned int &textColor, bool &force ) const override;
	void OnActivateEntry( int line ) override;
	bool Sort( int column, bool ascend ) override;
	CTFJoinServerMenu *parent;
};

class CTFJoinServerMenu : public CMenuFramework
{
public:
	CTFJoinServerMenu() : CMenuFramework( "CTFJoinServerMenu" ), model( this ) { }
	~CTFJoinServerMenu() override { if( g_menu == this ) g_menu = nullptr; }
	void Show() override;
	void Hide() override;
	bool KeyDown( int key ) override;	// P15bt.1: a click outside the open list or Escape closes it first
	bool KeyUp( int key ) override;
	void Draw() override;
#ifdef TF_DEV_TESTS
	friend std::string tf_join_server_menu::Dev( const char *, const char *, const char * );
#endif

	// handlers: the widgets and tf_dev_joinserver call exactly these
	void Refresh( void );
	void SetTab( int tab );
	void OnTabSwitch( void ) { SetTab( tabs.GetState()); }
	void JoinClicked( void ) { Join(); }
	void SetModeFilter( const char *mode );
	void OnModeChanged( void ) { m_dirty = true; }
	void OnTeamChanged( void );	// P15ca.16: the choice is remembered (shared with Create server)
	void ApplyTeamRow( void );	// P15ca.16: active when the selected server answered and plays a team game
	bool SetTeam( const char *name );
	void SetSort( int column, bool ascend );
	bool Select( const char *address );
	void OnSelectionChanged( void );
	bool Join( void );
	void JoinProceed( void );
	void JoinConfirmed( void ) { Connect(); }
	void ConnectQueued( void ) { Connect( false ); }
	void PasswordEntered( void );
	void ToggleFavorite( void );
	bool AddServer( const char *typed );
	void AddServerFromBox( void ) { AddServer( addressField.GetBuffer()); }
	void ShowAddBox( void ) { addBox.Show(); }
	void ViewInfo( void );
	bool RawConnect( const char *address );
	std::string State( void );

	// the model adapter
	int Rows( void ) { Rebuild(); return (int)m_view.size(); }
	const sl::Row &RowAt( int line ) { return m_model[m_tab].At( m_view[line] ); }
	const char *Cell( int line, int column );
	bool CellGrey( int line ) { return RowAt( line ).state == sl::RowState::Greyed; }
	void Activate( int line ) { if( line >= 0 && line < (int)m_view.size()) { table.SetCurrentIndex( line ); Join(); } }
	bool Sorting( int column, bool ascend ) { m_sortCol = column; m_sortAsc = ascend; m_dirty = true; return column >= COL_NAME; }

	// engine side
	void OnFound( netadr_t adr, const char *info );
	void OnHandshake( netadr_t adr, const CTFHandshakeQueue::Result &r );
	void OnJoinHandshake( netadr_t adr, const CTFHandshakeQueue::Result &r );
	void OnAddHandshake( netadr_t adr, const CTFHandshakeQueue::Result &r );

	CMenuAction title, note, modeLabel, teamLabel;
	CMenuSwitch tabs;
	CMenuTable table;
	CTFJoinModel model;
	CTFDropDownStr modeFilter, teamChoice;
	CTFDropDownGroup m_drops;	// P15bt.1
	CMenuPicButton *joinBtn, *infoBtn, *favBtn, *refreshBtn;
	CMenuYesNoMessageBox leaveBox, changeBox, askPassword, addBox;
	CMenuField password, addressField;

private:
	void _Init() override;
	void _VidInit() override;
	HFont m_tableFont = 0;	// P15cz.3
	int m_tableFontTall = 0;

	void Rebuild( void );
	void LoadLists( void );
	void SaveLists( void );
	void ListFromFile( const char *file, std::vector<ListEntry> &list );
	void ListToFile( const char *file, const std::vector<ListEntry> &list );
	void LoadTabRows( int tab );
	void AddAddressRow( int tab, const std::string &address );
	void RemoveFromLists( const std::string &address );
	void Connect( bool now = true );
	tf_team_choice::Choice CurrentTeam( void ) { tf_team_choice::Choice c; tf_team_choice::FromSaved( teamChoice.GetItem(), c ); return c; }
	bool TeamRowActive( void ) { return m_teamActive; }
	void SetNote( const std::string &s ) { m_note = s; note.szName = m_note.c_str(); }
	std::vector<ListEntry> &ListOf( int tab ) { return tab == TAB_FAVORITES ? m_favorites : m_history; }
	bool IsFavorite( const std::string &address );

	sl::Model m_model[TAB_COUNT];
	std::vector<int> m_view;
	std::vector<ListEntry> m_favorites, m_history;
	std::vector<std::string> m_cells;
	std::string m_note, m_joinAddress, m_changeText, m_addTyped;
	struct { bool valid = false; sl::Row row; } m_joinListed;	// the row as it was listed when Join was pressed
	int m_tab = TAB_SERVERS, m_sortCol = -1;
	bool m_sortAsc = true, m_dirty = true, m_joining = false, m_refreshing = false, m_leaveAsked = false, m_inSetTab = false, m_fromConsole = false;
	double m_refreshStart = 0.0, m_tabStart = 0.0;	// when the list was asked (the ping of an answer is measured from it)
	int m_removedNote = 0;
	bool m_teamActive = false;
	char m_cell[160];
};

static void SinkThunk( netadr_t adr, const char *info ) { if( g_menu ) g_menu->OnFound( adr, info ); }
static void DoneThunk( const netadr_t &adr, const CTFHandshakeQueue::Result &r, void *user )
{
	if( g_menu ) g_menu->OnHandshake( adr, r );
}
static void JoinDoneThunk( const netadr_t &adr, const CTFHandshakeQueue::Result &r, void * ) { if( g_menu ) g_menu->OnJoinHandshake( adr, r ); }
static void AddDoneThunk( const netadr_t &adr, const CTFHandshakeQueue::Result &r, void * ) { if( g_menu ) g_menu->OnAddHandshake( adr, r ); }

int CTFJoinModel::GetRows() const { return parent->Rows(); }
const char *CTFJoinModel::GetCellText( int line, int column ) { return parent->Cell( line, column ); }
bool CTFJoinModel::GetCellColors( int line, int column, unsigned int &textColor, bool &force ) const
{
	if( line < 0 || line >= (int)parent->Rows() || !parent->CellGrey( line ))
		return false;
	textColor = PackRGB( 120, 120, 120 );
	force = true;
	return true;
}
void CTFJoinModel::OnActivateEntry( int line ) { parent->Activate( line ); }
bool CTFJoinModel::Sort( int column, bool ascend ) { return parent->Sorting( column, ascend ); }

const char *CTFJoinServerMenu::Cell( int line, int column )
{
	if( line < 0 || line >= (int)m_view.size())
		return nullptr;
	const sl::Row &r = RowAt( line );
	const bool pending = r.state == sl::RowState::Pending;
	switch( column )
	{
	case COL_LOCK: return r.password ? "gfx/shell/lock" : nullptr;
	case COL_FAV: return r.favorite ? "gfx/shell/favorite" : nullptr;
	case COL_NAME: snprintf( m_cell, sizeof( m_cell ), "%s%s", r.name.c_str(), r.lan ? "  (LAN)" : "" ); return m_cell;
	case COL_MODE: return pending ? "..." : tf_handshake::DisplayLabel( r.answer );
	case COL_MAP: return r.map.c_str();
	case COL_VERSION:
		if( pending ) return "...";
		tf_version::Format( r.answer.version, m_cell, sizeof( m_cell ));
		return m_cell;
	case COL_PLAYERS: snprintf( m_cell, sizeof( m_cell ), "%d\\%d", r.players, r.maxPlayers ); return m_cell;
	case COL_PING: snprintf( m_cell, sizeof( m_cell ), "%d ms", r.ping ); return m_cell;
	}
	return nullptr;
}

void CTFJoinServerMenu::Rebuild( void )
{
	if( !m_dirty )
		return;
	m_dirty = false;
	const sl::Model &md = m_model[m_tab];
	std::string sel;
	const int cur = table.GetCurrentIndex();
	if( cur >= 0 && cur < (int)m_view.size())
		sel = md.At( m_view[cur] ).address;
	m_view.clear();
	const char *mf = modeFilter.GetItem() ? modeFilter.GetItem() : "All";	// the drop-down value is the mode name
	for( int i = 0; i < md.Count(); i++ )
		if( sl::Model::Passes( md.At( i ), mf ))
			m_view.push_back( i );
	if( m_sortCol >= COL_NAME )
	{
		const int col = m_sortCol;
		const bool asc = m_sortAsc;
		std::stable_sort( m_view.begin(), m_view.end(), [&]( int a, int b )
		{
			const sl::Row &x = md.At( a ), &y = md.At( b );
			int c = 0;
			switch( col )
			{
			case COL_NAME: c = _stricmp( x.name.c_str(), y.name.c_str()); break;
			case COL_MODE: c = _stricmp( x.state == sl::RowState::Pending ? "~" : tf_handshake::DisplayLabel( x.answer ), y.state == sl::RowState::Pending ? "~" : tf_handshake::DisplayLabel( y.answer )); break;
			case COL_MAP: c = _stricmp( x.map.c_str(), y.map.c_str()); break;
			case COL_VERSION: c = tf_version::Compare( x.answer.version, y.answer.version ); break;
			case COL_PLAYERS: c = x.players - y.players; break;
			case COL_PING: c = x.ping - y.ping; break;
			}
			return asc ? c < 0 : c > 0;
		});
	}
	// keep the selection on the same server
	if( !sel.empty())
		for( int i = 0; i < (int)m_view.size(); i++ )
			if( md.At( m_view[i] ).address == sel ) { table.SetCurrentIndex( i ); break; }
	ApplyTeamRow();
}

void CTFJoinServerMenu::OnTeamChanged( void )
{
	EngFuncs::CvarSetString( tf_team_choice::kSavedCvar, tf_team_choice::UserInfoValue( CurrentTeam()));
}

bool CTFJoinServerMenu::SetTeam( const char *name )
{
	tf_team_choice::Choice c;
	if( !tf_team_choice::FromSaved( name, c ))
		return false;
	teamChoice.SelectItem( (int)c, false );
	OnTeamChanged();
	return true;
}

// P15ca.16: greyed like Bot difficulty in Create server: the text turns grey and the list cannot be opened
void CTFJoinServerMenu::ApplyTeamRow( void )
{
	const int i = table.GetCurrentIndex();
	bool on = false;
	if( i >= 0 && i < (int)m_view.size())
	{
		const sl::Row &r = m_model[m_tab].At( m_view[i] );
		on = tf_team_choice::RowActiveForJoin( r.state != sl::RowState::Pending, r.answer.gameplay );
	}
	m_teamActive = on;
	teamChoice.SetGrayed( !on );
	if( on ) teamChoice.iFlags &= ~QMF_INACTIVE; else { teamChoice.MenuClose(); teamChoice.iFlags |= QMF_INACTIVE; }
	teamChoice.iBgTextColor = on ? uiPromptTextColor : 0xFF707070u;
	teamChoice.iFgTextColor = on ? uiInputFgColor : 0xFF707070u;
}

void CTFJoinServerMenu::_Init( void )
{
	title.szName = "Join server";
	title.iFlags |= QMF_INACTIVE;
	title.eTextAlignment = QM_LEFT;
	title.SetCharSize( QM_BIGFONT );
	AddItem( title );

	joinBtn = AddButton( "Join game", "Join the selected server (asks it again first)", PC_JOIN_GAME, VoidCb( &CTFJoinServerMenu::JoinClicked ), QMF_GRAYED );
	infoBtn = AddButton( "View game info", nullptr, PC_VIEW_GAME_INFO, VoidCb( &CTFJoinServerMenu::ViewInfo ), QMF_GRAYED );
	favBtn = AddButton( "Favorite", nullptr, PC_FAVORITE, VoidCb( &CTFJoinServerMenu::ToggleFavorite ), QMF_GRAYED );
	refreshBtn = AddButton( "Refresh", "Search the LAN and the Internet list again", PC_REFRESH, VoidCb( &CTFJoinServerMenu::Refresh ));
	AddButton( "Add server", "Add a server by its address", PC_ADD_SERVER, VoidCb( &CTFJoinServerMenu::ShowAddBox ));
	AddButton( "Done", "Back to Multiplayer", PC_DONE, VoidCb( &CTFJoinServerMenu::Hide ));

	tabs.SetRect( 360, 215, -20, 32 );
	tabs.AddSwitch( "Servers" );
	tabs.AddSwitch( "Favorites" );
	tabs.AddSwitch( "History" );
	tabs.eTextAlignment = QM_CENTER;
	tabs.bMouseToggle = false;
	tabs.bKeepToggleWidth = true;
	tabs.iSelectColor = uiInputFgColor;
	tabs.iFgTextColor = uiInputFgColor - 0x00151515;
	tabs.onChanged = VoidCb( &CTFJoinServerMenu::OnTabSwitch );

	modeLabel.szName = "Mode";
	modeLabel.iFlags |= QMF_INACTIVE;
	modeLabel.eTextAlignment = QM_LEFT;
	for( const char *m : kModes )
		modeFilter.AddItem( m, m );
	modeFilter.onChanged = VoidCb( &CTFJoinServerMenu::OnModeChanged );
	teamLabel.szName = "Team";
	teamLabel.iFlags |= QMF_INACTIVE;
	teamLabel.eTextAlignment = QM_LEFT;
	for( int c = 0; c < (int)tf_team_choice::Choice::Count; c++ )
		teamChoice.AddItem( tf_team_choice::Name( (tf_team_choice::Choice)c ), tf_team_choice::Name( (tf_team_choice::Choice)c ));
	teamChoice.onChanged = VoidCb( &CTFJoinServerMenu::OnTeamChanged );
	EngFuncs::CvarRegister( tf_team_choice::kSavedCvar, "0", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( tf_team_choice::kUserInfoKey, "0", FCVAR_USERINFO );

	table.SetCharSize( QM_SMALLFONT );
	table.SetupColumn( COL_LOCK, nullptr, 24.0f, true );
	table.SetupColumn( COL_FAV, nullptr, 24.0f, true );
	table.SetupColumn( COL_NAME, "Name", 0.18f );
	table.SetupColumn( COL_MODE, "Mode", 0.68f );	// P15cz.3: wide enough for "Team Deathmatch (Gun game)" in the list font; P15dc.2: and for "Team Deathmatch (Gun game, Sequential)" (the fixed columns are narrower, the list font one size smaller)
	table.SetupColumn( COL_MAP, "Map", 0.14f );
	table.SetupColumn( COL_VERSION, "Version", 54.0f, true );
	table.SetupColumn( COL_PLAYERS, "Players", 54.0f, true );
	table.SetupColumn( COL_PING, "Ping", 56.0f, true );
	table.SetModel( &model );
	table.bFramedHintText = true;
	table.bAllowSorting = true;
	table.onChanged = VoidCb( &CTFJoinServerMenu::OnSelectionChanged );

	note.iFlags |= QMF_INACTIVE;
	note.eTextAlignment = QM_LEFT;
	note.SetCharSize( QM_SMALLFONT );
	note.szName = "";

	leaveBox.SetMessage( "Join a network game will exit any current game, OK to exit?" );
	leaveBox.onPositive = VoidCb( &CTFJoinServerMenu::JoinConfirmed );
	leaveBox.Link( this );

#ifdef TF_DEV_TESTS
	EngFuncs::CvarRegister( "tf_dev_join_trust", "0", 0 );	// test build: 1 = Join connects even when the fresh handshake says the version is not accepted (shows the server's own refusal in the menu)
#endif
	changeBox.onPositive = VoidCb( &CTFJoinServerMenu::JoinProceed );
	changeBox.SetMessage( "." );
	changeBox.Link( this );

	password.bHideInput = true;
	password.bAllowColorstrings = false;
	password.szName = "";
	password.iMaxLength = 32;
	password.SetRect( 188, 140, 270, 32 );
	askPassword.onPositive = VoidCb( &CTFJoinServerMenu::PasswordEntered );
	askPassword.SetMessage( "This server asks for a password." );
	askPassword.Link( this );
	askPassword.Init();
	askPassword.AddItem( password );

	addressField.bAllowColorstrings = false;
	addressField.szName = "";
	addressField.eTextAlignment = QM_LEFT;
	addressField.iMaxLength = 64;
	addressField.SetRect( 64, 150, 512, 32 );
	addBox.onPositive = VoidCb( &CTFJoinServerMenu::AddServerFromBox );
	addBox.SetMessage( "Enter the server address" "\n" "(for example 209.255.10.255:27015)" );
	addBox.dlgMessage1.SetCoord( 8, 8 );
	addBox.dlgMessage1.eTextAlignment = QM_TOPLEFT;
	addBox.Link( this );
	addBox.Init();
	addBox.AddItem( addressField );

	AddItem( tabs );
	AddItem( modeLabel );
	AddItem( table );
	AddItem( note );
	AddItem( modeFilter );
	AddItem( teamLabel );
	AddItem( teamChoice );
	m_drops.Add( modeFilter, "filter" );
	m_drops.Add( teamChoice, "team" );
}

void CTFJoinServerMenu::_VidInit( void )
{
	tabs.SetRect( 270, 215, 730, 32 );
	modeLabel.SetRect( 270, 255, 80, 28 );
	modeFilter.SetRect( 350, 255, 240, 28 );
	teamLabel.SetRect( 640, 255, 70, 28 );
	teamChoice.SetRect( 715, 255, 220, 28 );
	table.SetRect( 270, 295, 730, 380 );
	// P15cz.3: the list's own font, a fifth smaller than the menu's small font, so "Team Deathmatch (Gun game)" fits the Mode column (the row height stays)
	const int tall = (int)( 14 * uiStatic.scaleY );	// P15dc.2: 14 (was 16) for the longer Mode label
	if( !g_FontMgr->GetIFontFromHandle( m_tableFont ) || m_tableFontTall != tall )
	{
		m_tableFont = CFontBuilder( "Trebuchet MS", tall, 500 ).Create();
		m_tableFontTall = tall;
	}
	table.font = m_tableFont;
	note.SetRect( 270, 685, 730, 28 );
}

void CTFJoinServerMenu::Show( void )
{
	g_menu = this;
	ModHooks::SetServerListSink( SinkThunk );
	CMenuFramework::Show();
	m_drops.CloseAll();	// P15bt.1: never a list left open
	{
		tf_team_choice::Choice tc;
		tf_team_choice::FromSaved( EngFuncs::GetCvarString( tf_team_choice::kSavedCvar ), tc );	// P15ca.16: the choice of Create server, or of the last Join
		teamChoice.SelectItem( (int)tc, false );
	}
	LoadLists();
	m_model[TAB_SERVERS].Clear();
	m_tab = TAB_SERVERS;
	m_dirty = true;
	SetTab( TAB_SERVERS );
	if( m_model[TAB_SERVERS].Count() == 0 && !m_refreshing )
		Refresh();
}

void CTFJoinServerMenu::Hide( void )
{
	SaveLists();
	TFHandshake().CancelAll();
	if( ModHooks::GetServerListSink() == SinkThunk )
		ModHooks::SetServerListSink( nullptr );
	m_joining = false;
	m_drops.CloseAll();	// P15bt.1
	CMenuFramework::Hide();
}

bool CTFJoinServerMenu::KeyDown( int key )
{
	if( m_drops.KeyDown( key ))
		return true;
	m_drops.BeforeKey();
	const bool r = CMenuFramework::KeyDown( key );
	m_drops.AfterKey();
	return r;
}

bool CTFJoinServerMenu::KeyUp( int key )
{
	if( m_drops.KeyUp( key ))
		return true;
	m_drops.BeforeKey();
	const bool r = CMenuFramework::KeyUp( key );
	m_drops.AfterKey();
	return r;
}

void CTFJoinServerMenu::Draw( void )
{
	TFHandshake().Frame();
	// the empty note: the refresh is over (5 s, nothing pending) and no row is left
	if( m_tab == TAB_SERVERS && m_refreshing && NowSec() - m_refreshStart > 5.0 && m_model[TAB_SERVERS].Pending() == 0 && TFHandshake().Idle())
	{
		m_refreshing = false;
		if( m_model[TAB_SERVERS].Count() == 0 )
			SetNote( sl::kEmptyText );
	}
	if( m_removedNote > 0 && TFHandshake().Idle())
	{
		SetNote( std::to_string( m_removedNote ) + " removed: not a Tactical Force server (no answer)." );
		m_removedNote = 0;
	}
	CMenuFramework::Draw();
}

void CTFJoinServerMenu::ListFromFile( const char *file, std::vector<ListEntry> &list )
{
	list.clear();
	if( !EngFuncs::FileExists( file, true ))
		return;
	char *afile = (char *)EngFuncs::COM_LoadFile( file );
	char *p = afile;
	while( p )
	{
		char a[128], pr[16];
		if(( p = EngFuncs::COM_ParseFile( p, a, sizeof( a ))) == nullptr )
			break;
		if(( p = EngFuncs::COM_ParseFile( p, pr, sizeof( pr ))) == nullptr )
			break;
		if( !strcmp( pr, "48" ))
			continue;	// legacy protocol
		list.push_back( { a, pr } );
	}
	if( afile )
		EngFuncs::COM_FreeFile( afile );
}

void CTFJoinServerMenu::ListToFile( const char *file, const std::vector<ListEntry> &list )
{
	if( list.empty())
	{
		EngFuncs::DeleteFile( file );
		return;
	}
	std::string s;
	for( const ListEntry &e : list )
		s += e.address + " " + e.prot + "\n";
	EngFuncs::COM_SaveFile( file, s.c_str(), (int)s.size());
}

void CTFJoinServerMenu::LoadLists( void )
{
	ListFromFile( kTabFile[TAB_FAVORITES], m_favorites );
	ListFromFile( kTabFile[TAB_HISTORY], m_history );
}

void CTFJoinServerMenu::SaveLists( void )
{
	ListToFile( kTabFile[TAB_FAVORITES], m_favorites );
	ListToFile( kTabFile[TAB_HISTORY], m_history );
}

bool CTFJoinServerMenu::IsFavorite( const std::string &address )
{
	for( const ListEntry &e : m_favorites )
		if( e.address == address ) return true;
	return false;
}

// a History / Favorites / Add server address: a Pending row (a made-up info string) and a handshake; the real info comes from a query
void CTFJoinServerMenu::AddAddressRow( int tab, const std::string &address )
{
	netadr_t adr;
	if( !EngFuncs::textfuncs.pNetAPI->StringToAdr( (char *)address.c_str(), &adr ))
		return;
	const std::string a = EngFuncs::NET_AdrToString( adr );
	char fake[256];
	snprintf( fake, sizeof( fake ), "\\host\\%s\\gamedir\\%s\\map\\unknown\\numcl\\0\\maxcl\\0", a.c_str(), sl::kGameDir );
	m_model[tab].Found( a.c_str(), fake, sl::IsLanAddress( a.c_str()), 0 );
	m_model[tab].MarkUnconfirmed( a.c_str());
	m_model[tab].SetFavorite( a.c_str(), IsFavorite( a ));
	TFHandshake().Request( adr, DoneThunk, nullptr, false );
	EngFuncs::ClientCmdF( true, "ui_queryserver \"%s\" \"49\"\n", a.c_str());
}

void CTFJoinServerMenu::LoadTabRows( int tab )
{
	m_tabStart = NowSec();
	m_model[tab].Clear();
	for( const ListEntry &e : ListOf( tab ))
		AddAddressRow( tab, e.address );
	m_dirty = true;
}

void CTFJoinServerMenu::SetTab( int tab )
{
	if( tab < 0 || tab >= TAB_COUNT || m_inSetTab )
		return;
	m_inSetTab = true;	// tabs.SetState calls OnTabSwitch, which calls SetTab again
	m_tab = tab;
	tabs.SetState( tab );
	m_inSetTab = false;
	SetNote( "" );
	if( tab != TAB_SERVERS )
		LoadTabRows( tab );
	else if( m_model[TAB_SERVERS].Count() == 0 )
		Refresh();
	table.SetCurrentIndex( 0 );
	m_dirty = true;
	OnSelectionChanged();
}

void CTFJoinServerMenu::Refresh( void )
{
	if( m_tab != TAB_SERVERS )
	{
		LoadTabRows( m_tab );
		return;
	}
	m_refreshStart = NowSec();
	m_refreshing = true;
	SetNote( "" );
	// the rows that were listed are asked again (they stay until their new handshake ends); new servers arrive through the sink
	sl::Model &md = m_model[TAB_SERVERS];
	for( int i = 0; i < md.Count(); i++ )
	{
		netadr_t adr;
		if( EngFuncs::textfuncs.pNetAPI->StringToAdr( (char *)md.At( i ).address.c_str(), &adr ))
			TFHandshake().Request( adr, DoneThunk, nullptr, true );
	}
	EngFuncs::ClientCmd( true, "localservers\n" );	// immediate: a config that waits must not hold the search back
	EngFuncs::ClientCmd( true, "internetservers\n" );
	m_dirty = true;
}

void CTFJoinServerMenu::SetModeFilter( const char *mode )
{
	for( int i = 0; i < (int)(sizeof( kModes ) / sizeof( kModes[0] )); i++ )
		if( !strcmp( kModes[i], mode ))
			modeFilter.SelectItem( i, false );
	m_dirty = true;
}

void CTFJoinServerMenu::SetSort( int column, bool ascend )
{
	table.SetSortingColumn( column, ascend );
	m_sortCol = column;
	m_sortAsc = ascend;
	m_dirty = true;
}

bool CTFJoinServerMenu::Select( const char *address )
{
	Rebuild();
	if( !strcmp( address, "first" ) && !m_view.empty())
	{
		table.SetCurrentIndex( 0 );
		OnSelectionChanged();
		return true;
	}
	for( int i = 0; i < (int)m_view.size(); i++ )
		if( m_model[m_tab].At( m_view[i] ).address == address )
		{
			table.SetCurrentIndex( i );
			OnSelectionChanged();
			return true;
		}
	return false;
}

void CTFJoinServerMenu::OnSelectionChanged( void )
{
	Rebuild();
	const int i = table.GetCurrentIndex();
	const bool sel = i >= 0 && i < (int)m_view.size();
	ApplyTeamRow();
	joinBtn->SetGrayed( !sel );
	infoBtn->SetGrayed( !sel );
	favBtn->SetGrayed( !sel );
	if( !sel )
		return;
	const sl::Row &r = RowAt( i );
	favBtn->szName = r.favorite ? "Unfavorite" : "Favorite";
	if( r.state == sl::RowState::Greyed )
	{
		static char reason[160];
		char cv[24];
		tf_version::Format( CTFHandshakeQueue::ClientVersion(), cv, sizeof( cv ));
		sl::VersionReason( cv, r.verdict, r.answer.accepts, reason, sizeof( reason ));
		SetNote( reason );
	}
	else
		SetNote( "" );
}

void CTFJoinServerMenu::OnFound( netadr_t adr, const char *info )
{
	const std::string a = EngFuncs::NET_AdrToString( adr );
	bool known = false;
	for( int t = 0; t < TAB_COUNT; t++ )
		if( m_model[t].Find( a.c_str()))
		{
			known = true;
			const int ping = (int)(( NowSec() - ( t == TAB_SERVERS ? m_refreshStart : m_tabStart )) * 1000.0 );
			m_model[t].Found( a.c_str(), info, sl::IsLanAddress( a.c_str()), ping < 0 ? 0 : ping );
		}
	if( !known )
	{
		const int ping = (int)(( NowSec() - m_refreshStart ) * 1000.0 );
		if( m_model[TAB_SERVERS].Found( a.c_str(), info, sl::IsLanAddress( a.c_str()), ping < 0 ? 0 : ping ))
		{
			m_model[TAB_SERVERS].SetFavorite( a.c_str(), IsFavorite( a ));
			TFHandshake().Request( adr, DoneThunk, nullptr, true );	// it answered info: a busy timeout is not a missing server
		}
	}
	m_dirty = true;
}

void CTFJoinServerMenu::RemoveFromLists( const std::string &address )
{
	for( std::vector<ListEntry> *l : { &m_favorites, &m_history } )
		for( size_t i = 0; i < l->size(); )
			if(( *l )[i].address == address ) l->erase( l->begin() + i ); else i++;
}

void CTFJoinServerMenu::OnHandshake( netadr_t adr, const CTFHandshakeQueue::Result &r )
{
	const std::string a = EngFuncs::NET_AdrToString( adr );
	const bool answered = r.state == CTFHandshakeQueue::State::Answered;
	for( int t = 0; t < TAB_COUNT; t++ )
	{
		if( !m_model[t].Find( a.c_str()))
			continue;
		m_model[t].Handshake( a.c_str(), answered, r.answer, r.verdict );
		if( !answered && t != TAB_SERVERS )
		{
			// History / Favorites: an entry that gives no answer is removed from the list and from both files (an offline Tactical Force server too)
			RemoveFromLists( a );
			SaveLists();
			m_removedNote++;
		}
	}
	m_dirty = true;
	OnSelectionChanged();
}

void CTFJoinServerMenu::ToggleFavorite( void )
{
	Rebuild();
	const int i = table.GetCurrentIndex();
	if( i < 0 || i >= (int)m_view.size())
		return;
	const std::string a = RowAt( i ).address;
	if( IsFavorite( a ))
	{
		for( size_t k = 0; k < m_favorites.size(); )
			if( m_favorites[k].address == a ) m_favorites.erase( m_favorites.begin() + k ); else k++;
	}
	else
		m_favorites.push_back( { a, "49" } );
	for( int t = 0; t < TAB_COUNT; t++ )
		m_model[t].SetFavorite( a.c_str(), IsFavorite( a ));
	SaveLists();
	m_dirty = true;
	OnSelectionChanged();
}

void CTFJoinServerMenu::ViewInfo( void )
{
	Rebuild();
	const int i = table.GetCurrentIndex();
	if( i < 0 || i >= (int)m_view.size())
		return;
	netadr_t adr;
	if( EngFuncs::textfuncs.pNetAPI->StringToAdr( (char *)RowAt( i ).address.c_str(), &adr ))
		UI_ServerInfo_Menu( adr, RowAt( i ).name.c_str());
}

// Join: ask the server again first (a row of the list may be old)
bool CTFJoinServerMenu::Join( void )
{
	Rebuild();
	const int i = table.GetCurrentIndex();
	if( i < 0 || i >= (int)m_view.size() || m_joining )
	{
		Con_DPrintf( "TFJOIN join refused no-selection" "\n" );
		return false;
	}
	netadr_t adr;
	m_joinAddress = RowAt( i ).address;
	m_joinListed.valid = true;
	m_joinListed.row = RowAt( i );
	if( !EngFuncs::textfuncs.pNetAPI->StringToAdr( (char *)m_joinAddress.c_str(), &adr ))
		return false;
	m_joining = true;
	joinBtn->SetGrayed( true );
	SetNote( "Checking the server..." );
	Con_DPrintf( "TFJOIN join checking %s" "\n", m_joinAddress.c_str());
	TFHandshake().Request( adr, JoinDoneThunk, nullptr, true );
	return true;
}

void CTFJoinServerMenu::OnJoinHandshake( netadr_t adr, const CTFHandshakeQueue::Result &r )
{
	m_joining = false;
	joinBtn->SetGrayed( false );
	const sl::Row *listed = m_model[m_tab].Find( m_joinAddress.c_str());
	// the row may already have been updated or removed by its own handshake (coalesced with this one): judge against the answer that was listed
	sl::Row ref;
	if( listed ) ref = *listed;
	else { ref.state = sl::RowState::Pending; ref.password = false; }
	const bool answered = r.state == CTFHandshakeQueue::State::Answered;
	const sl::JoinCheck check = sl::CheckJoin( m_joinListed.valid ? m_joinListed.row : ref, answered, r.answer, r.verdict );
	SetNote( "" );
	char text[200];
	if( check == sl::JoinCheck::NoAnswer )
	{
		Con_DPrintf( "TFJOIN join refused no-answer" "\n" );
		UI_ShowMessageBox( sl::kNoAnswerText );
	}
#ifdef TF_DEV_TESTS
	else if( check == sl::JoinCheck::NotAccepted && EngFuncs::GetCvarFloat( "tf_dev_join_trust" ) != 0.0f )
	{
		Con_Printf( "TFJOIN join trusted not-accepted (test build)\n" );
		JoinProceed();
		EngFuncs::ClientCmd( false, "wait 500;screenshot\n" );	// the evidence shot of the engine's own refusal (the menu timers stop while a connect runs)
	}
#endif
	else if( check == sl::JoinCheck::NotAccepted )
	{
		char cv[24];
		tf_version::Format( CTFHandshakeQueue::ClientVersion(), cv, sizeof( cv ));
		sl::VersionReason( cv, r.verdict, r.answer.accepts, text, sizeof( text ));
		Con_DPrintf( "TFJOIN join refused not-accepted" "\n" );
		m_changeText = text;
		UI_ShowMessageBox( m_changeText.c_str());
	}
	else if( check == sl::JoinCheck::Changed )
	{
		sl::ChangeText( m_joinListed.valid ? m_joinListed.row : ref, r.answer, text, sizeof( text ));
		m_changeText = text;
		changeBox.SetMessage( m_changeText.c_str());
		Con_DPrintf( "TFJOIN join changed %s" "\n", text );
		changeBox.Show();
	}
	else
		JoinProceed();
}

void CTFJoinServerMenu::JoinProceed( void )
{
	{
		// P15bv.5: a profile with an invalid loadout (over the 10-point budget, ...) cannot join a game (the server would refuse him at connect anyway)
		char why[300];
		if( !LoadoutGateOk( why, sizeof( why )))
		{
			Con_DPrintf( "TFJOIN refused loadout %s\n", why );
			UI_ShowMessageBox( why );
			return;
		}
	}
	if( CL_IsActive() && !m_leaveAsked )
	{
		m_leaveAsked = true;
		leaveBox.Show();
		return;
	}
	m_leaveAsked = false;
	const bool locked = m_joinListed.valid && m_joinListed.row.password;
	if( locked )
	{
		askPassword.Show();
		return;
	}
	Connect( !m_fromConsole );	// P15ca.16: m_fromConsole is only set by the test build (tf_dev_joinserver console 1): the connect is queued behind the rest of the script
}

void CTFJoinServerMenu::PasswordEntered( void )
{
	EngFuncs::CvarSetString( "password", password.GetBuffer());
	password.Clear();
	Connect( !m_fromConsole );
}

void CTFJoinServerMenu::Connect( bool now )
{
	m_leaveAsked = false;
	if( m_joinAddress.empty())
		return;
	{
		char why[300];
		if( !LoadoutGateOk( why, sizeof( why )))	// P15bv.5: the direct paths (history, console) too
		{
			Con_DPrintf( "TFJOIN refused loadout %s\n", why );
			UI_ShowMessageBox( why );
			return;
		}
	}
	// History: the last kHistoryMax servers joined
	bool inHistory = false;
	for( const ListEntry &e : m_history )
		if( e.address == m_joinAddress ) inHistory = true;
	if( !inHistory )
	{
		if( (int)m_history.size() >= kHistoryMax )
			m_history.erase( m_history.begin());
		m_history.push_back( { m_joinAddress, "49" } );
		SaveLists();
	}
	{
		// P15ca.16: the team the server sees: the choice when the joined server is a team game, else Auto
		const bool active = m_joinListed.valid && m_joinListed.row.address == m_joinAddress && tf_team_choice::RowActiveForJoin( m_joinListed.row.state != sl::RowState::Pending, m_joinListed.row.answer.gameplay );
		const tf_team_choice::Choice tc = active ? CurrentTeam() : tf_team_choice::Choice::Auto;
		EngFuncs::CvarSetString( tf_team_choice::kUserInfoKey, tf_team_choice::UserInfoValue( tc ));
		Con_DPrintf( "TFJOIN team=%s active=%d\n", tf_team_choice::LogName( tc ), active ? 1 : 0 );
	}
	Con_DPrintf( "TFJOIN connect %s" "\n", m_joinAddress.c_str());
	EngFuncs::ClientCmdF( now, "connect \"%s\" \"49\"\n", m_joinAddress.c_str());
	UI_ConnectionProgress_Connect( "" );
}

// test build: the engine's connect without the list's handshake (the engine's own refusal message shows with the menu up)
bool CTFJoinServerMenu::RawConnect( const char *address )
{
	if( address && address[0] )
		m_joinAddress = address;
	if( m_joinAddress.empty())
		return false;
	EngFuncs::ClientCmdF( true, "connect \"%s\" \"49\"\n", m_joinAddress.c_str());
	UI_ConnectionProgress_Connect( "" );
	return true;
}

// Add server: a typed address is asked first; no answer: refused and not added
bool CTFJoinServerMenu::AddServer( const char *typed )
{
	std::string a;
	netadr_t adr;
	if( !sl::NormalizeAddress( typed, a ) || !EngFuncs::textfuncs.pNetAPI->StringToAdr( (char *)a.c_str(), &adr ))
	{
		Con_DPrintf( "TFJOIN add refused invalid-address" "\n" );
		UI_ShowMessageBox( "Invalid address" );
		return false;
	}
	m_addTyped = EngFuncs::NET_AdrToString( adr );
	Con_DPrintf( "TFJOIN add checking %s" "\n", m_addTyped.c_str());
	TFHandshake().Request( adr, AddDoneThunk, nullptr, false );
	return true;
}

void CTFJoinServerMenu::OnAddHandshake( netadr_t adr, const CTFHandshakeQueue::Result &r )
{
	if( r.state != CTFHandshakeQueue::State::Answered )
	{
		Con_DPrintf( "TFJOIN add refused no-answer" "\n" );
		UI_ShowMessageBox( sl::kNoAnswerText );
		return;
	}
	if( !IsFavorite( m_addTyped ))
		m_favorites.push_back( { m_addTyped, "49" } );
	SaveLists();
	Con_DPrintf( "TFJOIN add ok %s" "\n", m_addTyped.c_str());
	SetTab( TAB_FAVORITES );
}

std::string CTFJoinServerMenu::State( void )
{
	Rebuild();
	std::string out;
	char buf[512];
	snprintf( buf, sizeof( buf ), "TFJOINSTATE tab=%d rows=%d shown=%d pending=%d removed=%d note=%s%s%s open=%s team=%s", m_tab, m_model[m_tab].Count(), (int)m_view.size(), m_model[m_tab].Pending(),
		m_model[m_tab].Removed(), m_note.empty() ? "none" : "\"", m_note.c_str(), m_note.empty() ? "" : "\"", m_drops.OpenName(), m_teamActive ? tf_team_choice::LogName( CurrentTeam()) : "grey");
	out = buf;
	for( int i = 0; i < (int)m_view.size(); i++ )
	{
		const sl::Row &r = RowAt( i );
		char ver[24] = "...";
		if( r.state != sl::RowState::Pending )
			tf_version::Format( r.answer.version, ver, sizeof( ver ));
		snprintf( buf, sizeof( buf ), "\nTFJOINROW addr=%s name=\"%s\" mode=\"%s\" map=%s version=%s players=%d/%d ping=%d state=%s lan=%d lock=%d fav=%d", r.address.c_str(), r.name.c_str(),
			r.state == sl::RowState::Pending ? "..." : tf_handshake::DisplayLabel( r.answer ), r.map.c_str(), ver, r.players, r.maxPlayers, r.ping,
			r.state == sl::RowState::Pending ? "pending" : ( r.state == sl::RowState::Ok ? "ok" : "greyed" ), r.lan ? 1 : 0, r.password ? 1 : 0, r.favorite ? 1 : 0 );
		out += buf;
	}
	return out;
}

ADD_MENU( menu_tfjoinserverlist, CTFJoinServerMenu, UI_TFJoinServer_Menu );

#ifdef TF_DEV_TESTS
std::string tf_join_server_menu::Dev( const char *action, const char *a, const char *b )
{
	CTFJoinServerMenu *m = menu_tfjoinserverlist;
	if( !m )
		return "refused no-menu";
	const std::string act = action ? action : "", va = a ? a : "", vb = b ? b : "";
	if( act == "open" ) { UI_TFJoinServer_Menu(); return "ok"; }
	if( act == "refresh" ) { m->Refresh(); return "ok"; }
	if( act == "state" ) return "ok\n" + m->State();
	if( act == "tab" ) { m->SetTab( va == "favorites" ? TAB_FAVORITES : ( va == "history" ? TAB_HISTORY : TAB_SERVERS )); return "ok"; }
	if( act == "filter" )
	{
		// the mode name, or an alias without spaces (an evidence config cannot nest quotes): all, bomb, dm, tdm, ffa
		const char *mode = va == "bomb" ? "Bomb defuse" : ( va == "dm" ? "Deathmatch" : ( va == "rounds" ? "Team rounds" : va == "tdm" ? "Team Deathmatch" : ( va == "ffa" ? "Free for all" : ( va == "ghost" ? "Ghost" : ( va == "zombie" ? "Zombie" : ( va == "all" ? "All" : va.c_str()))))));
		m->SetModeFilter( mode );
		return "ok";
	}
	if( act == "sort" )
	{
		static const char *const names[] = { "", "", "name", "mode", "map", "version", "players", "ping" };
		for( int i = COL_NAME; i < COL_COUNT; i++ )
			if( va == names[i] ) { m->SetSort( i, vb != "desc" ); return "ok"; }
		return "refused unknown-column";
	}
	if( act == "team" ) return m->SetTeam( va.c_str()) ? "ok" : "refused bad-team";
	if( act == "select" ) return m->Select( va.c_str()) ? "ok" : "refused not-listed";	// an address, or "first" for the first row shown
	if( act == "join" ) return m->Join() ? "ok" : "refused";
	if( act == "connect" ) return m->RawConnect( va.c_str()) ? "ok" : "refused no-address";
	if( act == "password" ) { m->m_fromConsole = true; m->password.SetBuffer( va.c_str()); m->PasswordEntered(); m->m_fromConsole = false; return "ok"; }
	if( act == "console" ) { m->m_fromConsole = va == "1"; return "ok"; }	// P15ca.16: 1 = the connect of Join is queued, not immediate (an evidence script keeps running)
	if( act == "confirm" ) { m->JoinProceed(); return "ok"; }
	if( act == "add" )
	{
		std::string typed = va;
		std::replace( typed.begin(), typed.end(), '~', ' ' );	// a config cannot nest quotes: ~ stands for a space
		return m->AddServer( typed.c_str()) ? "ok checking" : "refused invalid-address";
	}
	if( act == "favorite" ) { m->ToggleFavorite(); return "ok"; }
	if( act == "click" || act == "escape" )	// P15bt.1: the real dispatch path (cursor move, KeyDown, KeyUp); click <filter|table|empty>
	{
		if( act == "escape" ) { m->KeyDown( K_ESCAPE ); m->KeyUp( K_ESCAPE ); return "ok"; }
		CMenuBaseItem *item = va == "filter" ? (CMenuBaseItem *)&m->modeFilter : ( va == "table" ? (CMenuBaseItem *)&m->table : ( va == "team" ? (CMenuBaseItem *)&m->teamChoice : nullptr ));
		int x, y;
		if( item ) { Point p = item->GetRenderPosition(); Size sz = item->GetRenderSize(); x = p.x + ( va == "table" ? sz.w / 2 : sz.w / 3 ); y = p.y + ( va == "table" ? sz.h / 2 : sz.h / 2 ); }
		else if( va == "empty" ) { x = (int)ScreenWidth - 40; y = (int)ScreenHeight - 40; }
		else return "refused unknown-target";
		UI_MouseMove( x, y );
		m->KeyDown( K_MOUSE1 );
		m->KeyUp( K_MOUSE1 );
		return "ok";
	}
	if( act == "done" ) { m->Hide(); return "ok"; }
	return "refused unknown-action";
}
#endif
