/*
hud_bomb_notify.cpp - Tactical Force P15g: the bomb-planted notification (gfx/icons/bomb_notification.tga, top centre)
P15k: the image sits in a circle (the HP / AMMO box drawing, solid while the bomb is planted) left of the round-timer frame; only the glyph pulses.
While a bomb is planted every human client draws the image, pulsing once a second and tinted green to red as the timer runs out, like the
TFM_BombNotification plugin (rules in tf_bomb_notify.h). The TFBomb message (P15e) carries no position, only state and timing; the plant time on
the client clock is stamp - elapsed. Multiplayer bomb defuse only (gHUD.m_tfMode == 1).
The engine TriAPI cannot fade a textured quad by vertex alpha (kRenderTransTexture multiplies the colour by alpha and sends alpha 1), so the fade uses
copies of the decoded image with scaled texture alpha, made when first needed; the vertex colour is the band colour.
Test build: tf_dev_bomb_notify <elapsed> [timer] [freeze] | off, tf_dev_bomb_notify_scale, tf_dev_bomb_notify_y.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "tf_bomb_notify.h"
#include "hud_panels.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tf_owned_texture.h"
#include <vector>

namespace
{
const int kLevels = 32;	// alpha steps of the fade (level kLevels - 1 is the image as it is)
const char *kImage = "gfx/icons/bomb_notification.tga";

struct Image
{
	std::vector<unsigned char> rgba;	// decoded, top-down
	int w = 0, h = 0;
	TextureHandle tex[kLevels];
	bool loaded = false, missing = false;
};
Image g_img;

#ifdef TF_DEV_TESTS
struct Dev { bool on = false, freeze = false; double plantAt = 0.0; float timer = 45.0f, frozenElapsed = 0.0f; };
Dev g_dev;
cvar_t *g_cvScale, *g_cvY;

void BombNotify_f( void )
{
	const char *a = gEngfuncs.Cmd_Argv( 1 );
	if( gEngfuncs.Cmd_Argc() < 2 || !strcmp( a, "off" ))
	{
		g_dev.on = false;
		gEngfuncs.Con_Printf( "tf_dev_bomb_notify off\n" );
		return;
	}
	g_dev.on = true;
	g_dev.frozenElapsed = (float)atof( a );
	g_dev.plantAt = gEngfuncs.GetClientTime() - g_dev.frozenElapsed;
	g_dev.timer = gEngfuncs.Cmd_Argc() > 2 ? (float)atof( gEngfuncs.Cmd_Argv( 2 )) : 45.0f;
	g_dev.freeze = gEngfuncs.Cmd_Argc() > 3 && !strcmp( gEngfuncs.Cmd_Argv( 3 ), "freeze" );
	gEngfuncs.Con_Printf( "tf_dev_bomb_notify elapsed=%.2f timer=%.0f%s\n", g_dev.frozenElapsed, g_dev.timer, g_dev.freeze ? " frozen" : "" );
}
#endif

void FreeTextures( void )
{
	for( int i = 0; i < kLevels; i++ )
	{
		char name[32];
		snprintf( name, sizeof( name ), "*tfbombnotify_%d", i );
		tf_tex::Release( g_img.tex[i], name, "bomb_notify" );	// P15ca.19: only a texture this element still owns
	}
}

bool LoadImage( void )
{
	if( g_img.loaded ) return true;
	if( g_img.missing ) return false;
	int len = 0;
	byte *file = LOAD_FILE( kImage, &len );
	if( !file )
	{
		g_img.missing = true;
		gEngfuncs.Con_DPrintf( "TFBOMBHUD missing %s\n", kImage );
		return false;
	}
	std::vector<unsigned char> px( (size_t)tf_bomb_notify::kCanvasW * tf_bomb_notify::kCanvasH * 4 * 4 );	// room for a 512 x 256 image
	int w = 0, h = 0;
	const bool ok = tf_bomb_notify::TgaToRgba( file, (size_t)len, w, h, px.data(), px.size());
	FREE_FILE( file );
	if( !ok )
	{
		g_img.missing = true;
		gEngfuncs.Con_DPrintf( "TFBOMBHUD missing %s (not a 24 or 32-bit uncompressed TGA)\n", kImage );
		return false;
	}
	px.resize( (size_t)w * h * 4 );
	g_img.rgba.swap( px );
	g_img.w = w; g_img.h = h;
	g_img.loaded = true;
	return true;
}

// the image with its alpha scaled to level / ( kLevels - 1 ), made when first used
TextureHandle LevelTexture( int level )
{
	char name[32];
	snprintf( name, sizeof( name ), "*tfbombnotify_%d", level );
	if( tf_tex::Valid( g_img.tex[level], name, "bomb_notify" ))
		return g_img.tex[level];
	std::vector<unsigned char> px( g_img.rgba );
	for( size_t i = 3; i < px.size(); i += 4 )
		px[i] = (unsigned char)( ( px[i] * level + ( kLevels - 1 ) / 2 ) / ( kLevels - 1 ));
	g_img.tex[level] = CREATE_TEXTURE( name, g_img.w, g_img.h, px.data(), TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
	return g_img.tex[level];
}

void DrawImage( const tf_bomb_notify::Look &look, const tf_bomb_notify::Rect &rc )
{
	int level = (int)( look.alpha * ( kLevels - 1 ) + 0.5f );
	if( level <= 0 ) return;
	if( level > kLevels - 1 ) level = kLevels - 1;
	const TextureHandle tex = LevelTexture( level );
	if( !tex.Initialized( )) return;
	GL_Bind( 0, tex );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4f( look.r / 255.0f, look.g / 255.0f, look.b / 255.0f, 1.0f );	// alpha comes from the texture
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	const float x0 = (float)rc.x, y0 = (float)rc.y, x1 = (float)( rc.x + rc.w ), y1 = (float)( rc.y + rc.h );
	gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( x0, y0, 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( x1, y0, 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( x1, y1, 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( x0, y1, 0.0f );
	gEngfuncs.pTriAPI->End();
}
}

#ifdef TF_DEV_TESTS
// the round clock shows the dev bomb time too (screenshots of the colour stages without a plant)
bool HUD_BombNotifyDev( float &elapsed, float &timer )
{
	if( !g_dev.on ) return false;
	elapsed = g_dev.freeze ? g_dev.frozenElapsed : (float)( gEngfuncs.GetClientTime() - g_dev.plantAt );
	timer = g_dev.timer;
	return true;
}
#endif

int CHudBombNotify::Init( void )
{
	m_iFlags |= HUD_ACTIVE;
	m_active = false;
	m_hiddenAt = -1.0f;
	m_lastPulse = -1;
	m_plantAt = 0.0;
	m_hideTimer = 0.0f;
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_dev_bomb_notify", BombNotify_f );
	g_cvScale = CVAR_REGISTER( "tf_dev_bomb_notify_scale", "1", 0 );
	g_cvY = CVAR_REGISTER( "tf_dev_bomb_notify_y", "0", 0 );
#endif
	gHUD.AddHudElem( this );
	return 1;
}

int CHudBombNotify::VidInit( void )
{
	if( m_active || m_hiddenAt >= 0.0f )
		gEngfuncs.Con_DPrintf( "TFBOMBHUD hide why=level\n" );
	m_active = false;
	m_hiddenAt = -1.0f;
	m_lastPulse = -1;
	FreeTextures();
	g_img.loaded = false;	// the texture handles are gone with the level; the file is read again
	g_img.missing = false;
#ifdef TF_DEV_TESTS
	g_dev.on = false;
#endif
	return 1;
}

int CHudBombNotify::Draw( float flTime )
{
	const double now = gEngfuncs.GetClientTime();
	float secs = 0.0f, timer = (float)gHUD.m_tfBombTimer;
	bool dev = false;

#ifdef TF_DEV_TESTS
	if( g_dev.on )
	{
		dev = true;
		secs = g_dev.freeze ? g_dev.frozenElapsed : (float)( now - g_dev.plantAt );
		timer = g_dev.timer;
	}
#endif
	tf_bomb_notify::Look look = { false, 0.0f, 0, 0, 0 };
	if( dev )
	{
		look = tf_bomb_notify::Pulse( secs, timer );
		m_active = false;
		m_hiddenAt = -1.0f;
	}
	else
	{
		const bool planted = gHUD.m_tfMode == 1 && gHUD.m_tfBombState == 1;
		if( planted )
		{
			const double plantAt = gHUD.m_tfBombStamp - gHUD.m_tfBombElapsed;
			if( !m_active || fabs( plantAt - m_plantAt ) > 0.5 )	// a new plant (a resend of the same plant only differs by the 0.1 s rounding)
			{
				m_active = true;
				m_plantAt = plantAt;
				m_hiddenAt = -1.0f;
				m_lastPulse = -1;
				gEngfuncs.Con_DPrintf( "TFBOMBHUD show timer=%d\n", gHUD.m_tfBombTimer );
			}
			m_hideTimer = timer;
			secs = (float)( now - m_plantAt );
			look = tf_bomb_notify::Pulse( secs, timer );
		}
		else
		{
			if( m_active )
			{
				m_active = false;
				m_hiddenAt = (float)( now - m_plantAt );
				const char *why = gHUD.m_tfBombState == 2 ? "defused" : ( gHUD.m_tfBombState == 3 ? "exploded" : "round" );
				gEngfuncs.Con_DPrintf( "TFBOMBHUD hide why=%s\n", why );
			}
			if( m_hiddenAt >= 0.0f )
			{
				timer = m_hideTimer;
				secs = (float)( now - m_plantAt );
				look = tf_bomb_notify::PulseAfterHide( secs, m_hiddenAt, m_hideTimer );
				if( secs > m_hiddenAt + 1.0f )
					m_hiddenAt = -1.0f;	// the pulse that was running has finished
			}
		}
	}

	// P15k: the circle is solid for as long as the bomb is planted (and for the pulse that finishes after a defuse, an explosion or a round end); only the glyph pulses
	const bool circle = dev || m_active || look.visible;
	if( !circle || ( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL ))
		return 1;
	const hud_panels::ClockLayout cl = hud_panels::LayoutClock( HUD_PanelMetrics( ));
	HUD_DrawBombCircle( cl.circle );
	if( !look.visible )
		return 1;
	const int k = (int)floorf( secs );
	if( k != m_lastPulse )
	{
		m_lastPulse = k;
		gEngfuncs.Con_DPrintf( "TFBOMBHUD pulse k=%d pct=%d rgb=%d,%d,%d\n", k, tf_bomb_notify::PercentLeft( k, timer ), look.r, look.g, look.b );
	}
	if( !LoadImage( ))
		return 1;

	// P15k: the glyph ink is centred in the circle (diameter = the frame height), 60 % of the frame height high
	tf_bomb_notify::Rect rc = tf_bomb_notify::PlaceInCircle( cl.circle.x, cl.circle.y, cl.circle.w );
#ifdef TF_DEV_TESTS
	{
		const float mul = g_cvScale ? g_cvScale->value : 1.0f;
		if( mul != 1.0f )
		{
			const int cx = rc.x + rc.w / 2, cy = rc.y + rc.h / 2;
			rc.w = (int)( rc.w * mul + 0.5f ); rc.h = (int)( rc.h * mul + 0.5f );
			rc.x = cx - rc.w / 2; rc.y = cy - rc.h / 2;
		}
		rc.y += g_cvY ? (int)g_cvY->value : 0;
	}
#endif
	DrawImage( look, rc );
	return 1;
}
