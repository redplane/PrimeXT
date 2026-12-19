/*
gl_flash.cpp - Tactical Force P15ag: draws the flashbang screen effect (white overlay and the frozen-frame afterimage)
Called once per frame after the scene (and the HDR screen quad) and before the HUD, so the HUD stays visible (Q-F13); independent of gl_posteffects.
The frame is copied once per flash into a screen-sized texture (R5); the afterimage is that frame, burned in brighter, fading out under the white.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "gl_local.h"
#include "gl_debug_scope.h"
#include "tf_owned_texture.h"
#include "tf_flash_effect.h"
#include "weapons/tf_flashbang.h"

namespace
{
TextureHandle g_frameTex = TextureHandle::Null();
int g_frameW = 0, g_frameH = 0;

void DrawFrame( float a )
{
	GL_Bind( GL_TEXTURE0, g_frameTex );
	pglColor4f( 1.0f, 1.0f, 1.0f, a );
	RenderFSQ( glState.width, glState.height );
}
}

// P15ca.19: from TF_FlashEffect_Reset (every VidInit): the frame is made again by the next capture
void TF_FlashFrame_Release( void )
{
	tf_tex::Release( g_frameTex, "*tfflashframe", "flash" );
	g_frameW = g_frameH = 0;
}

void TF_FlashEffect_Render( void )
{
	if( !RP_NORMALPASS( ))
		return;
	const TFFlashDraw d = TF_FlashEffect_Query( gEngfuncs.GetClientTime());
	if( d.white <= 0.0f && d.frame <= 0.0f )
		return;
	static double s_nextLog = 0.0;
	if( gEngfuncs.GetClientTime() >= s_nextLog )
	{
		s_nextLog = gEngfuncs.GetClientTime() + 0.5;
		gEngfuncs.Con_DPrintf( "TFFLASH draw white=%.2f frame=%.2f capture=%d captured=%d\n", d.white, d.frame, d.needCapture ? 1 : 0, d.captured ? 1 : 0 );
	}

	GL_DEBUG_SCOPE();
	GL_BindShader( NULL );
	GL_Setup2D();

	if( d.needCapture )
	{
		if( !tf_tex::Valid( g_frameTex, "*tfflashframe", "flash" ) || g_frameW != glState.width || g_frameH != glState.height )
		{
			tf_tex::Release( g_frameTex, "*tfflashframe", "flash" );	// P15ca.19: only while the slot still holds the frame
			g_frameTex = CREATE_TEXTURE( "*tfflashframe", glState.width, glState.height, NULL, TF_COLORBUFFER );
			g_frameW = glState.width;
			g_frameH = glState.height;
		}
		GL_Bind( GL_TEXTURE0, g_frameTex );
		pglCopyTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, 0, 0, glState.width, glState.height );
		TF_FlashEffect_Captured();
	}

	GL_Blend( GL_TRUE );
	if( tf_tex::Valid( g_frameTex, "*tfflashframe", "flash" ) && d.captured && d.frame > 0.0f )
	{
		pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
		DrawFrame( d.frame );
		// burn-in: brighter than the frame itself, min( 1, c * gain + lift ): the extra gain and the lift are added on top
		pglBlendFunc( GL_SRC_ALPHA, GL_ONE );
		DrawFrame( d.frame * ( tf_flashbang::kFrameGain - 1.0f ));
		GL_Bind( GL_TEXTURE0, tr.whiteTexture );
		pglColor4f( 1.0f, 1.0f, 1.0f, d.frame * tf_flashbang::kFrameLift );
		RenderFSQ( glState.width, glState.height );
	}
	if( d.white > 0.0f )
	{
		pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
		GL_Bind( GL_TEXTURE0, tr.whiteTexture );
		pglColor4f( 1.0f, 1.0f, 1.0f, d.white );
		RenderFSQ( glState.width, glState.height );
	}
	pglColor4f( 1.0f, 1.0f, 1.0f, 1.0f );
	GL_Bind( GL_TEXTURE0, TextureHandle::Null());
	GL_Blend( GL_FALSE );
}
