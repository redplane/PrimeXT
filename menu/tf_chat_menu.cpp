/*
tf_chat_menu.cpp - Tactical Force P15co.1: the in-game chat box (menu_amd64.dll, command menu_tfchat_ingame)
A small box bottom-left over the running game (ui_renderworld 1: the game, the HUD and the round go on, the mouse cursor is free): the "To: Everyone / To: Teammates" button, the text field
(up to 127 Latin characters), the counter and the help line. P15co.2 adds the history above them: a "History" row with the All / Team only buttons and the list of the lines this
player received on the map (the client cvar tf_chat_history, game_shared/tf_chat_bridge.h), with a time column, wrapped text, the mouse wheel and a scroll bar.
P15co.3 adds the "Players and mute" button (a panel beside the history: every connected player from the cvar tf_chat_roster with a Mute / Muted button) and the name click (a click on a sender's name in
the history opens a bar: name, relation, Mute / Unmute / Cancel); both run the client commands tf_chat_mute <chatId> and tf_chat_unmute <chatId>.
The screen reads the client cvar tf_chat_state (channel to open on, whether Teammates is allowed, the filter: client/tf_chat_client.cpp)
and answers with tf_chat_input + the commands tf_chat_send <channel>, tf_chat_filter <all|team> and tf_chat_closed <channel>. It types text only: every key but the mouse goes to the field, so the player stops moving and shooting.
Enter sends (the key-down is consumed here and the binding tf_chat has no key-up, so no shot is fired), Esc closes, Tab switches the channel. Virtual 1024 x 768 layout, anchored bottom-left.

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
#include "Field.h"
#include "tf_menu_style.h"
#include "tf_chat.h"
#include "tf_chat_bridge.h"
#include "tf_chat_history.h"
#include "Scissor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace st = tf_menu_style;

namespace
{
constexpr int kPanelX = 20, kPanelY = 322, kPanelW = 546, kPanelH = 358;
constexpr int kHeadY = 330, kHeadH = 26, kLabelX = 32, kLabelW = 96, kAllX = 130, kAllW = 56, kTeamX = 192, kTeamW = 104;	// the "History" row
constexpr int kListX = 32, kListY = 362, kListW = 522, kListH = 230;	// the history list (virtual 1024 x 768; about 280 px at 1600 x 900, as the mock-up)
constexpr int kPlayersBtnX = 308, kPlayersBtnW = 246;	// the "Players and mute (n muted)" button, right of Team only
constexpr int kPlayersX = 576, kPlayersW = 300;			// the players panel beside the history box (same top and bottom)
constexpr int kBarH = 30, kBarNameX = 36, kBarNameW = 150, kBarNoteX = 190, kBarNoteW = 200, kBarActX = 398, kBarActW = 84, kBarCancelX = 488, kBarCancelW = 62;	// the name bar at the bottom of the list
constexpr int kRowY = 606, kRowH = 32, kToX = 32, kToW = 134, kFieldX = 174, kFieldW = 304, kCountX = 484, kCountW = 70, kHelpY = 646, kHelpH = 24;

constexpr int kUiChar = 16;

bool InGameNow( void ) { return CL_IsActive() != 0; }

// the field drops every character the chat refuses (non-Latin, control codes), typed or pasted; Ctrl-A / C / E / V keep their editing meaning
class CTFChatField : public CMenuField
{
public:
	void Char( int key ) override
	{
		if( key == 1 || key == 3 || key == 5 || key == 22 )
		{
			CMenuField::Char( key );
			return;
		}
		if( !tf_chat::AcceptChar( key ))
			return;
		CMenuField::Char( key );
	}
};

// the history list: the decoded records wrapped into rows, drawn with a time column, a scroll bar and the wheel. Pure rules (wrap, scroll) are in game_shared/tf_chat_history.h.
class CTFChatHistoryView : public CMenuBaseItem
{
public:
	CTFChatHistoryView() { iFlags |= QMF_INACTIVE; }
	void VidInit( void ) override;
	void Draw( void ) override;

	// a new set of records (the filtered history, oldest first); reset = the box opened or the filter changed: back to the newest line
	void SetRecords( const std::vector<tf_chat_bridge::Record> &recs, bool reset );
	void SetFilterTeam( bool team ) { m_filterTeam = team; }
	void Wheel( int notches ) { m_scroll.Wheel( notches ); }
	bool MouseDown( void );		// a click on the scroll bar; true = taken
	bool CursorOver( void ) const { return UI_CursorInRect( m_scPos, m_scSize ); }
	void PollDrag( void );
	void Scroll( int rows ) { m_scroll.SetOffset( m_scroll.offset + rows ); }
	std::string Describe( void ) const;
	int Count( void ) const { return (int)m_recs.size(); }
	const tf_chat_bridge::Record *RecordAt( int i ) const { return i >= 0 && i < (int)m_recs.size() ? &m_recs[i] : nullptr; }
	const tf_chat_bridge::Record *NameUnderCursor( void ) const;	// the record whose sender name the cursor is over (player lines only)
	void SetHeight( int virtualH );	// the list is shorter while the name bar is up
	const tf_chat_history::ScrollView &Scroll( void ) const { return m_scroll; }
	void Rewrap( void );

private:
	enum FontKind { kRegular = 0, kBold = 1, kItalic = 2 };
	struct Span { int end; FontKind font; unsigned int color; };
	struct Rec { std::string full; std::vector<Span> spans; int firstRow, rows; int breaks[16]; };
	struct Row { int rec; int start, end; bool first; };
	struct Ctx { const CTFChatHistoryView *view; const Rec *rec; };
	static int WidthOf( const char *s, int n, void *ctx );
	int PieceWidth( FontKind f, const std::string &piece ) const;
	void BuildRec( const tf_chat_bridge::Record &r, Rec &out ) const;
	int VisibleRows( void ) const;
	int RowH( void ) const { return (int)( kRowVirtual * uiStatic.scaleY ); }
	void Geometry( int &trackX, int &trackY, int &trackW, int &trackH ) const;

	static constexpr int kRowVirtual = 20;	// virtual px per row
	static constexpr int kTextTall = 14, kTimeTall = 12;
	std::vector<tf_chat_bridge::Record> m_recs;
	std::vector<Rec> m_layout;
	std::vector<Row> m_rows;
	struct NameRect { int x, y, w, h, rec; };
	mutable std::vector<NameRect> m_names;	// the sender names drawn this frame (clickable)
	tf_chat_history::ScrollView m_scroll;
	HFont m_font[3] = { 0, 0, 0 }, m_timeFont = 0;
	int m_fontTall = 0, m_fontMade[3] = { 0, 0, 0 }, m_timeTall = 0, m_timeColW = 0, m_textW = 0;
	bool m_filterTeam = false, m_dragging = false;
	int m_dragGrab = 0;
	int m_lastSeq = 0;
};

HFont MakeFont( HFont old, int &oldTall, int tall, int weight, int flags )
{
	if( !g_FontMgr->GetIFontFromHandle( old ) || oldTall != tall )
	{
		old = CFontBuilder( "Trebuchet MS", tall, weight ).SetFlags( flags ).Create();
		oldTall = tall;
	}
	return old;
}

int CTFChatHistoryView::PieceWidth( FontKind f, const std::string &piece ) const
{
	if( piece.empty())
		return 0;
	return g_FontMgr->GetTextWideScaled( m_font[f], piece.c_str(), m_fontTall );
}

// the width of n characters of the record text, summed over the spans (each in its own font); s points into Rec::full
int CTFChatHistoryView::WidthOf( const char *s, int n, void *vctx )
{
	const Ctx *c = (const Ctx *)vctx;
	const int from = (int)( s - c->rec->full.c_str()), to = from + n;
	int w = 0, start = 0;
	for( const Span &sp : c->rec->spans )
	{
		const int a = from > start ? from : start, b = to < sp.end ? to : sp.end;
		if( b > a )
			w += c->view->PieceWidth( sp.font, c->rec->full.substr( a, b - a ));
		start = sp.end;
	}
	return w;
}

void CTFChatHistoryView::BuildRec( const tf_chat_bridge::Record &r, Rec &out ) const
{
	out.full.clear();
	out.spans.clear();
	out.firstRow = out.rows = 0;
	auto add = [&]( const std::string &t, FontKind f, unsigned int col ) {
		if( t.empty())
			return;
		out.full += t;
		out.spans.push_back( { (int)out.full.size(), f, col } );
	};
	const unsigned int tag = PackRGBA( 211, 215, 221, 255 ), text = PackRGBA( 235, 235, 235, 255 ), note = PackRGBA( 150, 200, 150, 255 );
	if( r.kind == tf_chat::LineKind::Note )
	{
		add( r.text, kItalic, note );
		return;
	}
	const tf_chat::Rgb noTeam = { (unsigned char)EngFuncs::GetCvarFloat( "hud_color_red" ), (unsigned char)EngFuncs::GetCvarFloat( "hud_color_green" ), (unsigned char)EngFuncs::GetCvarFloat( "hud_color_blue" ) };
	const tf_chat::Rgb nc = tf_chat::NameColour( r.teamId, noTeam );
	if( r.team )
		add( "(TEAM) ", kRegular, tag );
	add( r.name, kBold, PackRGBA( nc.r, nc.g, nc.b, 255 ));
	if( r.bot )
		add( " BOT", kRegular, tag );
	add( ": ", kRegular, text );
	add( r.text, kRegular, text );
}

int CTFChatHistoryView::VisibleRows( void ) const
{
	const int rh = RowH() > 0 ? RowH() : 1;
	const int v = ( m_scSize.h - 2 ) / rh;
	return v > 0 ? v : 1;
}

void CTFChatHistoryView::VidInit( void )
{
	CMenuBaseItem::VidInit();
	m_fontTall = (int)( kTextTall * uiStatic.scaleY );
	m_font[kRegular] = MakeFont( m_font[kRegular], m_fontMade[0], m_fontTall, 500, FONT_NONE );
	m_font[kBold] = MakeFont( m_font[kBold], m_fontMade[1], m_fontTall, 700, FONT_NONE );
	m_font[kItalic] = MakeFont( m_font[kItalic], m_fontMade[2], m_fontTall, 500, FONT_ITALIC );
	const int timeTall = (int)( kTimeTall * uiStatic.scaleY );
	m_timeFont = MakeFont( m_timeFont, m_timeTall, timeTall, 500, FONT_NONE );
	Rewrap();
}

// the list is wrapped again (a new size, new fonts or new records): the rows of every record at the text column width
void CTFChatHistoryView::Rewrap( void )
{
	if( m_fontTall <= 0 )
		return;
	const int pad = (int)( 8 * uiStatic.scaleX );
	m_timeColW = g_FontMgr->GetTextWideScaled( m_timeFont, "00:00", m_timeTall ) + (int)( 10 * uiStatic.scaleX );
	m_textW = tf_chat_history::TextColumnWidth( m_scSize.w, pad + m_timeColW, (int)( 12 * uiStatic.scaleX ), pad );
	m_layout.resize( m_recs.size());
	m_rows.clear();
	for( size_t i = 0; i < m_recs.size(); i++ )
	{
		Rec &r = m_layout[i];
		BuildRec( m_recs[i], r );
		Ctx c = { this, &r };
		r.rows = tf_chat_history::WrapRows( WidthOf, &c, r.full.c_str(), m_textW, r.breaks, 16 );
		r.firstRow = (int)m_rows.size();
		int start = 0;
		for( int k = 0; k < r.rows; k++ )
		{
			m_rows.push_back( { (int)i, start, r.breaks[k], k == 0 } );
			start = r.breaks[k];
		}
	}
	m_scroll.SetTotals( (int)m_rows.size(), VisibleRows());
}

void CTFChatHistoryView::SetRecords( const std::vector<tf_chat_bridge::Record> &recs, bool reset )
{
	const int prevNewest = m_recs.empty() ? 0 : m_recs.back().seq;
	const int prevTotal = (int)m_rows.size();
	m_recs = recs;
	Rewrap();
	if( reset || prevNewest == 0 )
	{
		m_scroll.Open();
		m_scroll.SetTotals( (int)m_rows.size(), VisibleRows());
		return;
	}
	// rows of the records that arrived since the last set (seq above the old newest): the view keeps its place when it is scrolled up, follows when at the bottom
	int added = 0;
	for( const Row &r : m_rows )
		if( m_recs[r.rec].seq > prevNewest )
			added++;
	m_scroll.total = prevTotal;
	m_scroll.Added( added );
	m_scroll.SetTotals( (int)m_rows.size(), VisibleRows());
}

void CTFChatHistoryView::Geometry( int &trackX, int &trackY, int &trackW, int &trackH ) const
{
	trackW = (int)( 8 * uiStatic.scaleX );
	trackX = m_scPos.x + m_scSize.w - trackW - (int)( 3 * uiStatic.scaleX );
	trackY = m_scPos.y + 3;
	trackH = m_scSize.h - 6;
}

bool CTFChatHistoryView::MouseDown( void )
{
	int tx, ty, tw, th, y, h;
	Geometry( tx, ty, tw, th );
	if( !UI_CursorInRect( tx - 3, ty, tw + 6, th ) || !m_scroll.Thumb( th, (int)( 24 * uiStatic.scaleY ), y, h ))
		return false;
	const int cy = uiStatic.cursorY - ty;
	if( cy >= y && cy < y + h )
	{
		m_dragging = true;
		m_dragGrab = cy - y;
	}
	else	// a click on the track above or below the thumb: one page
		m_scroll.SetOffset( m_scroll.offset + ( cy < y ? 1 : -1 ) * ( m_scroll.visible > 1 ? m_scroll.visible - 1 : 1 ));
	return true;
}

void CTFChatHistoryView::PollDrag( void )
{
	if( !m_dragging )
		return;
	if( !EngFuncs::KEY_IsDown( K_MOUSE1 ))
	{
		m_dragging = false;
		return;
	}
	int tx, ty, tw, th;
	Geometry( tx, ty, tw, th );
	m_scroll.DragTo( uiStatic.cursorY - ty - m_dragGrab, th, (int)( 24 * uiStatic.scaleY ));
}

void CTFChatHistoryView::Draw( void )
{
	PollDrag();
	m_names.clear();
	UI_FillRect( m_scPos, m_scSize, PackRGBA( 0, 0, 0, 120 ));
	const int rh = RowH(), visible = VisibleRows(), total = (int)m_rows.size();
	if( total == 0 )
	{
		const char *msg = m_filterTeam ? "No team messages" : "No messages yet";
		UI_DrawString( m_font[kRegular], m_scPos.x, m_scPos.y, m_scSize.w, m_scSize.h, msg, PackRGBA( 150, 150, 140, 255 ), m_fontTall, QM_CENTER, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
		return;
	}
	const int pad = (int)( 8 * uiStatic.scaleX );
	const int last = total - m_scroll.offset;		// one past the newest visible row
	const int first = last - visible > 0 ? last - visible : 0;
	UI::Scissor::PushScissor( m_scPos, m_scSize );
	int y = m_scPos.y + 1;
	for( int i = first; i < last; i++, y += rh )
	{
		const Row &row = m_rows[i];
		const Rec &rec = m_layout[row.rec];
		if( row.first )
			UI_DrawString( m_timeFont, m_scPos.x + pad, y, m_timeColW, rh, m_recs[row.rec].clock, PackRGBA( 143, 150, 161, 255 ), m_timeTall, QM_LEFT, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
		int start = row.start, end = row.end;
		if( !row.first )
			while( start < end && rec.full[start] == ' ' )
				start++;
		while( end > start && rec.full[end - 1] == ' ' )
			end--;
		int x = m_scPos.x + pad + m_timeColW, spanStart = 0;
		for( const Span &sp : rec.spans )
		{
			const int a = start > spanStart ? start : spanStart, b = end < sp.end ? end : sp.end;
			if( b > a )
			{
				const std::string piece = rec.full.substr( a, b - a );
				UI_DrawString( m_font[sp.font], x, y, m_textW, rh, piece.c_str(), sp.color, m_fontTall, QM_LEFT, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
				const int pw = PieceWidth( sp.font, piece );
				if( sp.font == kBold && m_recs[row.rec].kind == tf_chat::LineKind::Player )
					m_names.push_back( { x, y, pw, rh, row.rec } );
				x += pw;
			}
			spanStart = sp.end;
		}
	}
	UI::Scissor::PopScissor();
	int tx, ty, tw, th, thy, thh;
	Geometry( tx, ty, tw, th );
	if( m_scroll.Thumb( th, (int)( 24 * uiStatic.scaleY ), thy, thh ))
	{
		UI_FillRect( tx, ty, tw, th, PackRGBA( 255, 255, 255, 28 ));
		UI_FillRect( tx, ty + thy, tw, thh, m_dragging ? PackRGBA( 255, 205, 70, 255 ) : PackRGBA( 240, 180, 24, 235 ));
	}
}

const tf_chat_bridge::Record *CTFChatHistoryView::NameUnderCursor( void ) const
{
	for( const NameRect &n : m_names )
		if( UI_CursorInRect( n.x, n.y, n.w, n.h ))
			return &m_recs[n.rec];
	return nullptr;
}

void CTFChatHistoryView::SetHeight( int virtualH )
{
	size.h = virtualH;
	CalcSizes();
	m_scroll.SetTotals( (int)m_rows.size(), VisibleRows());
}

std::string CTFChatHistoryView::Describe( void ) const
{
	const int total = (int)m_rows.size();
	std::string firstText, lastText;
	if( total )
	{
		const int visible = VisibleRows(), last = total - m_scroll.offset, first = last - visible > 0 ? last - visible : 0;
		auto rowText = [&]( int i ) { const Row &r = m_rows[i]; return m_layout[r.rec].full.substr( r.start, r.end - r.start ); };
		firstText = rowText( first );
		lastText = rowText( last - 1 );
	}
	char head[160];
	snprintf( head, sizeof( head ), "TFCHATMENUHISTORY count=%d rows=%d visible=%d offset=%d atBottom=%d", (int)m_recs.size(), total, VisibleRows(), m_scroll.offset, m_scroll.AtBottom() ? 1 : 0 );
	return std::string( head ) + " first=\"" + firstText + "\" last=\"" + lastText + "\"";
}

// the "Players and mute" panel: every connected player (the cvar tf_chat_roster) with his team colour, the BOT tag, "(you)" or a Mute / Muted button
class CTFChatPlayersView : public CMenuBaseItem
{
public:
	CTFChatPlayersView() { iFlags |= QMF_INACTIVE; }
	void VidInit( void ) override;
	void Draw( void ) override;
	void SetRows( const std::vector<tf_chat_bridge::RosterRow> &rows );
	const tf_chat_bridge::RosterRow *ButtonUnderCursor( void ) const;	// the row whose Mute / Muted button the cursor is over
	const tf_chat_bridge::RosterRow *RowOfSlot( int slot ) const;
	const tf_chat_bridge::RosterRow *RowOfChatId( unsigned id ) const;
	void Wheel( int notches ) { m_scroll.Wheel( notches ); }
	void Open( void ) { m_scroll.SetOffset( m_scroll.MaxOffset()); }	// the first rows
	int MutedCount( void ) const { int n = 0; for( const auto &r : m_rows ) if( r.muted ) n++; return n; }
	std::string Describe( void ) const;

private:
	struct Btn { int x, y, w, h, row; };
	mutable std::vector<Btn> m_btns;
	std::vector<tf_chat_bridge::RosterRow> m_rows;
	tf_chat_history::ScrollView m_scroll;
	HFont m_font = 0, m_bold = 0, m_small = 0;
	int m_tall = 0, m_boldTall = 0, m_smallTall = 0;
	static constexpr int kRowVirtual = 24, kTitleVirtual = 40;
};

void CTFChatPlayersView::VidInit( void )
{
	CMenuBaseItem::VidInit();
	const int tall = (int)( 14 * uiStatic.scaleY );
	m_font = MakeFont( m_font, m_tall, tall, 500, FONT_NONE );
	m_bold = MakeFont( m_bold, m_boldTall, tall, 700, FONT_NONE );
	m_small = MakeFont( m_small, m_smallTall, (int)( 11 * uiStatic.scaleY ), 500, FONT_NONE );
	const int rows = ( m_scSize.h - (int)( kTitleVirtual * uiStatic.scaleY )) / (int)( kRowVirtual * uiStatic.scaleY );
	m_scroll.SetTotals( (int)m_rows.size(), rows > 0 ? rows : 1 );
}

void CTFChatPlayersView::SetRows( const std::vector<tf_chat_bridge::RosterRow> &rows )
{
	m_rows = rows;
	const int rh = (int)( kRowVirtual * uiStatic.scaleY ) > 0 ? (int)( kRowVirtual * uiStatic.scaleY ) : 1;
	const int vis = ( m_scSize.h - (int)( kTitleVirtual * uiStatic.scaleY )) / rh;
	m_scroll.SetTotals( (int)m_rows.size(), vis > 0 ? vis : 1 );
}

const tf_chat_bridge::RosterRow *CTFChatPlayersView::RowOfSlot( int slot ) const
{
	for( const auto &r : m_rows )
		if( r.slot == slot )
			return &r;
	return nullptr;
}

const tf_chat_bridge::RosterRow *CTFChatPlayersView::RowOfChatId( unsigned id ) const
{
	for( const auto &r : m_rows )
		if( r.chatId == id )
			return &r;
	return nullptr;
}

const tf_chat_bridge::RosterRow *CTFChatPlayersView::ButtonUnderCursor( void ) const
{
	if( !IsVisible())
		return nullptr;
	for( const Btn &b : m_btns )
		if( UI_CursorInRect( b.x, b.y, b.w, b.h ))
			return &m_rows[b.row];
	return nullptr;
}

void CTFChatPlayersView::Draw( void )
{
	m_btns.clear();
	const int rh = (int)( kRowVirtual * uiStatic.scaleY ), titleH = (int)( kTitleVirtual * uiStatic.scaleY );
	UI_FillRect( m_scPos, m_scSize, PackRGBA( 12, 14, 18, 215 ));
	UI_DrawString( m_small, m_scPos.x + (int)( 12 * uiStatic.scaleX ), m_scPos.y + (int)( 4 * uiStatic.scaleY ), m_scSize.w, titleH, "PLAYERS (MUTED = YOU NO LONGER SEE THEIR MESSAGES)", PackRGBA( 184, 190, 200, 255 ), (int)( 11 * uiStatic.scaleY ), QM_LEFT, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
	const int visible = m_scroll.visible > 0 ? m_scroll.visible : 1;
	const int first = m_scroll.offset;	// the list is top-aligned and scrolls from the top: offset counts rows from the bottom, so the first shown row is total - visible - offset
	const int top = m_scroll.total > visible ? m_scroll.total - visible - first : 0;
	int y = m_scPos.y + titleH;
	const tf_chat::Rgb noTeam = { (unsigned char)EngFuncs::GetCvarFloat( "hud_color_red" ), (unsigned char)EngFuncs::GetCvarFloat( "hud_color_green" ), (unsigned char)EngFuncs::GetCvarFloat( "hud_color_blue" ) };
	UI::Scissor::PushScissor( m_scPos, m_scSize );
	for( int i = top; i < (int)m_rows.size() && i < top + visible; i++, y += rh )
	{
		const tf_chat_bridge::RosterRow &r = m_rows[i];
		const tf_chat::Rgb nc = tf_chat::NameColour( r.teamId, noTeam );
		int x = m_scPos.x + (int)( 12 * uiStatic.scaleX );
		UI_DrawString( m_bold, x, y, m_scSize.w, rh, r.name.c_str(), PackRGBA( nc.r, nc.g, nc.b, 255 ), m_boldTall, QM_LEFT, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
		x += g_FontMgr->GetTextWideScaled( m_bold, r.name.c_str(), m_boldTall );
		if( r.bot )
			UI_DrawString( m_font, x, y, m_scSize.w, rh, " BOT", PackRGBA( 211, 215, 221, 255 ), m_tall, QM_LEFT, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
		const int bw = (int)( 64 * uiStatic.scaleX ), bh = (int)( 20 * uiStatic.scaleY );
		const int bx = m_scPos.x + m_scSize.w - bw - (int)( 14 * uiStatic.scaleX ), by = y + ( rh - bh ) / 2;
		if( r.relation == 3 )
		{
			UI_DrawString( m_font, bx, y, bw, rh, "(you)", PackRGBA( 150, 150, 140, 255 ), m_tall, QM_RIGHT, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
			continue;
		}
		const bool over = UI_CursorInRect( bx, by, bw, bh );
		UI_FillRect( bx, by, bw, bh, r.muted ? PackRGBA( over ? 170 : 138, 47, 37, 245 ) : PackRGBA( over ? 100 : 70, over ? 104 : 74, over ? 94 : 66, 240 ));
		UI_DrawString( m_font, bx, by, bw, bh, r.muted ? "Muted" : "Mute", PackRGBA( 235, 235, 235, 255 ), m_tall, QM_CENTER, ETF_FORCECOL | ETF_NOSIZELIMIT | ETF_NO_WRAP );
		m_btns.push_back( { bx, by, bw, bh, i } );
	}
	UI::Scissor::PopScissor();
}

std::string CTFChatPlayersView::Describe( void ) const
{
	std::string s = "TFCHATMENUPLAYERS muted=" + std::to_string( MutedCount()) + " rows=";
	for( size_t i = 0; i < m_rows.size(); i++ )
	{
		const auto &r = m_rows[i];
		s += ( i ? "|" : "" ) + r.name + "[" + ( r.bot ? "bot," : "" ) + ( r.relation == 3 ? "you," : "" ) + ( r.muted ? "muted," : "" ) + "rel=" + std::to_string( r.relation ) + ",team=" + std::to_string( r.teamId ) + "]";
	}
	return s;
}

class CTFChatMenu : public CMenuFramework
{
public:
	CTFChatMenu() : CMenuFramework( "CTFChatMenu" ) { }
	void Show() override;
	void Hide() override;
	bool KeyDown( int key ) override;
	void Char( int key ) override;
	void Draw() override;

	bool Escape( void ) { Close( "escape" ); return true; }
	void SetFilter( bool team );		// the All / Team only buttons: asks the client (tf_chat_filter), which republishes
	std::string HistoryLine( void ) { return m_view.Describe(); }
	void TogglePlayers( void );		// the "Players and mute" button
	bool PlayersOpen( void ) const { return m_playersOpen; }
	std::string PlayersLine( void ) { return m_players.Describe(); }
	bool MuteSlot( int slot, std::string &out );	// the Mute / Muted button of a row (the same path as the click)
	bool ClickName( int record, std::string &out );	// a click on the sender name of a history record (prints the bar)
	bool BarAction( bool cancel );		// the red Mute / Unmute button of the bar, or Cancel
	void ScrollRows( int rows ) { m_view.Scroll( rows ); }
	bool SwitchChannel( void );		// Tab / the To: button; false = refused (Teammates greyed out)
	bool Send( void );			// Enter: true = sent; a blank text just closes
	void Close( const char *why );
	void Type( int ch ) { m_field.Char( ch ); }
	std::string StateLine( void );

private:
	void _Init() override;
	void _VidInit() override;
	void Poll( void );
	void ApplyChannel( void );
	CMenuAction &Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color = 0, unsigned int focus = 0, bool inactive = true, EFontSizes font = QM_SMALLFONT );
	void RestoreRenderWorld( void );
	static void CbTo( CMenuBaseItem *s, void *ex ) { static_cast<CTFChatMenu *>( s->Parent())->SwitchChannel(); }
	static void CbAll( CMenuBaseItem *s, void *ex ) { static_cast<CTFChatMenu *>( s->Parent())->SetFilter( false ); }
	static void CbTeamOnly( CMenuBaseItem *s, void *ex ) { static_cast<CTFChatMenu *>( s->Parent())->SetFilter( true ); }
	void ApplyFilter( void );
	void PollHistory( bool force );
	void OpenBar( const tf_chat_bridge::Record &r );
	void CloseBar( void );
	std::string BarLine( void ) const;
	static void CbPlayers( CMenuBaseItem *s, void *ex ) { static_cast<CTFChatMenu *>( s->Parent())->TogglePlayers(); }
	static void CbBarAct( CMenuBaseItem *s, void *ex ) { static_cast<CTFChatMenu *>( s->Parent())->BarAction( false ); }
	static void CbBarCancel( CMenuBaseItem *s, void *ex ) { static_cast<CTFChatMenu *>( s->Parent())->BarAction( true ); }

	CMenuAction m_panel, m_to, m_count, m_help, m_label, m_all, m_teamOnly, m_playersBtn, m_playersPanel;
	CMenuAction m_barBg, m_barName, m_barNote, m_barAct, m_barCancel;
	CTFChatHistoryView m_view;
	CTFChatPlayersView m_players;
	bool m_playersOpen = false, m_barOpen = false;
	unsigned m_barId = 0;
	bool m_barMuted = false;
	char m_playersText[48] = "Players and mute (0 muted)", m_barNameText[40] = "", m_barNoteText[48] = "", m_barActText[12] = "Mute";
	int m_seenSeq = -1;
	CTFChatField m_field;
	tf_chat_bridge::State m_state = { 0, 0, false, 0, 0, 0 };
	int m_channel = 0;
	bool m_renderWorldOwned = false;
	char m_renderWorldSaved[16] = "";
	char m_toText[40] = "To: Everyone", m_countText[16] = "0/127", m_helpText[160] = "";
	HFont m_helpFont = 0, m_uiFont = 0;
	int m_helpFontTall = 0, m_uiFontTall = 0;
	bool m_open = false;
};

CMenuAction &CTFChatMenu::Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color, unsigned int focus, bool inactive, EFontSizes font )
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

void CTFChatMenu::_Init()
{
	Mk( m_panel, "", kPanelX, kPanelY, kPanelW, kPanelH, PackRGBA( 12, 14, 18, 215 ), PackRGBA( 12, 14, 18, 215 ));
	Mk( m_to, m_toText, kToX, kRowY, kToW, kRowH, PackRGBA( 200, 205, 212, 245 ), PackRGBA( 232, 236, 242, 255 ), false );
	m_to.colorBase = m_to.colorFocus = PackRGBA( 12, 14, 18, 255 );
	m_to.onReleased = CbTo;
	Mk( m_label, "HISTORY", kLabelX, kHeadY, kLabelW, kHeadH );
	m_label.colorBase = st::Dim();
	m_label.eTextAlignment = QM_LEFT;
	Mk( m_all, "All", kAllX, kHeadY, kAllW, kHeadH, PackRGBA( 70, 74, 66, 235 ), PackRGBA( 100, 104, 94, 245 ), false );
	m_all.onReleased = CbAll;
	Mk( m_teamOnly, "Team only", kTeamX, kHeadY, kTeamW, kHeadH, PackRGBA( 70, 74, 66, 235 ), PackRGBA( 100, 104, 94, 245 ), false );
	m_teamOnly.onReleased = CbTeamOnly;
	m_view.SetRect( kListX, kListY, kListW, kListH );
	Mk( m_playersBtn, m_playersText, kPlayersBtnX, kHeadY, kPlayersBtnW, kHeadH, PackRGBA( 70, 74, 66, 235 ), PackRGBA( 100, 104, 94, 245 ), false );
	m_playersBtn.onReleased = CbPlayers;
	m_players.SetRect( kPlayersX, kPanelY, kPlayersW, kPanelH );
	m_players.Hide();
	Mk( m_barBg, "", kListX, kListY + kListH - kBarH, kListW, kBarH, PackRGBA( 255, 255, 255, 18 ), PackRGBA( 255, 255, 255, 18 ));
	Mk( m_barName, m_barNameText, kBarNameX, kListY + kListH - kBarH, kBarNameW, kBarH );
	m_barName.eTextAlignment = QM_LEFT;
	Mk( m_barNote, m_barNoteText, kBarNoteX, kListY + kListH - kBarH, kBarNoteW, kBarH );
	m_barNote.colorBase = st::Dim();
	m_barNote.eTextAlignment = QM_LEFT;
	Mk( m_barAct, m_barActText, kBarActX, kListY + kListH - kBarH + 3, kBarActW, kBarH - 6, PackRGBA( 138, 47, 37, 245 ), PackRGBA( 170, 60, 48, 255 ), false );
	m_barAct.onReleased = CbBarAct;
	Mk( m_barCancel, "Cancel", kBarCancelX, kListY + kListH - kBarH + 3, kBarCancelW, kBarH - 6, PackRGBA( 70, 74, 66, 235 ), PackRGBA( 100, 104, 94, 245 ), false );
	m_barCancel.onReleased = CbBarCancel;
	m_barBg.Hide(); m_barName.Hide(); m_barNote.Hide(); m_barAct.Hide(); m_barCancel.Hide();
	Mk( m_count, m_countText, kCountX, kRowY, kCountW, kRowH );
	m_count.colorBase = st::Dim();
	m_count.eTextAlignment = QM_RIGHT;
	Mk( m_help, m_helpText, kToX, kHelpY, kPanelW - 24, kHelpH );
	m_help.colorBase = st::Dim();
	m_help.eTextAlignment = QM_LEFT;
	m_field.szName = "";
	m_field.iMaxLength = tf_chat::kMaxText;
	m_field.SetRect( kFieldX, kRowY, kFieldW, kRowH );
	m_field.SetCharSize( QM_SMALLFONT );
	m_field.eTextAlignment = QM_LEFT;
	m_field.colorBase = PackRGBA( 255, 255, 255, 255 );
	AddItem( m_panel ); AddItem( m_label ); AddItem( m_all ); AddItem( m_teamOnly ); AddItem( m_playersBtn ); AddItem( m_players ); AddItem( m_view ); AddItem( m_barBg ); AddItem( m_barName ); AddItem( m_barNote ); AddItem( m_barAct ); AddItem( m_barCancel ); AddItem( m_to ); AddItem( m_field ); AddItem( m_count ); AddItem( m_help );
}

void CTFChatMenu::_VidInit()
{
	// the help line is smaller than the menu's small font so the whole sentence fits the box
	const int tall = (int)( 10.5f * uiStatic.scaleY );
	if( !g_FontMgr->GetIFontFromHandle( m_helpFont ) || m_helpFontTall != tall )
	{
		m_helpFont = CFontBuilder( "Trebuchet MS", tall, 500 ).Create();
		m_helpFontTall = tall;
	}
	m_help.font = m_helpFont;
	m_help.charSize = 10;
	// the button, the field and the counter use a smaller font than the menu's small one so "To: Teammates" and "127/127" fit
	const int uiTall = (int)( kUiChar * uiStatic.scaleY );
	if( !g_FontMgr->GetIFontFromHandle( m_uiFont ) || m_uiFontTall != uiTall )
	{
		m_uiFont = CFontBuilder( "Trebuchet MS", uiTall, 500 ).Create();
		m_uiFontTall = uiTall;
	}
	m_to.font = m_count.font = m_field.font = m_label.font = m_all.font = m_teamOnly.font = m_playersBtn.font = m_barName.font = m_barNote.font = m_barAct.font = m_barCancel.font = m_uiFont;
	m_to.charSize = m_count.charSize = m_field.charSize = m_label.charSize = m_all.charSize = m_teamOnly.charSize = m_playersBtn.charSize = m_barName.charSize = m_barNote.charSize = m_barAct.charSize = m_barCancel.charSize = kUiChar;
}

void CTFChatMenu::RestoreRenderWorld( void )
{
	if( !m_renderWorldOwned )
		return;
	EngFuncs::CvarSetString( "ui_renderworld", m_renderWorldSaved );
	m_renderWorldOwned = false;
}

void CTFChatMenu::Poll( void )
{
	tf_chat_bridge::State s;
	if( tf_chat_bridge::DecodeState( EngFuncs::GetCvarString( "tf_chat_state" ), s ))
		m_state = s;
}

void CTFChatMenu::ApplyFilter( void )
{
	const bool team = m_state.filter == 1;
	m_all.SetBackground( team ? PackRGBA( 70, 74, 66, 235 ) : PackRGBA( 240, 180, 24, 250 ), team ? PackRGBA( 100, 104, 94, 245 ) : PackRGBA( 255, 205, 70, 255 ));
	m_teamOnly.SetBackground( team ? PackRGBA( 240, 180, 24, 250 ) : PackRGBA( 70, 74, 66, 235 ), team ? PackRGBA( 255, 205, 70, 255 ) : PackRGBA( 100, 104, 94, 245 ));
	m_all.colorBase = m_all.colorFocus = team ? st::Text() : PackRGBA( 12, 14, 18, 255 );
	m_teamOnly.colorBase = m_teamOnly.colorFocus = team ? PackRGBA( 12, 14, 18, 255 ) : st::Text();
	m_view.SetFilterTeam( team );
}

// the client republishes the state (its seq changes) whenever the history, the filter or the team changes while the box is open: the list follows
void CTFChatMenu::PollHistory( bool force )
{
	tf_chat_bridge::State s;
	if( !tf_chat_bridge::DecodeState( EngFuncs::GetCvarString( "tf_chat_state" ), s ))
		return;
	if( !force && s.seq == m_seenSeq )
		return;
	const bool filterChanged = force || s.filter != m_state.filter;
	const bool teamChanged = s.teamAllowed != m_state.teamAllowed;
	m_state = s;
	m_seenSeq = s.seq;
	if( teamChanged )
		ApplyChannel();
	ApplyFilter();
	std::vector<tf_chat_bridge::Record> recs;
	const int n = tf_chat_bridge::DecodeHistory( EngFuncs::GetCvarString( "tf_chat_history" ), recs );
	m_view.SetRecords( recs, filterChanged );
	if( filterChanged )
		Con_DPrintf( "TFCHATMENU filter=%s records=%d\n", m_state.filter == 1 ? "team" : "all", n );
	std::vector<tf_chat_bridge::RosterRow> rows;
	tf_chat_bridge::DecodeRoster( EngFuncs::GetCvarString( "tf_chat_roster" ), rows );
	m_players.SetRows( rows );
	snprintf( m_playersText, sizeof( m_playersText ), "Players and mute (%d muted)", s.mutedCount );
	if( m_barOpen )
	{
		const tf_chat_bridge::RosterRow *r = m_players.RowOfChatId( m_barId );
		m_barMuted = r && r->muted;
		snprintf( m_barActText, sizeof( m_barActText ), "%s", m_barMuted ? "Unmute" : "Mute" );
	}
}

void CTFChatMenu::TogglePlayers( void )
{
	m_playersOpen = !m_playersOpen;
	if( m_playersOpen )
	{
		m_players.Show();
		m_players.Open();
	}
	else
		m_players.Hide();
	Con_DPrintf( "TFCHATMENU players %s\n", m_playersOpen ? "open" : "closed" );
}

void CTFChatMenu::OpenBar( const tf_chat_bridge::Record &r )
{
	if( r.kind != tf_chat::LineKind::Player || r.chatId == 0 || r.chatId == m_state.ownChatId )
		return;
	const tf_chat_bridge::RosterRow *row = m_players.RowOfChatId( r.chatId );
	m_barId = r.chatId;
	m_barMuted = row && row->muted;
	snprintf( m_barNameText, sizeof( m_barNameText ), "%s", r.name.c_str());
	const char *rel = !row ? "left the game" : ( row->relation == 1 ? "teammate" : ( row->relation == 2 ? "enemy" : "player" ));
	snprintf( m_barNoteText, sizeof( m_barNoteText ), "%s%s", rel, ( row ? row->bot : r.bot ) ? ", bot" : "" );
	snprintf( m_barActText, sizeof( m_barActText ), "%s", m_barMuted ? "Unmute" : "Mute" );
	const tf_chat::Rgb noTeam = { (unsigned char)EngFuncs::GetCvarFloat( "hud_color_red" ), (unsigned char)EngFuncs::GetCvarFloat( "hud_color_green" ), (unsigned char)EngFuncs::GetCvarFloat( "hud_color_blue" ) };
	const tf_chat::Rgb nc = tf_chat::NameColour( r.teamId, noTeam );
	m_barName.colorBase = m_barName.colorFocus = PackRGBA( nc.r, nc.g, nc.b, 255 );
	m_barOpen = true;
	m_barBg.Show(); m_barName.Show(); m_barNote.Show(); m_barAct.Show(); m_barCancel.Show();
	m_view.SetHeight( kListH - kBarH - 4 );
	Con_DPrintf( "TFCHATMENU bar open chatid=%u\n", r.chatId );
}

void CTFChatMenu::CloseBar( void )
{
	if( !m_barOpen )
		return;
	m_barOpen = false;
	m_barBg.Hide(); m_barName.Hide(); m_barNote.Hide(); m_barAct.Hide(); m_barCancel.Hide();
	m_view.SetHeight( kListH );
}

std::string CTFChatMenu::BarLine( void ) const
{
	return std::string( "TFCHATMENUBAR open=" ) + ( m_barOpen ? "1" : "0" ) + " name=\"" + m_barNameText + "\" relation=\"" + m_barNoteText + "\" action=" + m_barActText + " chatid=" + std::to_string( m_barId );
}

bool CTFChatMenu::BarAction( bool cancel )
{
	if( !m_barOpen )
		return false;
	if( !cancel )
	{
		char cmd[48];
		snprintf( cmd, sizeof( cmd ), "%s %u\n", m_barMuted ? "tf_chat_unmute" : "tf_chat_mute", m_barId );
		EngFuncs::ClientCmd( false, cmd );
	}
	Con_DPrintf( "TFCHATMENU bar %s chatid=%u\n", cancel ? "cancel" : ( m_barMuted ? "unmute" : "mute" ), m_barId );
	CloseBar();
	return true;
}

bool CTFChatMenu::MuteSlot( int slot, std::string &out )
{
	const tf_chat_bridge::RosterRow *r = m_players.RowOfSlot( slot );
	if( !r || r->relation == 3 )
	{
		out = "no button";
		return false;
	}
	char cmd[48];
	snprintf( cmd, sizeof( cmd ), "%s %u\n", r->muted ? "tf_chat_unmute" : "tf_chat_mute", r->chatId );
	EngFuncs::ClientCmd( false, cmd );
	out = std::string( r->muted ? "unmute " : "mute " ) + r->name;
	return true;
}

bool CTFChatMenu::ClickName( int record, std::string &out )
{
	// the record-th line of another player in the list (0 = the oldest): the lines whose name a click can pick
	const tf_chat_bridge::Record *r = nullptr;
	for( int i = 0, k = 0; i < m_view.Count(); i++ )
	{
		const tf_chat_bridge::Record *c = m_view.RecordAt( i );
		if( c->kind != tf_chat::LineKind::Player || c->chatId == 0 || c->chatId == m_state.ownChatId )
			continue;
		if( k++ == record )
		{
			r = c;
			break;
		}
	}
	if( !r )
	{
		out = "no name there";
		return false;
	}
	OpenBar( *r );
	out = BarLine();
	return true;
}

void CTFChatMenu::SetFilter( bool team )
{
	if( team == ( m_state.filter == 1 ))
		return;
	EngFuncs::ClientCmd( false, team ? "tf_chat_filter team\n" : "tf_chat_filter all\n" );
}

void CTFChatMenu::ApplyChannel( void )
{
	const bool team = m_channel == 1 && m_state.teamAllowed;
	if( !m_state.teamAllowed )
		m_channel = 0;
	snprintf( m_toText, sizeof( m_toText ), "%s", team ? "To: Teammates" : "To: Everyone" );
	m_to.SetBackground( team ? PackRGBA( 240, 180, 24, 250 ) : PackRGBA( 200, 205, 212, 245 ), team ? PackRGBA( 255, 205, 70, 255 ) : PackRGBA( 232, 236, 242, 255 ));
	if( !m_state.teamAllowed )
	{
		m_to.SetBackground( PackRGBA( 84, 86, 90, 235 ), PackRGBA( 84, 86, 90, 235 ));
		m_to.colorBase = m_to.colorFocus = PackRGBA( 176, 178, 182, 255 );
		snprintf( m_helpText, sizeof( m_helpText ), "Enter send - Teammates is greyed out here - Esc close - wheel scrolls - max 10 messages in 5 s" );
	}
	else
	{
		m_to.colorBase = m_to.colorFocus = PackRGBA( 12, 14, 18, 255 );
		snprintf( m_helpText, sizeof( m_helpText ), "Enter send - Tab switch Everyone / Teammates - Esc close - wheel scrolls - max 10 messages in 5 s" );
	}
}

void CTFChatMenu::Show()
{
	if( m_open )
		return;	// already open (the client's menu command and a test command may both arrive)
	// only the client opens the box (it sets tf_chat_open after it released the buttons): never in single-player, never by a stray typed command
	if( !InGameNow() || EngFuncs::GetCvarFloat( "tf_chat_open" ) == 0.0f )
	{
		Con_DPrintf( "TFCHATMENU open refused ingame=%d chatopen=%.0f\n", InGameNow() ? 1 : 0, EngFuncs::GetCvarFloat( "tf_chat_open" ));
		return;
	}
	if( !m_renderWorldOwned )
	{
		snprintf( m_renderWorldSaved, sizeof( m_renderWorldSaved ), "%s", EngFuncs::GetCvarString( "ui_renderworld" ));
		EngFuncs::CvarSetString( "ui_renderworld", "1" );	// the game is drawn behind the box; Hide puts the user's value back
		m_renderWorldOwned = true;
	}
	Poll();
	m_channel = m_state.channel;
	CMenuFramework::Show();
	m_field.Clear();
	ApplyChannel();
	m_playersOpen = false;
	m_players.Hide();
	CloseBar();
	PollHistory( true );
	SetCursorToItem( m_field );
	UI_EnableTextInput( true );
	m_open = true;
	Con_DPrintf( "TFCHATMENU open channel=%s teamAllowed=%d\n", m_channel == 1 ? "team" : "all", m_state.teamAllowed ? 1 : 0 );
}

void CTFChatMenu::Hide()
{
	UI_EnableTextInput( false );
	RestoreRenderWorld();
	CMenuFramework::Hide();
}

void CTFChatMenu::Close( const char *why )
{
	if( !m_open && !IsVisible())
		return;
	m_open = false;
	m_field.Clear();
	CloseBar();
	m_playersOpen = false;
	m_players.Hide();
	char cmd[40];
	EngFuncs::CvarSetString( "tf_chat_open", "0" );
	snprintf( cmd, sizeof( cmd ), "tf_chat_closed %d\n", m_channel );
	EngFuncs::ClientCmd( false, cmd );
	Con_DPrintf( "TFCHATMENU close why=%s\n", why );
	Hide();
}

bool CTFChatMenu::SwitchChannel( void )
{
	if( !m_state.teamAllowed )
	{
		EngFuncs::PlayLocalSound( "buttons/button10.wav" );	// refused: Teammates is greyed out
		Con_DPrintf( "TFCHATMENU tab refused (teammates greyed out)\n" );
		return false;
	}
	m_channel = m_channel == 1 ? 0 : 1;
	ApplyChannel();
	return true;
}

bool CTFChatMenu::Send( void )
{
	const std::string text = tf_chat::Sanitize( m_field.GetBuffer());
	if( text.empty())
	{
		Close( "empty" );
		return false;
	}
	EngFuncs::CvarSetString( "tf_chat_input", text.c_str());	// never on a command line
	char cmd[40];
	snprintf( cmd, sizeof( cmd ), "tf_chat_send %d\n", m_channel );
	EngFuncs::ClientCmd( false, cmd );
	Close( "sent" );
	return true;
}

bool CTFChatMenu::KeyDown( int key )
{
	if( key == K_MWHEELUP || key == K_MWHEELDOWN )
	{
		if( m_playersOpen && UI_CursorInRect( m_players.GetRenderPosition(), m_players.GetRenderSize()))
			m_players.Wheel( key == K_MWHEELUP ? 1 : -1 );
		else
			m_view.Wheel( key == K_MWHEELUP ? 1 : -1 );	// older lines up, newer down
		return true;
	}
	if( key == K_MOUSE1 )
	{
		if( const tf_chat_bridge::RosterRow *r = m_players.ButtonUnderCursor())
		{
			std::string out;
			MuteSlot( r->slot, out );
			return true;
		}
		if( m_view.MouseDown())
			return true;	// the scroll bar
		if( const tf_chat_bridge::Record *rec = m_view.NameUnderCursor())
		{
			OpenBar( *rec );
			return true;
		}
	}
	if( key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3 )
		return CMenuFramework::KeyDown( key );	// the To: button and the filter buttons
	if( UI::Key::IsEscape( key ))
		return Escape();
	if( UI::Key::IsEnter( key ))
	{
		Send();
		return true;
	}
	if( key == K_TAB )
	{
		SwitchChannel();
		return true;
	}
	m_field.KeyDown( key );	// text only: every other key edits the field and never reaches the game
	return true;
}

void CTFChatMenu::Char( int key )
{
	m_field.Char( key );
}

void CTFChatMenu::Draw()
{
	if( m_open && ( !InGameNow() || EngFuncs::GetCvarFloat( "tf_chat_open" ) == 0.0f ))
	{
		Close( InGameNow() ? "closed" : "disconnect" );
		return;
	}
	snprintf( m_countText, sizeof( m_countText ), "%d/%d", (int)strlen( m_field.GetBuffer()), tf_chat::kMaxText );
	PollHistory( false );
	CMenuFramework::Draw();
}

std::string CTFChatMenu::StateLine( void )
{
	return std::string( "TFCHATMENUSTATE visible=" ) + ( IsVisible() ? "1" : "0" ) + " channel=" + ( m_channel == 1 ? "team" : "all" ) + " teamAllowed=" + ( m_state.teamAllowed ? "1" : "0" )
		+ " text=\"" + m_field.GetBuffer() + "\" count=" + std::to_string( (int)strlen( m_field.GetBuffer()));
}
}

ADD_MENU( menu_tfchat_ingame, CTFChatMenu, UI_TFChat_Menu );

// the client closes the box when a level starts, the connection ends or the vote screen opens
static void TFChatClose_f( void )
{
	if( menu_tfchat_ingame && menu_tfchat_ingame->IsVisible())
		menu_tfchat_ingame->Close( "client" );
}
ADD_COMMAND( menu_tfchat_close, TFChatClose_f );

#ifdef TF_DEV_TESTS
// Test build only: tf_dev_chat_menu <open|state|type <text>|typehex <hex bytes>|tab|send|escape> drives the box through the handlers the keys use.
static void TFDevChatMenu_f( void )
{
	const char *a = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	CTFChatMenu *m = menu_tfchat_ingame;
	if( !m )
		return;
	if( !strcmp( a, "open" ))
		EngFuncs::ClientCmd( false, "tf_chat\n" );	// the same path as the key: the client releases the buttons, sets tf_chat_open and runs menu_tfchat_ingame
	else if( !strcmp( a, "type" ))
	{
		for( int i = 2; i < EngFuncs::CmdArgc(); i++ )
		{
			if( i > 2 ) m->Type( ' ' );
			for( const char *p = EngFuncs::CmdArgv( i ); *p; p++ )
				m->Type( *p );
		}
	}
	else if( !strcmp( a, "typehex" ))
	{
		const char *p = EngFuncs::CmdArgc() > 2 ? EngFuncs::CmdArgv( 2 ) : "";
		for( ; p[0] && p[1]; p += 2 )
		{
			char hex[3] = { p[0], p[1], 0 };
			m->Type( (signed char)strtol( hex, NULL, 16 ));	// a raw byte, as Paste feeds the field
		}
	}
	else if( !strcmp( a, "tab" ))
		Con_Printf( "TFCHATMENU tab %s\n", m->SwitchChannel() ? "ok" : "refused" );
	else if( !strcmp( a, "send" ))
		Con_Printf( "TFCHATMENU send %s\n", m->Send() ? "sent" : "closed-empty" );
	else if( !strcmp( a, "escape" ))
		m->Escape();
	else if( !strcmp( a, "filter" ))
	{
		// tf_dev_chat_menu filter <all|team>: the same path as the buttons
		const bool team = EngFuncs::CmdArgc() > 2 && !strcmp( EngFuncs::CmdArgv( 2 ), "team" );
		m->SetFilter( team );
	}
	else if( !strcmp( a, "players" ))
	{
		// tf_dev_chat_menu players [close]: opens the panel (or closes it) and prints the rows
		const bool close = EngFuncs::CmdArgc() > 2 && !strcmp( EngFuncs::CmdArgv( 2 ), "close" );
		if( close == m->PlayersOpen())
			m->TogglePlayers();
		Con_Printf( "%s\n", m->PlayersLine().c_str());
		return;
	}
	else if( !strcmp( a, "mute" ))
	{
		// tf_dev_chat_menu mute <slot>: the Mute / Muted button of that row
		std::string out;
		const bool ok = m->MuteSlot( EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : 0, out );
		Con_Printf( "TFCHATMENU mute %s: %s\n", ok ? "ok" : "refused", out.c_str());
		return;
	}
	else if( !strcmp( a, "clickname" ))
	{
		// tf_dev_chat_menu clickname <record>: a click on the sender name of the nth line of another player (0 = the oldest in the list) opens the bar
		std::string out;
		const bool ok = m->ClickName( EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : 0, out );
		Con_Printf( "TFCHATMENU clickname %s: %s\n", ok ? "ok" : "refused", out.c_str());
		return;
	}
	else if( !strcmp( a, "bar" ))
	{
		const bool cancel = EngFuncs::CmdArgc() > 2 && !strcmp( EngFuncs::CmdArgv( 2 ), "cancel" );
		Con_Printf( "TFCHATMENU bar %s\n", m->BarAction( cancel ) ? ( cancel ? "cancelled" : "acted" ) : "none open" );
		return;
	}
	else if( !strcmp( a, "wheel" ))
	{
		// tf_dev_chat_menu wheel <notches>: the key path of the mouse wheel (positive = up, older lines)
		const int notches = EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : 1;
		for( int i = 0; i < ( notches < 0 ? -notches : notches ); i++ )
			m->KeyDown( notches < 0 ? K_MWHEELDOWN : K_MWHEELUP );
	}
	else if( !strcmp( a, "scroll" ))
		m->ScrollRows( EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : 0 );	// rows up (older); negative = down
	else if( !strcmp( a, "history" ))
	{
		Con_Printf( "%s\n", m->HistoryLine().c_str());
		return;
	}
	else if( strcmp( a, "state" ))
	{
		Con_Printf( "tf_dev_chat_menu <open|state|type <text>|typehex <hex>|tab|send|escape|filter <all|team>|scroll <rows>|wheel <notches>|history|players [close]|mute <slot>|clickname <record>|bar <mute|cancel>>\n" );
		return;
	}
	Con_Printf( "%s\n", m->StateLine().c_str());
}
ADD_COMMAND( tf_dev_chat_menu, TFDevChatMenu_f );
#endif
