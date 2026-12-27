/*
tf_chat_menu.cpp - Tactical Force P15co.1: the in-game chat box (menu_amd64.dll, command menu_tfchat_ingame)
A small box bottom-left over the running game (ui_renderworld 1: the game, the HUD and the round go on, the mouse cursor is free): the "To: Everyone / To: Teammates" button, the text field
(up to 127 Latin characters), the counter and the help line. The screen reads the client cvar tf_chat_state (channel to open on, whether Teammates is allowed: client/tf_chat_client.cpp)
and answers with tf_chat_input + the commands tf_chat_send <channel> and tf_chat_closed <channel>. It types text only: every key but the mouse goes to the field, so the player stops moving and shooting.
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace st = tf_menu_style;

namespace
{
constexpr int kPanelX = 20, kPanelY = 596, kPanelW = 546, kPanelH = 84;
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

	CMenuAction m_panel, m_to, m_count, m_help;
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
	AddItem( m_panel ); AddItem( m_to ); AddItem( m_field ); AddItem( m_count ); AddItem( m_help );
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
	m_to.font = m_count.font = m_field.font = m_uiFont;
	m_to.charSize = m_count.charSize = m_field.charSize = kUiChar;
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
		snprintf( m_helpText, sizeof( m_helpText ), "Enter send - Teammates is greyed out here - Esc close - max 10 messages in 5 s" );
	}
	else
	{
		m_to.colorBase = m_to.colorFocus = PackRGBA( 12, 14, 18, 255 );
		snprintf( m_helpText, sizeof( m_helpText ), "Enter send - Tab switch Everyone / Teammates - Esc close - max 10 messages in 5 s" );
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
	if( key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3 || key == K_MWHEELUP || key == K_MWHEELDOWN )
		return CMenuFramework::KeyDown( key );	// the To: button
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
	else if( strcmp( a, "state" ))
	{
		Con_Printf( "tf_dev_chat_menu <open|state|type <text>|typehex <hex>|tab|send|escape>\n" );
		return;
	}
	Con_Printf( "%s\n", m->StateLine().c_str());
}
ADD_COMMAND( tf_dev_chat_menu, TFDevChatMenu_f );
#endif
