/*
hud_chat.cpp - Tactical Force P15co.1: the floating chat lines (CHudChat)
While the chat box is closed the newest six lines float bottom-left above the health panel and each fades out 12 s after it arrived (tf_chat::FloatAlpha). A line is
"(TEAM) " in grey, the sender's name in his team colour, " BOT" in grey for a bot, ": " and the text; a server note is all grey-green. Multiplayer only (tf_chat_client::InGame).
The text is the engine's console font baked 1.5 times bigger (tf_scaled_text, as the Zombie countdown) so a line fades with a true alpha; when the font file cannot be matched the
line is drawn in the console font at its own size and the fade dims the colour instead. Strings are cached as textures (at most 24, the least recently used goes first).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "hud_panels.h"
#include "tf_chat_client.h"
#include "tf_scaled_text.h"
#include "tf_owned_texture.h"
#include "triangleapi.h"
#include "enginecallback.h"
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>

float *TF_NoTeamColor( void );	// death.cpp

namespace
{
constexpr float kChatTextScale = 1.5f;	// times the engine console font (tuned on screenshots: about 16 px at 1600 x 900, as the mock-up)
constexpr int kCacheSlots = 24;

struct Seg { std::string text; tf_chat::Rgb rgb; };
typedef std::vector<Seg> Row;

int RealParm( int parm, int fallback )
{
	const int v = RENDER_GET_PARM( parm, 0 );
	return v > 0 ? v : fallback;
}

class Painter
{
public:
	// the font and the scale for this frame; false = the console font fallback (Width and Draw still work)
	void Prepare( float hs )
	{
		char key[96];
		snprintf( key, sizeof( key ), "%d|%d|%d|%d|%d", (int)( hs * 1000.0f ), (int)CVAR_GET_FLOAT( "con_fontsize" ), (int)( CVAR_GET_FLOAT( "con_fontscale" ) * 100.0f ), ScreenWidth, ScreenHeight );
		m_hs = hs;
		if( !strcmp( key, m_key ))
			return;
		Clear();
		snprintf( m_key, sizeof( m_key ), "%s", key );
		m_ok = LoadFont();
		m_mult = kChatTextScale * hs;
		if( !m_ok )
			gEngfuncs.Con_DPrintf( "TFCHAT client font not matched: the console font is used at its own size\n" );
	}

	void Clear()
	{
		for( int i = 0; i < kCacheSlots; i++ )
		{
			char name[24];
			snprintf( name, sizeof( name ), "*tfchat_%d", i );
			tf_tex::Release( m_slot[i].tex, name, "chat" );
			m_slot[i].text.clear();
		}
		if( m_file )
		{
			FREE_FILE( m_file );
			m_file = nullptr;
		}
		m_key[0] = 0;
		m_ok = false;
	}

	int LineHeight()
	{
		if( m_ok )
			return (int)( tf_scaled_text::EngineHeight( m_view, m_fontScale ) * m_mult + 0.5f );
		int w = 0, h = 0;
		GetConsoleStringSize( "Ag", &w, &h );
		return (int)( h * m_hs + 0.5f );
	}

	int Width( const std::string &s )
	{
		if( s.empty())
			return 0;
		if( m_ok )
		{
			int w = 0, h = 0;
			return tf_scaled_text::BakedSize( m_view, s.c_str(), m_fontScale, m_mult, w, h ) ? w : 0;
		}
		int w = 0, h = 0;
		GetConsoleStringSize( s.c_str(), &w, &h );
		return (int)( w * m_hs + 0.5f );
	}

	// x, y in real pixels (top-left of the text); returns nothing
	void Draw( int x, int y, const std::string &s, tf_chat::Rgb c, float alpha )
	{
		if( s.empty() || alpha <= 0.0f )
			return;
		Slot *slot = m_ok ? Ensure( s ) : nullptr;
		if( !slot )
		{
			DrawSetTextColor( c.r / 255.0f * alpha, c.g / 255.0f * alpha, c.b / 255.0f * alpha );
			DrawConsoleString( (int)( x / m_hs ), (int)( y / m_hs ), const_cast<char *>( s.c_str()));
			return;
		}
		GL_Bind( 0, slot->tex );
		gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
		gEngfuncs.pTriAPI->CullFace( TRI_NONE );
		const int shadow = m_hs >= 1.5f ? 2 : 1;
		Quad( x + shadow, y + shadow, slot->w, slot->h, 0, 0, 0, (int)( 190.0f * alpha ));
		Quad( x, y, slot->w, slot->h, c.r, c.g, c.b, (int)( 255.0f * alpha ));
		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	}

private:
	struct Slot { std::string text; TextureHandle tex; int w = 0, h = 0; unsigned used = 0; };

	bool LoadFont()
	{
		float scale = CVAR_GET_FLOAT( "con_fontscale" );
		if( scale < 1.0f )
			scale = 1.0f;
		int num = (int)CVAR_GET_FLOAT( "con_fontsize" );
		num = num < 0 ? 0 : ( num > 2 ? 2 : num );
		const char *charset = CVAR_GET_STRING( "con_charset" );
		char path[96];
		snprintf( path, sizeof( path ), "font%d_%s.fnt", num, ( charset && charset[0] ) ? charset : "cp1252" );
		int len = 0;
		m_file = LOAD_FILE( path, &len );
		if( !m_file )
			return false;
		static const char sample[] = "The quick brown fox jumps over the lazy dog (TEAM)";
		int ew = 0, eh = 0;
		GetConsoleStringSize( sample, &ew, &eh );
		if( hud_font::ParseQFont( m_file, len, m_view ) && tf_scaled_text::EngineWidth( m_view, sample, scale ) == ew && tf_scaled_text::EngineHeight( m_view, scale ) == eh )
		{
			m_fontScale = scale;
			return true;
		}
		FREE_FILE( m_file );
		m_file = nullptr;
		return false;
	}

	Slot *Ensure( const std::string &s )
	{
		m_clock++;
		int free = -1, oldest = 0;
		for( int i = 0; i < kCacheSlots; i++ )
		{
			char name[24];
			snprintf( name, sizeof( name ), "*tfchat_%d", i );
			if( m_slot[i].text == s && tf_tex::Valid( m_slot[i].tex, name, "chat" ))
			{
				m_slot[i].used = m_clock;
				return &m_slot[i];
			}
			if( m_slot[i].text.empty() && free < 0 )
				free = i;
			if( m_slot[i].used < m_slot[oldest].used )
				oldest = i;
		}
		const int i = free >= 0 ? free : oldest;
		char name[24];
		snprintf( name, sizeof( name ), "*tfchat_%d", i );
		tf_tex::Release( m_slot[i].tex, name, "chat" );
		m_slot[i].text.clear();
		if( !tf_scaled_text::Bake( m_view, s.c_str(), m_fontScale, m_mult, 255, 255, 255, m_rgba, tf_scaled_text::kMaxBakeW, tf_scaled_text::kMaxBakeH, m_slot[i].w, m_slot[i].h ))
			return nullptr;
		m_slot[i].tex = CREATE_TEXTURE( name, m_slot[i].w, m_slot[i].h, m_rgba, TF_NEAREST | TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
		if( !m_slot[i].tex.Initialized())
			return nullptr;
		m_slot[i].text = s;
		m_slot[i].used = m_clock;
		return &m_slot[i];
	}

	static void Quad( int x, int y, int w, int h, int r, int g, int b, int a )
	{
		gEngfuncs.pTriAPI->Color4ub( (byte)r, (byte)g, (byte)b, (byte)a );
		gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)x, (float)y, 0.0f );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)( x + w ), (float)y, 0.0f );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)( x + w ), (float)( y + h ), 0.0f );
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)x, (float)( y + h ), 0.0f );
		gEngfuncs.pTriAPI->End();
	}

	Slot m_slot[kCacheSlots];
	unsigned m_clock = 0;
	char m_key[96] = "";
	bool m_ok = false;
	float m_hs = 1.0f, m_mult = 1.0f, m_fontScale = 1.0f;
	byte *m_file = nullptr;
	hud_font::QFontView m_view;
	byte m_rgba[tf_scaled_text::kMaxBakeW * tf_scaled_text::kMaxBakeH * 4];
};

Painter g_painter;

void Append( Row &row, const std::string &text, tf_chat::Rgb rgb )
{
	if( !row.empty() && row.back().rgb.r == rgb.r && row.back().rgb.g == rgb.g && row.back().rgb.b == rgb.b )
		row.back().text += text;
	else
		row.push_back( { text, rgb } );
}

int RowWidth( const Row &r )
{
	int w = 0;
	for( const Seg &s : r )
		w += g_painter.Width( s.text );
	return w;
}

// the rows of one line, wrapped at word boundaries to maxW (real pixels)
std::vector<Row> Wrap( const tf_chat_history::Entry &e, int maxW )
{
	std::vector<Row> rows( 1 );
	tf_chat::Rgb text = tf_chat::kTextRgb;
	if( e.line.kind == tf_chat::LineKind::Note )
		text = tf_chat::kNoteRgb;
	else
	{
		float *nc = TF_NoTeamColor();
		const tf_chat::Rgb noTeam = { (unsigned char)( nc[0] * 255.0f ), (unsigned char)( nc[1] * 255.0f ), (unsigned char)( nc[2] * 255.0f ) };
		if( e.line.team )
			Append( rows.back(), "(TEAM) ", tf_chat::kTagRgb );
		Append( rows.back(), e.line.name, tf_chat::NameColour( e.line.teamId, noTeam ));
		if( e.line.bot )
			Append( rows.back(), " BOT", tf_chat::kTagRgb );
		Append( rows.back(), ": ", text );
	}
	std::vector<std::string> words;
	std::string word;
	for( char c : e.line.text )
	{
		if( c == ' ' )
		{
			if( !word.empty()) words.push_back( word );
			word.clear();
		}
		else
			word += c;
	}
	if( !word.empty()) words.push_back( word );
	std::vector<bool> has( 1, false );	// the row already holds a word of the text (the next one needs a space before it)
	for( const std::string &w : words )
	{
		std::string piece = w;
		while( true )
		{
			const std::string add = ( has.back() ? " " : "" ) + piece;
			if( RowWidth( rows.back()) + g_painter.Width( add ) <= maxW )
			{
				Append( rows.back(), add, text );
				has.back() = true;
				break;
			}
			if( RowWidth( rows.back()) > 0 && g_painter.Width( piece ) <= maxW )
			{
				rows.push_back( Row());	// the word goes to the next row
				has.push_back( false );
				continue;
			}
			// a word wider than a row: cut it where it fits
			const int room = maxW - RowWidth( rows.back());
			int fit = (int)piece.size() - 1;
			while( fit > 1 && g_painter.Width( piece.substr( 0, fit )) > room )
				fit--;
			if( fit < 1 ) fit = 1;
			Append( rows.back(), piece.substr( 0, fit ), text );
			piece = piece.substr( fit );
			rows.push_back( Row());
			has.push_back( false );
			if( piece.empty())
			{
				rows.pop_back();
				has.pop_back();
				break;
			}
		}
	}
	return rows;
}
}

int CHudChat::Init( void )
{
	m_iFlags |= HUD_ACTIVE | HUD_INTERMISSION;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudChat::VidInit( void )
{
	g_painter.Clear();
	return 1;
}

int CHudChat::Draw( float flTime )
{
	tf_chat_client::Frame();
	if( !tf_chat_client::InGame() || gEngfuncs.pfnGetCvarFloat( "tf_chat_open" ) != 0.0f || gEngfuncs.pfnGetCvarFloat( "tf_loadout_screen_open" ) != 0.0f )	// P15da.3
		return 1;
	const tf_chat_history::Entry *f[tf_chat::kFloatLines];
	const int n = tf_chat_client::Floating( flTime, f, tf_chat::kFloatLines );
	if( !n )
		return 1;
	const hud_panels::Metrics m = HUD_PanelMetrics();
	const hud_panels::HealthLayout L = hud_panels::LayoutHealth( m );
	const float hs = m.hudScale >= 1.0f ? m.hudScale : 1.0f;
	g_painter.Prepare( hs );
	const int lineH = g_painter.LineHeight() + (int)( 3.0f * hs );
	const int x0 = L.box.x;
	const int maxW = (int)( m.screenW * 0.40f );
	int y = L.box.y - (int)( 10.0f * hs );	// the bottom edge of the newest row
	for( int i = n - 1; i >= 0; i-- )
	{
		const float a = tf_chat::FloatAlpha( flTime - f[i]->at );
		const std::vector<Row> rows = Wrap( *f[i], maxW );
		y -= (int)rows.size() * lineH;
		for( size_t r = 0; r < rows.size(); r++ )
		{
			const int ry = y + (int)r * lineH;
			const int w = RowWidth( rows[r] );
			if( w > 0 )
				gEngfuncs.pfnFillRGBABlend( (int)( ( x0 - 4 * hs ) / hs ), (int)( ry / hs ), (int)( ( w + 8 * hs ) / hs ) + 1, (int)( lineH / hs ) + 1, 0, 0, 0, (int)( 105.0f * a ));
			int x = x0;
			for( const Seg &s : rows[r] )
			{
				g_painter.Draw( x, ry + (int)( 1.5f * hs ), s.text, s.rgb, a );
				x += g_painter.Width( s.text );
			}
		}
	}
	return 1;
}
