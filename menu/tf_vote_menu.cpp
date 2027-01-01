/*
tf_vote_menu.cpp - Tactical Force P15ca.17: the end-of-match vote screen (menu_amd64.dll, command menu_tfvote_ingame)
Stage 1: up to five big tiles (Default, Team Deathmatch, Free For All, Ghost, Zombie). Stage 2: up to six map tiles with the levelshot when the engine has one. P15cn.1 Team stage: three big tiles
(Rebel, Special Force, Random). P15ck.9 Weather stage: two rows of tiles. After the vote: the winning map (and weather, and the player's team when one was decided).
The screen reads the client cvars tf_vote_state / tf_vote_options (client/tf_map_vote_client.cpp bridges the user message TFVote) and clicks send "tf_vote <n>".
Escape hides the screen; the vote goes on and the next stage reopens it (or tf_vote_menu). It opens only while a game runs. Virtual 1024 x 768 layout like every TF screen.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "keydefs.h"
#include "FontManager.h"
#include "FontRenderer.h"
#include "Framework.h"
#include "Action.h"
#include "tf_menu_style.h"
#include "tf_map_vote.h"
#include "tf_create_server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <algorithm>

namespace st = tf_menu_style;
using tf_map_vote::Stage;

namespace
{
constexpr int kTiles = tf_map_vote::kMaxMapOptions;	// the tiles of the game play and map stages
constexpr int kSlots = tf_map_vote::kMaxStageOptions;	// P15ck.9: the Weather stage has two rows (up to 5 + 6 tiles); P15cz.3: the Play stage up to 5 plays + 10 kind tiles; the widgets are made for the most
constexpr int kPlayW = 280, kPlayH = 290, kPlayGap = 22, kPlayY = 296, kPlayWNarrow = 232, kPlayGapNarrow = 18, kPlayWFive = 196, kPlayGapFive = 8;	// below the intermission scoreboard (the top 150 units)
constexpr int kMapW = 280, kMapH = 206, kMapGapX = 22, kMapGapY = 14, kMapY = 296;
constexpr int kWeatherW = 152, kWeatherH = 138, kWeatherGap = 10, kWeatherRowY0 = 312, kWeatherRowY1 = 506;	// P15ck.9: two rows of tiles, each under its label
constexpr int kKindW = 150, kKindH = 64, kKindGap = 10, kKindY = kPlayY + kPlayH + 12;
constexpr int kOrderH = 56, kOrderY = kKindY + kKindH + 8;	// P15dc.2 (D2.10): the order row (Sequential, Random) under the kind row: y 670..726, above the hint line at 732	// P15cr.5: the Classic / Survivor / Nemesis / Mix tiles under the Zombie tile
constexpr int kBarX = 112, kBarY = 250, kBarW = 800, kBarH = 14;

bool InGameNow( void ) { return CL_IsActive() != 0; }

const char *Describe( int play )
{
	switch( (tf_create_server::GamePlay)play )
	{
	case tf_create_server::GamePlay::Default: return "Rounds: the map sets the mission";
	case tf_create_server::GamePlay::TeamDeathmatch: return "Two teams, first to the kill limit";
	case tf_create_server::GamePlay::FreeForAll: return "Everyone for himself";
	case tf_create_server::GamePlay::Ghost: return "Rounds: the Rebels are ghosts";
	case tf_create_server::GamePlay::Zombie: return "Rounds: survive the zombies";	// P15ci.1
	default: return "";
	}
}

// P15cn.1: the small line under a Team tile (index 0 Rebel, 1 Special Force, 2 Random)
const char *TeamLine( int tile, const std::string &playName )
{
	const bool ghost = playName == tf_create_server::GamePlayName( tf_create_server::GamePlay::Ghost );
	if( tile == 2 )
		return "Placed on the smaller team";
	if( !ghost )
		return "";
	return tile == 0 ? "Invisible, hunted" : "Hunts the ghosts";
}

int PlayIndex( const std::string &name )
{
	for( int i = 0; i < (int)tf_create_server::GamePlay::Count; i++ )
		if( name == tf_create_server::GamePlayName( (tf_create_server::GamePlay)i ))
			return i;
	return -1;
}

class CTFVoteMenu : public CMenuFramework
{
public:
	CTFVoteMenu() : CMenuFramework( "CTFVoteMenu" ) { }
	void Show() override;
	void Hide() override;
	bool KeyDown( int key ) override;
	void Draw() override;

	bool OnClick( int option );			// 1-based; true = sent
	void Close( const char *why );
	std::string StateLine( void ) const;
	void Poll( void );				// the cvars changed: take them
	bool Escape( void );

private:
	void _Init() override;
	void _VidInit() override;
	void Layout( void );				// tiles for the current stage and options
	void Refresh( void );				// texts, frames, bar
	int KindStart( void ) const;			// P15cr.5, P15cz.3: the Play stage with kind rows (Zombie, Team Deathmatch, Free For All): the number of play tiles (the kind tiles follow), else -1
	void PlayPicks( int &playPick, int &kindPick, int &orderPick ) const;	// P15cr.5, P15dc.2: this voter's picks in the Play stage with kinds (1-based, 0 none; the kind within its play's row, the order within its order row)
	void RefreshWeather( int timeCount );		// P15ck.9: the tiles of the Weather stage (the first timeCount are the Time of day row)
	CMenuAction &Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color = 0, unsigned int focus = 0, bool inactive = true, EFontSizes font = QM_SMALLFONT );
	void RestoreRenderWorld( void );
	void Place( CMenuAction &a, int x, int y, int w, int h ) { a.SetRect( x + m_shift, y, w, h ); a.CalcPosition(); a.CalcSizes(); }
	static void CbTile( CMenuBaseItem *s, void *ex );

	CMenuAction m_title, m_context, m_barTrack, m_barFill, m_barText, m_hint;
	CMenuAction m_tile[kSlots], m_pic[kSlots], m_name[kSlots], m_line[kSlots], m_count[kSlots], m_rowLabel[2];
	tf_map_vote::State m_state = { 0, Stage::None, 0.0f, 0, 0, {} };
	int m_seq = -1;
	int m_stateTime = 0;				// uiStatic.realTime when the state arrived
	std::string m_optionsText;
	std::string m_ctx;
	std::vector<std::string> m_options;
	tf_map_vote::PlayRows m_rows;			// P15cz.3: the kind rows of the Play stage (parsed from the context)
	std::string m_playName;				// the current game play named by the context
	int m_shown = 0;				// tiles in use
	bool m_renderWorldOwned = false;
	char m_renderWorldSaved[16] = "";
	int m_shift = 0;
	HFont m_nameFont = 0, m_nameFontSmall = 0;	// P15ci.1: the small one names the tiles when five game plays are offered
	int m_nameFontTall = 0, m_nameFontSmallTall = 0;
	char m_titleText[96] = "", m_ctxText[128] = "", m_barLabel[32] = "", m_hintText[96] = "";
	char m_nameText[kSlots][40] = {}, m_lineText[kSlots][64] = {}, m_countText[kSlots][24] = {};
	char m_picPath[kSlots][96] = {};
	bool m_hasPic[kSlots] = {};
	bool m_hadStage = false;
};

void CTFVoteMenu::CbTile( CMenuBaseItem *s, void *ex )
{
	static_cast<CTFVoteMenu *>( s->Parent())->OnClick( (int)(intptr_t)ex + 1 );
}

CMenuAction &CTFVoteMenu::Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color, unsigned int focus, bool inactive, EFontSizes font )
{
	a.szName = text;
	a.SetRect( x, y, w, h );
	a.SetCharSize( font );
	a.eTextAlignment = QM_CENTER;
	a.colorBase = st::Text();
	a.colorFocus = st::Text();
	a.bIgnoreColorstring = true;
	if( color )
		a.SetBackground( color, focus ? focus : color );
	if( inactive )
		a.iFlags |= QMF_INACTIVE;
	return a;
}

void CTFVoteMenu::_Init()
{
	Mk( m_title, m_titleText, 112, 152, 800, 48, 0, 0, true, QM_BIGFONT );
	m_title.colorBase = st::Amber();
	Mk( m_context, m_ctxText, 12, 202, 1000, 30, 0, 0, true );	// P15cz.3: wide enough for "Team Deathmatch (Gun game)   Time of day: Random   Weather: Random   Your team: Special Force"
	m_context.colorBase = st::Dim();
	Mk( m_barTrack, "", kBarX, kBarY, kBarW, kBarH, st::Graphite(), st::Graphite());
	Mk( m_barFill, "", kBarX, kBarY, kBarW, kBarH, st::TabOn(), st::TabOn());
	Mk( m_barText, m_barLabel, kBarX + kBarW + 8, kBarY - 6, 60, 26, 0, 0, true );
	m_barText.eTextAlignment = QM_LEFT;
	Mk( m_hint, "Click a tile to vote; you can change it until the time is up. Esc hides this screen.", 62, 732, 900, 30, 0, 0, true );
	m_hint.colorBase = st::Dim();
	for( int i = 0; i < kSlots; i++ )
	{
		Mk( m_tile[i], "", 0, 0, kMapW, kMapH, st::Cell(), st::CellFocus(), false );
		m_tile[i].onReleased = CbTile;
		m_tile[i].onReleased.pExtra = (void *)(intptr_t)i;
		Mk( m_pic[i], "", 0, 0, 10, 10 );
		Mk( m_name[i], m_nameText[i], 0, 0, 100, 40, 0, 0, true, QM_BIGFONT );
		Mk( m_line[i], m_lineText[i], 0, 0, 100, 30 );
		m_line[i].colorBase = st::Dim();
		Mk( m_count[i], m_countText[i], 0, 0, 100, 30 );
		m_count[i].colorBase = st::Amber();
	}
	for( int r = 0; r < 2; r++ )
	{
		Mk( m_rowLabel[r], r ? "Weather" : "Time of day", 0, 0, 400, 26 );
		m_rowLabel[r].eTextAlignment = QM_LEFT;
		m_rowLabel[r].colorBase = st::Amber();
		m_rowLabel[r].SetVisibility( false );
	}
	AddItem( m_title ); AddItem( m_context ); AddItem( m_barTrack ); AddItem( m_barFill ); AddItem( m_barText ); AddItem( m_hint ); AddItem( m_rowLabel[0] ); AddItem( m_rowLabel[1] );
	for( int i = 0; i < kSlots; i++ )
	{
		AddItem( m_tile[i] ); AddItem( m_pic[i] ); AddItem( m_name[i] ); AddItem( m_line[i] ); AddItem( m_count[i] );
	}
}

void CTFVoteMenu::_VidInit()
{
	if( m_renderWorldOwned && !InGameNow())
		RestoreRenderWorld();
	int shift = ( uiStatic.width - 1024 ) / 2;	// the layout is 1024 wide: centred on a wider window
	if( shift < 0 )
		shift = 0;
	for( int i = 0; i < ItemCount(); i++ )
		GetItemByIndex( i )->pos.x += shift - m_shift;
	m_shift = shift;
	// the tile names use their own font: the big menu font is too wide for "Team Deathmatch" in a tile (the menu has only three fixed sizes)
	const int tall = (int)( 27 * uiStatic.scaleY );
	if( !g_FontMgr->GetIFontFromHandle( m_nameFont ) || m_nameFontTall != tall )
	{
		m_nameFont = CFontBuilder( "Trebuchet MS", tall, 500 ).Create();
		m_nameFontTall = tall;
	}
	const int small = (int)( 21 * uiStatic.scaleY );
	if( !g_FontMgr->GetIFontFromHandle( m_nameFontSmall ) || m_nameFontSmallTall != small )
	{
		m_nameFontSmall = CFontBuilder( "Trebuchet MS", small, 500 ).Create();
		m_nameFontSmallTall = small;
	}
	for( int i = 0; i < kSlots; i++ )
	{
		m_name[i].font = m_nameFont;
		m_name[i].charSize = 27;
	}
}

void CTFVoteMenu::RestoreRenderWorld( void )
{
	if( !m_renderWorldOwned )
		return;
	EngFuncs::CvarSetString( "ui_renderworld", m_renderWorldSaved );
	m_renderWorldOwned = false;
}

void CTFVoteMenu::Show()
{
	if( !InGameNow())
		return;
	if( !m_renderWorldOwned )
	{
		snprintf( m_renderWorldSaved, sizeof( m_renderWorldSaved ), "%s", EngFuncs::GetCvarString( "ui_renderworld" ));	// the game is drawn behind the screen; Hide puts the user's value back
		EngFuncs::CvarSetString( "ui_renderworld", "1" );
		m_renderWorldOwned = true;
	}
	m_seq = -1;	// take the current state at once
	CMenuFramework::Show();
	Poll();
	Con_DPrintf( "TFVOTEMENU open stage=%s options=%d\n", tf_map_vote::StageName( m_state.stage ), (int)m_options.size());
}

void CTFVoteMenu::Hide()
{
	RestoreRenderWorld();
	CMenuFramework::Hide();
}

void CTFVoteMenu::Close( const char *why )
{
	Con_DPrintf( "TFVOTEMENU close why=%s\n", why );
	Hide();
}

bool CTFVoteMenu::Escape( void )
{
	Close( "escape" );
	return true;
}

bool CTFVoteMenu::KeyDown( int key )
{
	if( UI::Key::IsEscape( key ))
		return Escape();
	return CMenuFramework::KeyDown( key );
}

bool CTFVoteMenu::OnClick( int option )
{
	if( !tf_map_vote::IsVoteStage( m_state.stage ) || option < 1 || option > (int)m_options.size())
		return false;
	Con_DPrintf( "TFVOTEMENU click option=%d\n", option );
	char cmd[32];
	snprintf( cmd, sizeof( cmd ), "tf_vote %d\n", option );
	EngFuncs::ClientCmd( false, cmd );
	return true;
}

void CTFVoteMenu::Poll( void )
{
	tf_map_vote::State s;
	if( !tf_map_vote::ParseStateText( EngFuncs::GetCvarString( "tf_vote_state" ), s ))
		return;
	if( s.seq == m_seq )
		return;
	m_seq = s.seq;
	if( !tf_map_vote::IsScreenStage( s.stage ))
	{
		m_state = s;
		if( IsVisible())
			Close( "end" );	// the level changed or the vote is over
		return;
	}
	m_state = s;
	m_stateTime = uiStatic.realTime;
	const char *opts = EngFuncs::GetCvarString( "tf_vote_options" );
	if( m_optionsText != opts )
	{
		m_optionsText = opts;
		std::vector<std::string> all = tf_map_vote::SplitOptions( opts );
		m_ctx = all.empty() ? "" : all[0];
		m_options.assign( all.begin() + ( all.empty() ? 0 : 1 ), all.end());
		if( !tf_map_vote::ParsePlayRows( m_ctx, (int)m_options.size(), m_options, m_playName, m_rows ))
			m_rows = tf_map_vote::PlayRows();	// a bad context: no kind row
	}
	Layout();
	Refresh();
}

int CTFVoteMenu::KindStart( void ) const
{
	if( m_state.stage != Stage::Play )
		return -1;
	return m_rows.n > 0 && m_rows.playCount >= 0 && m_rows.playCount <= (int)m_options.size() ? m_rows.playCount : -1;
}

void CTFVoteMenu::PlayPicks( int &playPick, int &kindPick, int &orderPick ) const
{
	tf_map_vote::UnpackPlayVote( (unsigned char)m_state.myVote, playPick, kindPick, orderPick );
}

void CTFVoteMenu::Layout( void )
{
	const bool weather = m_state.stage == Stage::Weather;
	const int kindStart = KindStart();
	const bool kinds = kindStart >= 0;
	const int n = std::min( (int)m_options.size(), weather || kinds ? kSlots : kTiles );
	const int np = kinds ? kindStart : n;	// the big tiles of the Play stage (the kind tiles are small)
	int playPick = 0, kindPick = 0, orderPick = 0;
	if( kinds )
		PlayPicks( playPick, kindPick, orderPick );
	const int totalKinds = kinds ? tf_map_vote::TotalKinds( m_rows ) : 0;	// P15dc.2: the order tiles follow the kind tiles
	m_shown = n;
	const bool team = m_state.stage == Stage::Team;	// P15cn.1: three big tiles, laid out like the game play stage
	const bool play = m_state.stage == Stage::Play || team;
	const bool show = m_state.stage == Stage::Show;
	const bool five = ( play && np > 4 ) || weather;	// P15ci.1: five tiles of 196 units: "Team Deathmatch" needs the smaller font; P15ck.9: "Thunderstorm" in a 152 unit tile too
	std::string wmap;
	int timeCount = 0;
	if( weather && !tf_map_vote::ParseWeatherContext( m_ctx, wmap, timeCount ))
		timeCount = std::min( 1, n );	// a bad context: everything in one row
	timeCount = std::min( timeCount, n );
	for( int r = 0; r < 2; r++ )
	{
		const int rowY = r ? kWeatherRowY1 : kWeatherRowY0;
		Place( m_rowLabel[r], 40, rowY - 30, 400, 26 );
		m_rowLabel[r].SetVisibility( weather && ( r == 0 ? timeCount > 0 : n > timeCount ));
	}
	for( int i = 0; i < kSlots; i++ )
	{
		m_name[i].font = five ? m_nameFontSmall : m_nameFont;
		m_name[i].charSize = five ? 21 : 27;
		const bool on = i < n;
		int x = 0, y = 0, w = 0, h = 0;
		const bool orderTile = kinds && i >= np + totalKinds;	// P15dc.2: the order row (Sequential, Random)
		const bool kindTile = kinds && i >= np && !orderTile;	// P15cr.5
		const int kindRow = kindTile ? tf_map_vote::RowOfKind( m_rows, i - np ) : -1;	// P15cz.3: the row this kind tile belongs to
		const int orderRow = orderTile ? tf_map_vote::OrderRowOfPos( m_rows, i - np ) : -1;
		const tf_map_vote::PlayRow row = kindRow >= 0 ? m_rows.row[kindRow] : ( orderRow >= 0 ? m_rows.order[orderRow] : tf_map_vote::PlayRow{ -1, 1, 0 } );
		if( kindTile || orderTile )
		{
			// the second row, centred under its play's tile (Zombie, Team Deathmatch or Free For All; kept inside the screen), shown once this voter picked that play
			const int pw = np > 4 ? kPlayWFive : ( np > 3 ? kPlayWNarrow : kPlayW );
			const int gap = np > 4 ? kPlayGapFive : ( np > 3 ? kPlayGapNarrow : kPlayGap );
			const int totalPlay = np * pw + ( np - 1 ) * gap;
			const int zx = ( 1024 - totalPlay ) / 2 + std::max( row.playOption, 0 ) * ( pw + gap ) + pw / 2;
			const int nk = std::max( 1, row.kindCount );	// P15cs.5, P15cz.3: the kinds of this row
			const int rowW = nk * kKindW + ( nk - 1 ) * kKindGap;
			const int x0 = std::max( 6, std::min( zx - rowW / 2, 1024 - rowW - 6 ));
			w = kKindW; h = orderTile ? kOrderH : kKindH;
			x = x0 + ( i - np - row.firstKind ) * ( kKindW + kKindGap );
			y = orderTile ? kOrderY : kKindY;
		}
		else if( weather )
		{
			// two rows: Time of day (the first timeCount options), then Weather; the tiles of a row are centred
			const int row = i < timeCount ? 0 : 1;
			const int inRow = row ? n - timeCount : timeCount;
			const int col = row ? i - timeCount : i;
			w = kWeatherW; h = kWeatherH;
			const int total = std::max( inRow, 1 ) * kWeatherW + ( std::max( inRow, 1 ) - 1 ) * kWeatherGap;
			x = ( 1024 - total ) / 2 + col * ( kWeatherW + kWeatherGap );
			y = row ? kWeatherRowY1 : kWeatherRowY0;
		}
		else if( play )
		{
			const int pw = np > 4 ? kPlayWFive : ( np > 3 ? kPlayWNarrow : kPlayW );	// P15cf.2: four tiles must fit the 1024 units; P15ci.1: and five
			const int gap = np > 4 ? kPlayGapFive : ( np > 3 ? kPlayGapNarrow : kPlayGap );
			w = pw; h = kPlayH;
			const int total = np * pw + ( np - 1 ) * gap;
			x = ( 1024 - total ) / 2 + i * ( pw + gap );
			y = kPlayY;
		}
		else if( show )
		{
			w = 420; h = 330;	// the winner only, large
			x = ( 1024 - w ) / 2;
			y = 290;
		}
		else
		{
			w = kMapW; h = kMapH;
			const int cols = n <= 3 ? n : 3;
			const int total = cols * kMapW + ( cols - 1 ) * kMapGapX;
			x = ( 1024 - total ) / 2 + ( i % 3 ) * ( kMapW + kMapGapX );
			y = kMapY + ( i / 3 ) * ( kMapH + kMapGapY );
		}
		// P15dc.2: an order tile shows once this voter picked its play and a Gun game or Random kind in that play's kind row
		const bool orderShown = orderTile && orderRow >= 0 && playPick == row.playOption + 1 && ( kindPick == (int)tf_deathmatch_type::DeathmatchType::GunGame + 1 || kindPick == (int)tf_deathmatch_type::DeathmatchType::Random + 1 );
		const bool visible = on && ( !show || i == m_state.winner - 1 ) && ( !kindTile || ( kindRow >= 0 && playPick == row.playOption + 1 )) && ( !orderTile || orderShown );
		const int picH = ( play || weather ) ? 0 : ( show ? 190 : 90 );
		const int nameY = orderTile ? y + 3 : ( kindTile ? y + 8 : y + ( weather ? 40 : play ? 56 : ( show ? 206 : 100 )));
		const int lineY = nameY + ( play ? 66 : ( show ? 46 : 40 ));
		Place( m_tile[i], x, y, w, h );
		Place( m_pic[i], x + 8, y + 6, w - 16, picH );
		Place( m_name[i], x, nameY, w, 38 );
		Place( m_line[i], x + 10, lineY, w - 20, play ? 90 : 26 );
		Place( m_count[i], x, y + h - ( orderTile ? 28 : ( kindTile ? 28 : ( play ? 40 : 36 ))), w, 26 );
		if( kindTile || orderTile )
		{
			m_name[i].font = m_nameFontSmall;
			m_name[i].charSize = 21;
		}
		m_tile[i].SetVisibility( visible );
		m_pic[i].SetVisibility( visible && picH > 0 && m_hasPic[i] );
		m_name[i].SetVisibility( visible );
		m_line[i].SetVisibility( visible && !weather );
		m_count[i].SetVisibility( visible );
	}
}

void CTFVoteMenu::Refresh( void )
{
	m_hint.szName = "Click a tile to vote; you can change it until the time is up. Esc hides this screen.";
	const bool team = m_state.stage == Stage::Team;
	const bool play = m_state.stage == Stage::Play;
	const bool show = m_state.stage == Stage::Show;
	const bool weather = m_state.stage == Stage::Weather;
	std::string yourTeam;	// P15cn.1: the Show context may end with "^<team label>" (the team decided for this player)
	std::string playLabel;	// P15cr.5: and, before it, "~Zombie (Survivor)" (a voted Zombie type; a weather result)
	const std::string ctx = show ? tf_map_vote::SplitPlayLabel( tf_map_vote::SplitYourTeam( m_ctx, yourTeam ), playLabel ) : m_ctx;
	const int kindStart = KindStart();
	int playPick = 0, kindPick = 0, orderPick = 0;
	if( kindStart >= 0 )
		PlayPicks( playPick, kindPick, orderPick );
	const std::string teamText = yourTeam.empty() ? "" : "   Your team: " + yourTeam;
	std::string showMap, showTime, showKind;
	const bool showWeather = show && tf_map_vote::ParseWeatherShowContext( ctx, showMap, showTime, showKind );	// P15ck.9: the result shows the map and the weather together
	if( weather )
	{
		std::string map;
		int timeCount = 0;
		tf_map_vote::ParseWeatherContext( m_ctx, map, timeCount );
		snprintf( m_titleText, sizeof( m_titleText ), "Vote: weather" );
		snprintf( m_ctxText, sizeof( m_ctxText ), "Time of day and weather on %s", map.c_str());
		RefreshWeather( timeCount );
		Layout();
		return;
	}
	std::string teamPlay;	// the game play name of the Team stage context
	if( team )
	{
		std::string teamMap;
		tf_map_vote::ParseTeamContext( m_ctx, teamMap, teamPlay );
		snprintf( m_titleText, sizeof( m_titleText ), "Vote: your team" );
		snprintf( m_ctxText, sizeof( m_ctxText ), "Your team on %s (%s)", teamMap.c_str(), teamPlay.c_str());
	}
	else if( play )
	{
		snprintf( m_titleText, sizeof( m_titleText ), "Vote: next game play" );
		snprintf( m_ctxText, sizeof( m_ctxText ), "What do we play next?" );
		if( kindStart >= 0 && kindPick == 0 )
		{
			for( int i = 0; i < kindStart; i++ )
				if( playPick == i + 1 && tf_map_vote::RowOfPlay( m_rows, i ) >= 0 )
				{
					if( m_options[i] == tf_create_server::GamePlayName( tf_create_server::GamePlay::Zombie ))
						snprintf( m_hintText, sizeof( m_hintText ), "Zombie: pick Classic, Survivor, Nemesis or Mix (no pick counts for Mix)." );
					else	// P15cz.3: Team Deathmatch and Free For All
						snprintf( m_hintText, sizeof( m_hintText ), "%s: pick Default, Gun game or Random (no pick counts for Random).", m_options[i].c_str());
					m_hint.szName = m_hintText;
				}
		}
		else if( kindStart >= 0 && orderPick == 0 && playPick > 0 && tf_map_vote::OrderRowOfPlay( m_rows, playPick - 1 ) >= 0
			&& ( kindPick == (int)tf_deathmatch_type::DeathmatchType::GunGame + 1 || kindPick == (int)tf_deathmatch_type::DeathmatchType::Random + 1 ))
		{
			snprintf( m_hintText, sizeof( m_hintText ), "Weapon order: pick Sequential or Random (no pick counts for Random)." );	// P15dc.2 (D2.10)
			m_hint.szName = m_hintText;
		}
	}
	else if( showWeather )
	{
		const int w = m_state.winner - 1;
		snprintf( m_titleText, sizeof( m_titleText ), "Next: %s", w >= 0 && w < (int)m_options.size() ? m_options[w].c_str() : "?" );
		snprintf( m_ctxText, sizeof( m_ctxText ), "%s%sTime of day: %s   Weather: %s%s", playLabel.c_str(), playLabel.empty() ? "" : "   ", showTime.c_str(), showKind.c_str(), teamText.c_str());
	}
	else if( show )
	{
		const int w = m_state.winner - 1;
		snprintf( m_titleText, sizeof( m_titleText ), "Next: %s", w >= 0 && w < (int)m_options.size() ? m_options[w].c_str() : "?" );
		snprintf( m_ctxText, sizeof( m_ctxText ), "%s%s", ctx.c_str(), teamText.c_str());
	}
	else
	{
		snprintf( m_titleText, sizeof( m_titleText ), "Vote: next map" );
		snprintf( m_ctxText, sizeof( m_ctxText ), "%s", m_ctx.c_str());
	}
	for( int i = 0; i < m_shown; i++ )
	{
		const int count = i < (int)m_state.counts.size() ? m_state.counts[i] : 0;
		snprintf( m_nameText[i], sizeof( m_nameText[i] ), "%s", m_options[i].c_str());
		m_lineText[i][0] = '\0';
		m_hasPic[i] = false;
		if( team )
			snprintf( m_lineText[i], sizeof( m_lineText[i] ), "%s", TeamLine( i, teamPlay ));
		else if( play )
		{
			const int p = kindStart >= 0 && i >= kindStart ? -1 : PlayIndex( m_options[i] );	// P15cz.3: a kind tile called "Default" is not the Default play: no description
			snprintf( m_lineText[i], sizeof( m_lineText[i] ), "%s", p >= 0 ? Describe( p ) : "" );
		}
		else
		{
			if( showWeather )
				snprintf( m_lineText[i], sizeof( m_lineText[i] ), "%s, %s", showTime.c_str(), showKind.c_str());
			else if( PlayIndex( ctx ) == (int)tf_create_server::GamePlay::Default || PlayIndex( ctx ) == (int)tf_create_server::GamePlay::Ghost )	// P15cf.2: Ghost plays the same missions
				snprintf( m_lineText[i], sizeof( m_lineText[i] ), "%s", tf_create_server::DefaultPlayLabel( tf_create_server::DefaultPlayFor( m_options[i].c_str())));
			else
			{
				// P15dc.2: a voted label with an order ("Free For All (Random, Sequential order)", 39 characters) does not fit a map tile: the tile shows the part in the brackets, the header above it the whole label
				const size_t open = ctx.find( " (" );
				if( ctx.size() > 26 && open != std::string::npos && ctx.back() == ')' )
					snprintf( m_lineText[i], sizeof( m_lineText[i] ), "%s", ctx.substr( open + 2, ctx.size() - open - 3 ).c_str());
				else
					snprintf( m_lineText[i], sizeof( m_lineText[i] ), "%s", ctx.c_str());
			}
			static const char *exts[] = { "tga", "bmp", "png", "jpg" };
			for( const char *e : exts )
			{
				char p[96];
				snprintf( p, sizeof( p ), "levelshots/%s.%s", m_options[i].c_str(), e );
				if( EngFuncs::FileExists( p, false ))
				{
					snprintf( m_picPath[i], sizeof( m_picPath[i] ), "%s", p );
					m_hasPic[i] = true;
					break;
				}
			}
			if( m_hasPic[i] )
				m_pic[i].SetBackground( m_picPath[i], PackRGBA( 255, 255, 255, 255 ));
		}
		if( show )
			snprintf( m_countText[i], sizeof( m_countText[i] ), "%s", "" );
		else
			snprintf( m_countText[i], sizeof( m_countText[i] ), "%d vote%s", count, count == 1 ? "" : "s" );
		bool mine = m_state.myVote == i + 1 && !show;
		if( kindStart >= 0 )	// P15cr.5, P15dc.2: the play pick, the kind pick (within its row) and the order pick (within its row) are packed in myVote
		{
			const int pos = i - kindStart;
			const int kr = i < kindStart ? -1 : tf_map_vote::RowOfKind( m_rows, pos ), orow = i < kindStart ? -1 : tf_map_vote::OrderRowOfPos( m_rows, pos );
			if( i < kindStart ) mine = playPick == i + 1;
			else if( kr >= 0 ) mine = playPick == m_rows.row[kr].playOption + 1 && kindPick == pos - m_rows.row[kr].firstKind + 1;
			else if( orow >= 0 ) mine = playPick == m_rows.order[orow].playOption + 1 && orderPick == pos - m_rows.order[orow].firstKind + 1;
			else mine = false;
		}
		const bool won = show && m_state.winner == i + 1;
		m_tile[i].bDrawStroke = mine || won;
		m_tile[i].colorStroke = won ? st::Good() : st::Amber();
		m_tile[i].iStrokeWidth = ( mine || won ) ? 4 : 0;
		m_tile[i].SetBackground( mine ? st::CellInLoadout() : st::Cell(), mine ? st::CellInLoadout() : st::CellFocus());
		if( show )
			m_tile[i].iFlags |= QMF_INACTIVE;
		else
			m_tile[i].iFlags &= ~QMF_INACTIVE;
	}
	Layout();	// the pictures are known now
}

void CTFVoteMenu::RefreshWeather( int timeCount )
{
	int timePick = 0, kindPick = 0;
	tf_map_vote::UnpackWeatherVote( (unsigned char)m_state.myVote, timePick, kindPick );
	timeCount = std::max( 0, std::min( timeCount, m_shown ));
	for( int i = 0; i < m_shown; i++ )
	{
		const int count = i < (int)m_state.counts.size() ? m_state.counts[i] : 0;
		const bool timeRow = i < timeCount;
		const int idx = timeRow ? i : i - timeCount;	// the tile's place in its row
		const int pick = timeRow ? timePick : kindPick;	// 0 = none yet: Random (the first tile) is highlighted then
		const bool mine = pick == 0 ? idx == 0 : pick == idx + 1;
		snprintf( m_nameText[i], sizeof( m_nameText[i] ), "%s", m_options[i].c_str());
		m_lineText[i][0] = '\0';
		m_hasPic[i] = false;
		snprintf( m_countText[i], sizeof( m_countText[i] ), "%d vote%s", count, count == 1 ? "" : "s" );
		m_tile[i].bDrawStroke = mine;
		m_tile[i].colorStroke = st::Amber();
		m_tile[i].iStrokeWidth = mine ? 4 : 0;
		m_tile[i].SetBackground( mine ? st::CellInLoadout() : st::Cell(), mine ? st::CellInLoadout() : st::CellFocus());
		m_tile[i].iFlags &= ~QMF_INACTIVE;
	}
}

void CTFVoteMenu::Draw()
{
	if( m_renderWorldOwned && !InGameNow())
	{
		Close( "end" );
		return;
	}
	Poll();
	// the countdown: the seconds left when the state arrived minus the time since
	float left = m_state.secondsLeft - ( uiStatic.realTime - m_stateTime ) / 1000.0f;
	if( left < 0.0f ) left = 0.0f;
	float len = tf_map_vote::kShowSeconds;
	switch( m_state.stage )
	{
	case Stage::Play: len = tf_map_vote::kPlaySeconds; break;
	case Stage::Map: len = tf_map_vote::kMapSeconds; break;
	case Stage::Team: len = tf_map_vote::kTeamSeconds; break;
	case Stage::Weather: len = tf_map_vote::kWeatherSeconds; break;
	default: break;
	}
	float f = left / len;
	if( f > 1.0f ) f = 1.0f;
	int w = (int)( kBarW * f );
	if( w < 1 ) w = 1;
	m_barFill.size.w = w;
	m_barFill.CalcSizes();
	snprintf( m_barLabel, sizeof( m_barLabel ), "%d s", (int)( left + 0.99f ));
	CMenuFramework::Draw();
}

std::string CTFVoteMenu::StateLine( void ) const
{
	std::string s = "TFVOTEMENUSTATE visible=" + std::string( IsVisible() ? "1" : "0" ) + " stage=" + tf_map_vote::StageName( m_state.stage ) + " seq=" + std::to_string( m_seq )
		+ " title=\"" + m_titleText + "\" context=\"" + m_ctxText + "\" myVote=" + std::to_string( m_state.myVote ) + " winner=" + std::to_string( m_state.winner ) + " tiles=";
	for( int i = 0; i < m_shown; i++ )
		s += ( i ? "|" : "" ) + std::string( m_nameText[i] ) + "[" + m_lineText[i] + "," + m_countText[i] + ( m_hasPic[i] ? ",pic" : "" ) + ( m_tile[i].iFlags & QMF_HIDDEN ? ",hidden" : "" ) + "]";
	s += std::string( " hint=\"" ) + ( m_hint.szName ? m_hint.szName : "" ) + "\"";
	return s;
}
}

ADD_MENU( menu_tfvote_ingame, CTFVoteMenu, UI_TFVote_Menu );

#ifdef TF_DEV_TESTS
// Test build only: tf_dev_mapvote_menu <open|state|click n|escape> drives the screen without a mouse through the handlers the widgets call.
static void TFDevMapVoteMenu_f( void )
{
	const char *a = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	CTFVoteMenu *m = menu_tfvote_ingame;
	if( !m )
		return;
	if( !strcmp( a, "open" ))
		m->Show();
	else if( !strcmp( a, "click" ))
		Con_Printf( "TFMENU mapvote click %s\n", m->OnClick( EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : 0 ) ? "ok" : "refused" );
	else if( !strcmp( a, "escape" ))
		m->Escape();
	else if( strcmp( a, "state" ))
	{
		Con_Printf( "tf_dev_mapvote_menu <open|state|click n|escape>\n" );
		return;
	}
	m->Poll();
	Con_Printf( "%s\n", m->StateLine().c_str());
}
ADD_COMMAND( tf_dev_mapvote_menu, TFDevMapVoteMenu_f );
#endif
