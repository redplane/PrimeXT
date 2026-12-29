/*
tf_zombie_hud.cpp - Tactical Force P15ci.2: the client side of the zombie HUD (see tf_zombie_hud.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_zombie_hud.h"
#include "tf_zombie_rules.h"
#include "tf_survivor_rules.h"
#include "tf_nemesis_rules.h"
#include "tf_zombie_class.h"
#include "tf_scaled_text.h"
#include "tf_owned_texture.h"
#include "triangleapi.h"
#include "enginecallback.h"
#include <stdio.h>
#include <string.h>

namespace tf_zombie_hud
{
namespace
{
int g_health = -1;
int g_phase = 0, g_left = 0;
int g_skillState = 0;
float g_skillEnd = 0.0f;	// client time at which the Active or Cooldown state ends
int g_cue = 0;
float g_cueUntil = 0.0f;
int g_kind = 0;				// P15cr.4: 0 Classic, 1 Survivor, 2 Nemesis (P15cs.1)
int g_maxHealth = -1;			// P15cs.1: his start health, -1 none
bool g_mix = false;			// P15cr.4: the match type is Mix
float g_pickAt = -100.0f;	// P15cr.4: the client time the pick of a Survivor round was seen

// P15ci.6: the countdown text, baked from the console font at 1.25 times the engine size, white
TextureHandle g_cdTex;
const char kCdTexName[] = "*tfzm_countdown";
int g_cdW = 0, g_cdH = 0;		// the bitmap size in real pixels
char g_cdKey[160] = "";		// what the bitmap was made for: text, font, scale, screen size
byte g_cdRgba[tf_scaled_text::kMaxBakeW * tf_scaled_text::kMaxBakeH * 4];

int RealParm( int parm, int fallback )
{
	const int v = RENDER_GET_PARM( parm, 0 );
	return v > 0 ? v : fallback;
}

// the console font file the engine draws pfnDrawConsoleString with (cl_font.c / console.c): font<con_fontsize>_<con_charset>.fnt
// true only when its metrics reproduce the engine's own width and height of this very string, so a font we cannot match is never drawn wrong
bool LoadEngineFont( byte *&file, hud_font::QFontView &view, float &fontScale, const char *text )
{
	file = nullptr;
	float scale = CVAR_GET_FLOAT( "con_fontscale" );
	if( scale < 1.0f )
		scale = 1.0f;
	int num = (int)CVAR_GET_FLOAT( "con_fontsize" );
	num = num < 0 ? 0 : ( num > 2 ? 2 : num );
	const char *charset = CVAR_GET_STRING( "con_charset" );
	char path[96];
	snprintf( path, sizeof( path ), "font%d_%s.fnt", num, ( charset && charset[0] ) ? charset : "cp1252" );
	int len = 0;
	file = LOAD_FILE( path, &len );
	if( !file )
		return false;
	int ew = 0, eh = 0;
	GetConsoleStringSize( text, &ew, &eh );
	if( hud_font::ParseQFont( file, len, view ) && tf_scaled_text::EngineWidth( view, text, scale ) == ew && tf_scaled_text::EngineHeight( view, scale ) == eh )
	{
		fontScale = scale;
		return true;
	}
	gEngfuncs.Con_DPrintf( "TFZOMBIE countdown font %s does not match the engine (%d x %d): drawn at the engine size\n", path, ew, eh );
	FREE_FILE( file );
	file = nullptr;
	return false;
}

// makes (or keeps) the bitmap of this text; false when it cannot be made
bool EnsureCountdownBitmap( const char *text, float hudScale )
{
	char key[160];
	snprintf( key, sizeof( key ), "%s|%d|%d|%d|%d|%d", text, (int)( hudScale * 1000.0f ), (int)CVAR_GET_FLOAT( "con_fontsize" ), (int)( CVAR_GET_FLOAT( "con_fontscale" ) * 100.0f ), ScreenWidth, ScreenHeight );
	if( tf_tex::Valid( g_cdTex, kCdTexName, "zombie_countdown" ) && !strcmp( key, g_cdKey ))
		return true;
	tf_tex::Release( g_cdTex, kCdTexName, "zombie_countdown" );
	g_cdKey[0] = 0;
	byte *file = nullptr;
	hud_font::QFontView view;
	float fontScale = 1.0f;
	if( !LoadEngineFont( file, view, fontScale, text ))
		return false;
	const bool baked = tf_scaled_text::Bake( view, text, fontScale, tf_scaled_text::kCountdownScale * hudScale, tf_scaled_text::kCountdownR, tf_scaled_text::kCountdownG, tf_scaled_text::kCountdownB, g_cdRgba, tf_scaled_text::kMaxBakeW, tf_scaled_text::kMaxBakeH, g_cdW, g_cdH );
	FREE_FILE( file );
	if( !baked )
		return false;
	g_cdTex = CREATE_TEXTURE( kCdTexName, g_cdW, g_cdH, g_cdRgba, TF_NEAREST | TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
	if( !g_cdTex.Initialized())
		return false;
	snprintf( g_cdKey, sizeof( g_cdKey ), "%s", key );
	gEngfuncs.Con_DPrintf( "TFZOMBIE countdown text \"%s\" bitmap %dx%d (engine size x%.2f x hud scale %.2f)\n", text, g_cdW, g_cdH, tf_scaled_text::kCountdownScale, hudScale );
	return true;
}

void QuadAt( int x, int y, int w, int h, int r, int g, int b )
{
	gEngfuncs.pTriAPI->Color4ub( (byte)r, (byte)g, (byte)b, 255 );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)x, (float)y, 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)( x + w ), (float)y, 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)( x + w ), (float)( y + h ), 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)x, (float)( y + h ), 0.0f );
	gEngfuncs.pTriAPI->End();
}

// P15ci.6: the countdown "Zombies appear in N": 25 % bigger than the console font, white, centred, on its dark panel; false when the bitmap cannot be made (the caller draws the old small text, still white)
bool DrawCountdownBig( const char *text )
{
	const int realW = RealParm( PARM_SCREEN_WIDTH, ScreenWidth ), realH = RealParm( PARM_SCREEN_HEIGHT, ScreenHeight );
	const float hs = ScreenHeight > 0 ? (float)realH / (float)ScreenHeight : 1.0f;
	if( !EnsureCountdownBitmap( text, hs ))
		return false;
	const int x = ( realW - g_cdW ) / 2, y = (int)( (float)( ScreenHeight / 4 ) * hs + 0.5f );
	const int padX = (int)( 12.0f * hs + 0.5f ), padY = (int)( 6.0f * hs + 0.5f );
	// the panel in HUD units (FillRGBA), the text in real pixels (TriAPI)
	FillRGBA( (int)( (float)( x - padX ) / hs + 0.5f ), (int)( (float)( y - padY ) / hs + 0.5f ), (int)( (float)( g_cdW + 2 * padX ) / hs + 0.5f ), (int)( (float)( g_cdH + 2 * padY ) / hs + 0.5f ), 0, 0, 0, 120 );
	GL_Bind( 0, g_cdTex );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	const int shadow = hs >= 1.5f ? 2 : 1;
	QuadAt( x + shadow, y + shadow, g_cdW, g_cdH, 0, 0, 0 );
	QuadAt( x, y, g_cdW, g_cdH, tf_scaled_text::kCountdownR, tf_scaled_text::kCountdownG, tf_scaled_text::kCountdownB );
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	return true;
}
}

int MsgTFZombie( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int kind = READ_BYTE();
	if( kind == 1 )	// P15ci.4: a refusal cue: 1 not ready, 2 not enough health
	{
		const int cue = READ_BYTE();
		END_READ();
		g_cue = cue;
		g_cueUntil = gEngfuncs.GetClientTime() + 1.5f;
		gEngfuncs.pfnPlaySoundByName( "common/wpn_denyselect.wav", 0.6f );
		return 1;
	}
	const int phase = READ_BYTE();	// P15ci.3
	const int left = READ_BYTE();	// P15ci.3
	const int health = READ_SHORT();
	const int skillState = READ_BYTE();	// P15ci.4
	const int skillTenths = READ_BYTE();	// P15ci.4
	int roundKind = 0, flags = 0, maxHealth = -1;
	if( iSize >= 9 )	// P15cr.4: an older 7-byte message means a Classic round
	{
		roundKind = READ_BYTE();
		flags = READ_BYTE();
	}
	if( iSize >= 11 )	// P15cs.1: an older 9-byte message has no max health (4 health cells)
		maxHealth = READ_SHORT();
	END_READ();
	const int newPhase = phase > 3 ? 0 : phase;
	if( newPhase == 3 && g_phase == 1 && ( roundKind == 1 || roundKind == 2 ))	// P15cr.4 / P15cs.1: the countdown just ended in a Survivor or Nemesis round: the pick text
		g_pickAt = gEngfuncs.GetClientTime();
	g_kind = ( roundKind == 1 || roundKind == 2 ) ? roundKind : 0;	// anything else is Classic
	if( roundKind != g_kind || maxHealth != g_maxHealth )
		gEngfuncs.Con_DPrintf( "TFZOMBIE msg kind=%d maxHealth=%d health=%d phase=%d\n", roundKind, maxHealth, health, phase );
	g_maxHealth = ( health >= 0 && maxHealth > 0 ) ? ( maxHealth > tf_zombie_rules::kMaxWireHealth ? tf_zombie_rules::kMaxWireHealth : maxHealth ) : -1;
	g_mix = ( flags & 1 ) != 0;
	g_skillState = skillState > 2 ? 0 : skillState;
	g_skillEnd = gEngfuncs.GetClientTime() + (float)skillTenths * 0.1f;
	g_phase = phase > 3 ? 0 : phase;
	g_left = left;
	g_health = health < 0 ? -1 : ( health > tf_zombie_rules::kMaxWireHealth ? tf_zombie_rules::kMaxWireHealth : health );
	return 1;
}

State Save( void )
{
	return State{ g_health, g_phase, g_left, g_skillState, g_cue, g_skillEnd, g_cueUntil, g_kind, g_mix, g_pickAt, g_maxHealth };
}

void Restore( const State &s )
{
	g_health = s.health;
	g_phase = s.phase;
	g_left = s.left;
	g_skillState = s.skillState;
	g_cue = s.cue;
	g_skillEnd = s.skillEnd;
	g_cueUntil = s.cueUntil;
	g_kind = s.kind;
	g_mix = s.mix;
	g_pickAt = s.pickAt;
	g_maxHealth = s.maxHealth;
}

void Reset( void )
{
	g_health = -1;
	g_phase = 0;
	g_left = 0;
	g_skillState = 0;
	g_skillEnd = 0.0f;
	g_cue = 0;
	g_cueUntil = 0.0f;
	g_kind = 0;
	g_mix = false;
	g_pickAt = -100.0f;
	g_maxHealth = -1;
}

int SkillState( void )
{
	return g_skillState;
}

float SkillLeft( void )
{
	if( g_skillState == 0 )
		return 0.0f;
	const float left = g_skillEnd - gEngfuncs.GetClientTime();
	return left > 0.0f ? left : 0.0f;
}

void DrawSkillBar( int x, int y, int w )
{
	if( g_health < 0 || w <= 0 )
		return;
	const tf_zombie_class::Def *d = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	if( !d || d->skill.kind == tf_zombie_class::SkillKind::None )
		return;
	const float left = SkillLeft();
	// the client counts down alone: a state that ran out on this side is shown as the next one until the server's message arrives
	int state = g_skillState;
	if( state == 1 && left <= 0.0f )
		state = 2;
	char text[32];
	const int tenths = (int)( left * 10.0f + 0.999f );
	tf_zombie_class::SkillText( state, tenths, text, sizeof( text ));
	float frac = 1.0f, r = 0.35f, g = 0.8f, b = 0.35f;	// Ready: full, green
	if( state == 1 )	// Active: drains over its duration, orange
	{
		frac = d->skill.duration > 0.0f ? left / d->skill.duration : 0.0f;
		r = 1.0f; g = 0.65f; b = 0.15f;
	}
	else if( state == 2 )	// Cooldown: fills while it recovers, grey-red
	{
		frac = d->skill.cooldown > 0.0f ? 1.0f - left / d->skill.cooldown : 1.0f;
		r = 0.6f; g = 0.25f; b = 0.25f;
	}
	frac = frac < 0.0f ? 0.0f : ( frac > 1.0f ? 1.0f : frac );
	const int barH = 8, textH = 18, gap = 4;
	const int barY = y - gap - barH;
	FillRGBA( x, barY, w, barH, 0, 0, 0, 150 );
	FillRGBA( x + 1, barY + 1, (int)( (float)( w - 2 ) * frac ), barH - 2, (int)( r * 255.0f ), (int)( g * 255.0f ), (int)( b * 255.0f ), 220 );
	const int ty = barY - textH;
	gEngfuncs.pfnDrawSetTextColor( 0.0f, 0.0f, 0.0f );
	DrawConsoleString( x + 1, ty + 1, text );
	gEngfuncs.pfnDrawSetTextColor( r + 0.2f > 1.0f ? 1.0f : r + 0.2f, g + 0.2f > 1.0f ? 1.0f : g + 0.2f, b + 0.2f > 1.0f ? 1.0f : b + 0.2f );
	DrawConsoleString( x, ty, text );
}

int RoundKind( void )
{
	return g_kind;
}

bool MixMatch( void )
{
	return g_mix;
}

bool PickTextShown( void )
{
	const float t = gEngfuncs.GetClientTime() - g_pickAt;
	return ( g_kind == 1 || g_kind == 2 ) && t >= 0.0f && t < tf_survivor_rules::kPickTextSeconds;
}

bool TeammatesAreNemeses( void )
{
	return g_kind == 2 && g_phase == 3 && g_health >= 0;
}

int WirePhase( void )
{
	return g_phase;
}

int CountdownLeft( void )
{
	return g_left;
}

void DrawCentreText( void )
{
	char text[64];
	if( g_cue > 0 && gEngfuncs.GetClientTime() < g_cueUntil )	// P15ci.4: "SKILL NOT READY" / "NOT ENOUGH HEALTH", under the centre text
	{
		const char *cue = tf_zombie_class::SkillCueText( g_cue );
		if( cue )
		{
			const int clen = ConsoleStringLen( cue );
			const int cx = ( ScreenWidth - clen ) / 2, cy = ScreenHeight / 4 + 40;
			FillRGBA( cx - 12, cy - 6, clen + 24, 26, 0, 0, 0, 120 );
			gEngfuncs.pfnDrawSetTextColor( 0.0f, 0.0f, 0.0f );
			DrawConsoleString( cx + 1, cy + 1, cue );
			gEngfuncs.pfnDrawSetTextColor( 1.0f, 0.4f, 0.3f );
			DrawConsoleString( cx, cy, cue );
		}
	}
	const tf_zombie_type::RoundKind kind = g_kind == 1 ? tf_zombie_type::RoundKind::Survivor : ( g_kind == 2 ? tf_zombie_type::RoundKind::Nemesis : tf_zombie_type::RoundKind::Classic );
	// P15cr.4: at the pick of a Survivor round every player sees what he is for 3 s (a spectator sees nothing)
	if( PickTextShown())
	{
		const char *pick = tf_survivor_rules::PickText( kind, IsZombie(), IsZombie() || gHUD.m_Health.m_iHealth > 0 );
		if( pick )
		{
			if( !DrawCountdownBig( pick ))
			{
				const int plen = ConsoleStringLen( pick );
				const int px = ( ScreenWidth - plen ) / 2, py = ScreenHeight / 4;
				FillRGBA( px - 12, py - 6, plen + 24, 26, 0, 0, 0, 120 );
				gEngfuncs.pfnDrawSetTextColor( 1.0f, 1.0f, 1.0f );
				DrawConsoleString( px, py, pick );
			}
			return;
		}
	}
	const int textLen = tf_survivor_rules::CentreText( g_phase, g_left, kind, text, sizeof( text ));
	if( textLen <= 0 )
		return;
	// P15cr.4 (A8): in a Mix match a second line names the kind of this round, under the countdown and the wait text
	const char *mixLine = tf_survivor_rules::MixLine( g_mix, g_phase, kind );
	const auto drawMix = [&]( int top )
	{
		if( !mixLine )
			return;
		const int mlen = ConsoleStringLen( mixLine );
		const int mx = ( ScreenWidth - mlen ) / 2;
		FillRGBA( mx - 12, top - 4, mlen + 24, 26, 0, 0, 0, 120 );
		gEngfuncs.pfnDrawSetTextColor( 0.0f, 0.0f, 0.0f );
		DrawConsoleString( mx + 1, top + 1, mixLine );
		const bool nem = kind == tf_zombie_type::RoundKind::Nemesis;	// P15cs.1: the Mix line of a Nemesis round is red
		gEngfuncs.pfnDrawSetTextColor( kind == tf_zombie_type::RoundKind::Survivor ? 0.45f : ( nem ? 1.0f : 0.95f ), kind == tf_zombie_type::RoundKind::Survivor ? 0.85f : ( nem ? 0.25f : 0.55f ), kind == tf_zombie_type::RoundKind::Survivor ? 1.0f : ( nem ? 0.2f : 0.35f ));
		DrawConsoleString( mx, top, mixLine );
	};
	const bool countdown = g_phase == 1;	// P15ci.6: only the countdown is big and white; "Waiting for players" keeps the small yellow text
	if( countdown && DrawCountdownBig( text ))
	{
		const float hs = ScreenHeight > 0 ? (float)RealParm( PARM_SCREEN_HEIGHT, ScreenHeight ) / (float)ScreenHeight : 1.0f;
		drawMix( ScreenHeight / 4 + (int)( (float)( g_cdH + 12 ) / hs + 0.5f ) + 12 );
		return;
	}
	const int len = ConsoleStringLen( text );
	const int x = ( ScreenWidth - len ) / 2, y = ScreenHeight / 4;
	FillRGBA( x - 12, y - 6, len + 24, 26, 0, 0, 0, 120 );
	gEngfuncs.pfnDrawSetTextColor( 0.0f, 0.0f, 0.0f );
	DrawConsoleString( x + 1, y + 1, text );
	if( countdown )	// the bitmap could not be made: the small text, but white
		gEngfuncs.pfnDrawSetTextColor( tf_scaled_text::kCountdownR / 255.0f, tf_scaled_text::kCountdownG / 255.0f, tf_scaled_text::kCountdownB / 255.0f );
	else
		gEngfuncs.pfnDrawSetTextColor( 1.0f, 0.85f, 0.2f );
	DrawConsoleString( x, y, text );
	drawMix( y + 34 );
}

bool IsZombie( void )
{
	return g_health >= 0;
}

int Health( void )
{
	return g_health;
}

int MaxHealth( void )
{
	return g_maxHealth;
}

int DisplayHealth( int stockHealth )
{
	return g_health >= 0 ? g_health : stockHealth;
}

int DisplayArmour( int stockArmour )
{
	return g_health >= 0 ? 0 : stockArmour;
}
}
