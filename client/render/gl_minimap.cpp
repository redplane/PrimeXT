/*
gl_minimap.cpp - automatic top-down minimap bake (Tactical Force P9)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "hud.h"
#include "utils.h"
#include "gl_local.h"
#include "gl_cvars.h"
#include "gl_debug.h"
#include "gl_minimap.h"
#include <stringlib.h>

#define MINIMAP_MARGIN		64.0f	// world units around the world bounds
#define MINIMAP_MIN_TEXELS	256
#define MINIMAP_MAX_TEXELS	4096

CMinimapBaker g_Minimap;

cvar_t *tf_minimap = NULL;
cvar_t *tf_minimap_texel = NULL;
cvar_t *tf_minimap_debug = NULL;

static void Minimap_Rebake_f( void ) { g_Minimap.Rebake(); }
static void Minimap_Dump_f( void ) { g_Minimap.Dump(); }

static bool Minimap_LogEnabled( void )
{
	return ( tf_minimap_debug && tf_minimap_debug->value >= 1.0f ) || gEngfuncs.pfnGetCvarFloat( "developer" ) >= 1.0f;
}

/*
=============================================================================

  CMinimapTarget

=============================================================================
*/
bool CMinimapTarget::Init( const char *name, int width, int height )
{
	Free();

	if( !GL_Support( R_FRAMEBUFFER_OBJECT ))
		return false;

	m_width = width;
	m_height = height;

	m_color = CREATE_TEXTURE( va( "*minimap_%s_color", name ), width, height, NULL, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
	m_depth = CREATE_TEXTURE( va( "*minimap_%s_depth", name ), width, height, NULL, TF_RT_DEPTH | TF_CLAMP );

	if( !m_color.Initialized() || !m_depth.Initialized( ))
	{
		Free();
		return false;
	}

	GLint oldFBO = glState.frameBuffer;

	pglGenFramebuffers( 1, &m_fbo );
	pglBindFramebuffer( GL_FRAMEBUFFER_EXT, m_fbo );
	pglFramebufferTexture2D( GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, m_color.GetGlHandle(), 0 );
	pglFramebufferTexture2D( GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_TEXTURE_2D, m_depth.GetGlHandle(), 0 );
	pglDrawBuffer( GL_COLOR_ATTACHMENT0_EXT );
	pglReadBuffer( GL_COLOR_ATTACHMENT0_EXT );

	GLenum status = pglCheckFramebufferStatus( GL_FRAMEBUFFER_EXT );
	pglBindFramebuffer( GL_FRAMEBUFFER_EXT, oldFBO );
	glState.frameBuffer = oldFBO;

	if( status != GL_FRAMEBUFFER_COMPLETE_EXT )
	{
		ALERT( at_warning, "Minimap: FBO %s is incomplete (0x%X)\n", name, status );
		Free();
		return false;
	}

	return true;
}

void CMinimapTarget::Free( void )
{
	if( m_fbo )
	{
		if( glState.frameBuffer == m_fbo )
			GL_BindFBO( 0 );
		pglDeleteFramebuffers( 1, &m_fbo );
		m_fbo = 0;
	}

	if( m_color.Initialized( ))
		FREE_TEXTURE( m_color );
	if( m_depth.Initialized( ))
		FREE_TEXTURE( m_depth );

	m_color = TextureHandle::Null();
	m_depth = TextureHandle::Null();
	m_width = m_height = 0;
}

void CMinimapTarget::Bind( void )
{
	GL_BindFBO( m_fbo );
}

/*
=============================================================================

  CMinimapBaker

=============================================================================
*/
void CMinimapBaker::Init( void )
{
	tf_minimap = CVAR_REGISTER( "tf_minimap", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_texel = CVAR_REGISTER( "tf_minimap_texel", "3", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_debug = CVAR_REGISTER( "tf_minimap_debug", "0", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );

	gEngfuncs.pfnAddCommand( "tf_minimap_rebake", Minimap_Rebake_f );
	gEngfuncs.pfnAddCommand( "tf_minimap_dump", Minimap_Dump_f );
}

bool CMinimapBaker::IsAvailable( void ) const
{
	return cv_renderer && cv_renderer->value != 0.0f;
}

/*
==================
ComputeFrame

rectangle R = world bounds + margin; texel size is bounded to [256, 4096] texels per axis
==================
*/
void CMinimapBaker::ComputeFrame( void )
{
	const Vector mins = worldmodel->mins;
	const Vector maxs = worldmodel->maxs;
	float texel = bound( 1.0f, tf_minimap_texel ? tf_minimap_texel->value : 3.0f, 16.0f );

	m_frame.worldMins = Vector2D( mins.x - MINIMAP_MARGIN, mins.y - MINIMAP_MARGIN );
	m_frame.worldSize = Vector2D( maxs.x - mins.x + MINIMAP_MARGIN * 2.0f, maxs.y - mins.y + MINIMAP_MARGIN * 2.0f );

	// the clamp: texel grows when the world is too large for the maximum size
	float maxExtent = Q_max( m_frame.worldSize.x, m_frame.worldSize.y );
	int maxTexels = Q_min( MINIMAP_MAX_TEXELS, glConfig.max_2d_texture_size );
	if( maxExtent / texel > maxTexels )
		texel = maxExtent / maxTexels;

	m_frame.texelSize = texel;
	m_frame.width = bound( MINIMAP_MIN_TEXELS, (int)ceil( m_frame.worldSize.x / texel ), maxTexels );
	m_frame.height = bound( MINIMAP_MIN_TEXELS, (int)ceil( m_frame.worldSize.y / texel ), maxTexels );

	m_zTop = maxs.z + 16.0f;
	m_zBottom = mins.z - 16.0f;
}

void CMinimapBaker::OnWorldLoaded( void )
{
	OnWorldFreed();

	if( !worldmodel )
		return;

	// gl_renderer 0 hands the rendering back to the engine, the bake cannot run there (needs a map restart to change)
	if( !IsAvailable( ))
	{
		ALERT( at_console, "Minimap: disabled (gl_renderer 0)\n" );
		return;
	}

	ComputeFrame();
	m_bHasWorld = true;
	m_fullQueued = true;
}

void CMinimapBaker::OnWorldFreed( void )
{
	m_full.Free();
	m_bHasWorld = false;
	m_fullBaked = false;
	m_fullQueued = false;
	m_bBaking = false;
}

void CMinimapBaker::Rebake( void )
{
	if( !m_bHasWorld )
		return;

	m_full.Free();
	m_fullBaked = false;
	ComputeFrame();
	m_fullQueued = true;
}

bool CMinimapBaker::GetOrthoRect( Vector2D &center, Vector2D &half ) const
{
	if( !m_bBaking )
		return false;

	center = Vector2D( m_frame.worldMins.x + m_frame.worldSize.x * 0.5f, m_frame.worldMins.y + m_frame.worldSize.y * 0.5f );
	half = Vector2D( m_frame.worldSize.x * 0.5f, m_frame.worldSize.y * 0.5f );
	return true;
}

/*
==================
BakeFullPass

top-most non-sky surface per texel with its depth
==================
*/
void CMinimapBaker::BakeFullPass( RefParams params )
{
	GL_DEBUG_SCOPE();

	double start = Sys_DoubleTime();

	if( !m_full.Init( "full", m_frame.width, m_frame.height ))
	{
		ALERT( at_warning, "Minimap: failed to create the bake target\n" );
		m_fullQueued = false;
		return;
	}

	// ortho parameters in the view space of a camera that looks straight down
	const float cx = m_frame.worldMins.x + m_frame.worldSize.x * 0.5f;
	const float cy = m_frame.worldMins.y + m_frame.worldSize.y * 0.5f;

	memset( &m_ortho, 0, sizeof( m_ortho ));
	m_ortho.origin[0] = cx;
	m_ortho.origin[1] = cy;
	m_ortho.origin[2] = m_zTop;
	m_ortho.xLeft = -m_frame.worldSize.x * 0.5f;
	m_ortho.xRight = m_frame.worldSize.x * 0.5f;
	// Valve overview convention: yTop is the lower bound (GL bottom), yBottom the upper bound
	m_ortho.yTop = -m_frame.worldSize.y * 0.5f;
	m_ortho.yBottom = m_frame.worldSize.y * 0.5f;
	// Valve overview convention: zNear is the far end (distance below the camera), zFar the near end
	m_ortho.zNear = m_zTop - m_zBottom;
	m_ortho.zFar = 0.0f;
	m_ortho.flZoom = 1.0f;

	GLint oldFBO = glState.frameBuffer;

	R_PushRefState();
	m_bBaking = true;

	m_full.Bind();

	ref_viewpass_t rvp;
	memset( &rvp, 0, sizeof( rvp ));
	CViewport viewport;
	viewport.SetX( 0 );
	viewport.SetY( 0 );
	viewport.SetWidth( m_frame.width );
	viewport.SetHeight( m_frame.height );
	viewport.WriteToArray( rvp.viewport );
	rvp.vieworigin = Vector( cx, cy, m_zTop );
	rvp.viewangles = Vector( 90.0f, 90.0f, 0.0f );
	rvp.viewentity = 0;
	rvp.fov_x = rvp.fov_y = 90.0f;

	RefParams passParams = RP_DRAW_WORLD | RP_DRAW_OVERVIEW | RP_MINIMAPVIEW | RP_NOSHADOWS | RP_NOGRASS | RP_FORCE_NOPLAYER;
	R_RenderScene( &rvp, passParams );

	m_bBaking = false;
	R_PopRefState();
	GL_BindFBO( oldFBO );
	GL_BindShader( NULL );

	m_fullBaked = true;
	m_fullQueued = false;
	tr.params_changed = true;

	if( Minimap_LogEnabled( ))
	{
		ALERT( at_console, "Minimap: world %ix%i texels (t=%.1f) full pass %.1f ms\n", m_frame.width, m_frame.height,
			m_frame.texelSize, ( Sys_DoubleTime() - start ) * 1000.0 );
	}
}

/*
==================
RunPendingBakes

called from GL_BackendStartFrame, at most one bake job per frame
==================
*/
void CMinimapBaker::RunPendingBakes( RefParams params )
{
	if( !m_bHasWorld || m_bBaking )
		return;

	if( !FBitSet( params, RP_DRAW_WORLD ) || RP_CUBEPASS( ) || !RP_NORMALPASS( ))
		return;

	if( !IsAvailable( ))
		return;

	if( !tf_minimap || tf_minimap->value == 0.0f )
		return;

	// the cubemaps are still being built: wait for them
	if( world->loading_cubemaps )
		return;

	if( m_fullQueued )
	{
		BakeFullPass( params );
		return;
	}
}

void CMinimapBaker::Dump( void )
{
	if( !m_bHasWorld || !m_fullBaked )
	{
		ALERT( at_console, "Minimap: nothing to dump (no baked world)\n" );
		return;
	}

	const char *mapname = gEngfuncs.pfnGetLevelName();
	char base[64];
	COM_FileBase( mapname, base );

	const int w = m_full.GetWidth(), h = m_full.GetHeight();
	const int size = w * h * 4;
	byte *file = (byte *)malloc( size + 18 );
	if( !file )
		return;

	memset( file, 0, 18 );
	file[2] = 2;		// uncompressed true colour
	file[12] = w & 0xFF;
	file[13] = ( w >> 8 ) & 0xFF;
	file[14] = h & 0xFF;
	file[15] = ( h >> 8 ) & 0xFF;
	file[16] = 32;
	file[17] = 8;		// 8 alpha bits, origin at the bottom-left (row 0 is south)

	byte *px = file + 18;
	GLint oldFBO = glState.frameBuffer;
	m_full.Bind();
	pglPixelStorei( GL_PACK_ALIGNMENT, 1 );
	pglReadPixels( 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px );
	GL_BindFBO( oldFBO );

	// RGBA -> BGRA
	for( int i = 0; i < w * h; i++ )
	{
		byte t = px[i * 4 + 0];
		px[i * 4 + 0] = px[i * 4 + 2];
		px[i * 4 + 2] = t;
	}

	char path[128];
	Q_snprintf( path, sizeof( path ), "minimap_dump/%s_full.tga", base );
	if( SAVE_FILE( path, file, size + 18 ))
		ALERT( at_console, "Minimap: wrote %s (%ix%i)\n", path, w, h );
	else ALERT( at_warning, "Minimap: failed to write %s\n", path );

	free( file );
}
