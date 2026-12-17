/*
hud_kill_mark.cpp - Tactical Force P15ca.6: the kill mark image
TFKillMark (one byte, tf_kill_mark::Mark) comes from the server, which decides it per kill for the killer, the planter or the defuser only. The image is drawn as the
human's TFM_EffectKiller plugin drew it (MMCL_DrawTGA, white, one channel): opaque for 2.5 s, then a linear fade over 2.5 s; a new mark replaces the one on screen at
once. gfx/icons/killmarks/<name>.tga are imported dev assets (never committed): a missing file draws nothing and logs TFKILLMARK missing <path> once.
Drawn while alive and dead (as the mission image); hidden while the Tab scoreboard is held. Images only, no sound.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "parsemsg.h"
#include "tf_kill_mark.h"
#include <string.h>

DECLARE_MESSAGE( m_KillMark, TFKillMark )

namespace {
// The TriAPI never touches GL_ALPHA_TEST (see hud_mission_result.cpp, hud_minimap.cpp P14u): a stale GREATER 0.5 would cut the soft edges and the fade of the image.
void AlphaTest( bool on )
{
	SpriteHandle spr = gHUD.m_hHudError ? gHUD.m_hHudError : gHUD.GetSprite( gHUD.m_HUD_number_0 );
	if( !spr )
		return;
	wrect_t rc = { 0, 1, 0, 1 };
	SPR_Set( spr, 255, 255, 255 );
	if( on )
		SPR_Draw( 0, -4096, -4096, &rc );
	else
		SPR_DrawAdditive( 0, -4096, -4096, &rc );
}

#ifdef TF_DEV_TESTS
float g_shotDelay = 0.0f;	// tf_dev_killmark_shot <seconds>: a screenshot that many seconds after a mark appears (the placement evidence)

void DevKillMark_f( void )
{
	const char *a = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	if( !Q_stricmp( a, "off" ))
	{
		gHUD.m_KillMark.Show( 0 );
		return;
	}
	const tf_kill_mark::Mark m = tf_kill_mark::FromName( a );
	if( m == tf_kill_mark::Mark::None )
	{
		gEngfuncs.Con_Printf( "usage: tf_dev_killmark <off|kill_1..kill_8|headshot|knife_kill|grenade_kill|first_kill|last_kill|revenge|set_c4|defused_c4>\n" );
		return;
	}
	gHUD.m_KillMark.Show( (int)m );
}

void DevKillMarkShot_f( void )
{
	g_shotDelay = gEngfuncs.Cmd_Argc() > 1 ? (float)atof( gEngfuncs.Cmd_Argv( 1 )) : 0.0f;
	gEngfuncs.Con_Printf( "tf_dev_killmark_shot %.1f\n", g_shotDelay );
}
#endif
}

int CHudKillMark::Init( void )
{
	HOOK_MESSAGE( TFKillMark );
	m_iFlags |= HUD_ACTIVE;
	m_mark = 0;
	m_shownAt = 0.0;
	m_shotPending = false;
	memset( m_missingLogged, 0, sizeof( m_missingLogged ));
	for( int i = 0; i < kCount; i++ )
	{
		m_tex[i] = TextureHandle::Null();
		m_minCol[i] = m_maxCol[i] = -1;
	}
	gHUD.AddHudElem( this );
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_dev_killmark", DevKillMark_f );
	gEngfuncs.pfnAddCommand( "tf_dev_killmark_shot", DevKillMarkShot_f );
#endif
	return 1;
}

int CHudKillMark::VidInit( void )
{
	m_mark = 0;		// a new level / connection: no image
	m_shotPending = false;
	for( int i = 1; i < kCount; i++ )
		m_tex[i] = LOAD_TEXTURE( tf_kill_mark::ImagePath( (tf_kill_mark::Mark)i ), NULL, 0, TF_NOMIPMAP | TF_CLAMP );
	for( int i = 1; i < kCount; i++ )
	{
		// the art sits in a different part of each canvas: measure its visible columns so Draw can centre the art, not the canvas
		m_minCol[i] = m_maxCol[i] = -1;
		int len = 0;
		byte *file = gEngfuncs.COM_LoadFile( tf_kill_mark::ImagePath( (tf_kill_mark::Mark)i ), 5, &len );
		if( !file )
			continue;
		tf_kill_mark::Extent e = tf_kill_mark::kWholeCanvas;
		if( tf_kill_mark::MeasureTga( file, len, e ))
		{
			m_minCol[i] = e.minCol;
			m_maxCol[i] = e.maxCol;
		}
		else
			gEngfuncs.Con_DPrintf( "TFKILLMARK unmeasurable %s (canvas centre used)\n", tf_kill_mark::ImagePath( (tf_kill_mark::Mark)i ));
		gEngfuncs.COM_FreeFile( file );
	}
	return 1;
}

void CHudKillMark::Show( int mark )
{
	m_mark = tf_kill_mark::IsValid( mark ) ? mark : 0;
	m_shownAt = gEngfuncs.GetClientTime();
#ifdef TF_DEV_TESTS
	m_shotPending = m_mark != 0 && g_shotDelay > 0.0f;
#endif
}

int CHudKillMark::MsgFunc_TFKillMark( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int mark = READ_BYTE();
	END_READ();
	Show( mark );
	gEngfuncs.Con_DPrintf( "TFKILLMARK client mark=%s\n", tf_kill_mark::Name( (tf_kill_mark::Mark)m_mark ));
	return 1;
}

int CHudKillMark::Draw( float flTime )
{
	if( !m_mark )
		return 1;
	const float since = (float)( gEngfuncs.GetClientTime() - m_shownAt );
	const float alpha = tf_kill_mark::Alpha( since );
	if( alpha <= 0.0f )
	{
		m_mark = 0;
		return 1;
	}
	if( gHUD.m_Scoreboard.m_iShowscoresHeld )
		return 1;
	if( !m_tex[m_mark].Initialized( ))
	{
		if( !m_missingLogged[m_mark] )
		{
			m_missingLogged[m_mark] = true;
			gEngfuncs.Con_DPrintf( "TFKILLMARK missing %s\n", tf_kill_mark::ImagePath( (tf_kill_mark::Mark)m_mark ));
		}
		return 1;
	}

	const tf_kill_mark::Rect r = tf_kill_mark::Place( ScreenWidth, ScreenHeight, tf_kill_mark::Extent{ m_minCol[m_mark], m_maxCol[m_mark] } );
	AlphaTest( false );	// blend only
	GL_Bind( 0, m_tex[m_mark] );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, alpha );	// white (untinted); the shape comes from the TGA alpha, the fade from the colour alpha
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)r.x, (float)r.y, 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)( r.x + r.w ), (float)r.y, 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)( r.x + r.w ), (float)( r.y + r.h ), 0.0f );
	gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( (float)r.x, (float)( r.y + r.h ), 0.0f );
	gEngfuncs.pTriAPI->End();
	AlphaTest( true );
#ifdef TF_DEV_TESTS
	if( m_shotPending && since >= g_shotDelay )
	{
		m_shotPending = false;
		gEngfuncs.Con_Printf( "TFKILLMARK client screenshot mark=%s since=%.2f alpha=%.2f\n", tf_kill_mark::Name( (tf_kill_mark::Mark)m_mark ), since, alpha );
		gEngfuncs.pfnClientCmd( "screenshot" );
	}
#endif
	return 1;
}
