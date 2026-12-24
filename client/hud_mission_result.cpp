/*
hud_mission_result.cpp - Tactical Force P15h: the mission-result image at the end of a bomb-defuse round
TFMission (one byte: 0 clear, 1 success, 2 failed) comes from the server, which decides per player by team (winners success, losers failed, dead players included).
The image is drawn as the human's TFM_MissionMessage plugin drew it (MMCL_DrawTGA): untinted, fully opaque, centred, no fade, for 5 s from receipt, cleared at the
next round start (byte 0) or when the level changes (VidInit). gfx/icons/missions/mission_success.tga and mission_failed.tga are imported dev assets (never committed):
a missing file draws nothing and logs TFMISSION missing <path> once (the plugin's file_exists check). Bomb defuse only: the server sends nothing in classic.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "parsemsg.h"
#include "tf_mission_result.h"
#include <string.h>

DECLARE_MESSAGE( m_MissionResult, TFMission )

namespace {
const char *const kPath[5] = { "", "gfx/icons/missions/mission_success.tga", "gfx/icons/missions/mission_failed.tga", "gfx/icons/missions/zombie_win.tga", "gfx/icons/missions/human_win.tga" };

// The TriAPI never touches GL_ALPHA_TEST (see hud_minimap.cpp P14u): a stale GREATER 0.5 would cut the soft edges of the image. Only GL_SetRenderMode,
// reached through a sprite call, switches it; a one-pixel sprite far off screen is the way in (no engine change).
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
float g_shotDelay = 0.0f;	// tf_dev_mission_shot <seconds>: a screenshot that many seconds after an image appears (the two-client evidence)

void DevMission_f( void )
{
	const char *a = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	if( !Q_stricmp( a, "success" ))
		gHUD.m_MissionResult.Show( 1 );
	else if( !Q_stricmp( a, "failed" ))
		gHUD.m_MissionResult.Show( 2 );
	else if( !Q_stricmp( a, "zombie" ))
		gHUD.m_MissionResult.Show( 3 );
	else if( !Q_stricmp( a, "human" ))
		gHUD.m_MissionResult.Show( 4 );
	else if( !Q_stricmp( a, "off" ))
		gHUD.m_MissionResult.Show( 0 );
	else
		gEngfuncs.Con_Printf( "usage: tf_dev_mission <success|failed|zombie|human|off>\n" );
}

void DevMissionShot_f( void )
{
	g_shotDelay = gEngfuncs.Cmd_Argc() > 1 ? (float)atof( gEngfuncs.Cmd_Argv( 1 )) : 0.0f;
	gEngfuncs.Con_Printf( "tf_dev_mission_shot %.1f\n", g_shotDelay );
}
#endif
}

int CHudMissionResult::Init( void )
{
	HOOK_MESSAGE( TFMission );
	m_iFlags |= HUD_ACTIVE;
	m_result = 0;
	m_shownAt = 0.0;
	m_shotPending = false;
	memset( m_missingLogged, 0, sizeof( m_missingLogged ));
	for( int i = 0; i < 5; i++ )
		m_tex[i] = TextureHandle::Null();
	gHUD.AddHudElem( this );
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_dev_mission", DevMission_f );
	gEngfuncs.pfnAddCommand( "tf_dev_mission_shot", DevMissionShot_f );
#endif
	return 1;
}

int CHudMissionResult::VidInit( void )
{
	m_result = 0;		// a new level / connection: no image
	m_shotPending = false;
	for( int i = 1; i <= 4; i++ )
		m_tex[i] = LOAD_TEXTURE( kPath[i], NULL, 0, TF_NOMIPMAP | TF_CLAMP );
	return 1;
}

void CHudMissionResult::Show( int result )
{
	m_result = ( result >= 1 && result <= 4 ) ? result : 0;
	m_shownAt = gEngfuncs.GetClientTime();
#ifdef TF_DEV_TESTS
	m_shotPending = m_result != 0 && g_shotDelay > 0.0f;
#endif
}

int CHudMissionResult::MsgFunc_TFMission( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int result = READ_BYTE();
	END_READ();
	Show( result );
	gEngfuncs.Con_DPrintf( "TFMISSION client result=%d\n", m_result );
	return 1;
}

int CHudMissionResult::Draw( float flTime )
{
	if( !m_result )
		return 1;
	const float since = (float)( gEngfuncs.GetClientTime() - m_shownAt );
	if( !tf_mission_result::Visible( since ))
	{
		m_result = 0;
		return 1;
	}
	if( !m_tex[m_result].Initialized( ))
	{
		if( !m_missingLogged[m_result] )
		{
			m_missingLogged[m_result] = true;
			gEngfuncs.Con_DPrintf( "TFMISSION missing %s\n", kPath[m_result] );
		}
		return 1;
	}

	const tf_mission_result::Rect r = tf_mission_result::Place( ScreenWidth, ScreenHeight );
	AlphaTest( false );	// blend only
	GL_Bind( 0, m_tex[m_result] );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, 1.0f );	// white (untinted), opaque; the shape comes from the TGA alpha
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
		gEngfuncs.Con_Printf( "TFMISSION client screenshot result=%d since=%.2f\n", m_result, since );
		gEngfuncs.pfnClientCmd( "screenshot" );
	}
#endif
	return 1;
}
