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
#include "tf_owned_texture.h"
#include "minimap_markers.h"
#include "tf_weather_light.h"
#include <stringlib.h>

#define MINIMAP_MARGIN		64.0f	// world units around the world bounds
#define MINIMAP_MIN_TEXELS	256
#define MINIMAP_MAX_TEXELS	4096
#define MINIMAP_HYSTERESIS	16.0f

CMinimapBaker g_Minimap;

cvar_t *tf_minimap = NULL;
cvar_t *tf_minimap_texel = NULL;
cvar_t *tf_minimap_debug = NULL;
cvar_t *tf_minimap_slice_step = NULL;
cvar_t *tf_minimap_slice_above = NULL;
cvar_t *tf_minimap_slice_below = NULL;
cvar_t *tf_minimap_cache = NULL;

static void Minimap_Rebake_f( void ) { g_Minimap.Rebake(); }
static void Minimap_Dump_f( void ) { g_Minimap.Dump(); }

static float Minimap_CvarClamped( cvar_t *cv, float lo, float hi, float def )
{
	return cv ? bound( lo, cv->value, hi ) : def;
}

static float Minimap_Step( void ) { return Minimap_CvarClamped( tf_minimap_slice_step, 32.0f, 256.0f, 64.0f ); }
static float Minimap_Above( void ) { return Minimap_CvarClamped( tf_minimap_slice_above, 16.0f, 512.0f, 56.0f ); }
static float Minimap_Below( void ) { return Minimap_CvarClamped( tf_minimap_slice_below, 64.0f, 2048.0f, 384.0f ); }
static int Minimap_CacheSize( void ) { return (int)Minimap_CvarClamped( tf_minimap_cache, 1.0f, (float)MINIMAP_MAX_SLICES, 6.0f ); }

static bool Minimap_LogEnabled( void )
{
	return ( tf_minimap_debug && tf_minimap_debug->value >= 1.0f ) || gEngfuncs.pfnGetCvarFloat( "developer" ) >= 1.0f;
}

// band reference height, cut height and bottom of the slice (section 5.4 of the design)
static void Minimap_BandRange( int band, float worldMinZ, float &refZ, float &zTop, float &zBottom )
{
	const float step = Minimap_Step();
	refZ = worldMinZ + ( band + 0.5f ) * step;
	zTop = refZ + step * 0.5f + Minimap_Above();
	zBottom = refZ - step * 0.5f - Minimap_Below();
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

	Q_snprintf( m_colorName, sizeof( m_colorName ), "*minimap_%s_color", name );
	Q_snprintf( m_depthName, sizeof( m_depthName ), "*minimap_%s_depth", name );
	m_color = CREATE_TEXTURE( m_colorName, width, height, NULL, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
	m_depth = CREATE_TEXTURE( m_depthName, width, height, NULL, TF_RT_DEPTH | TF_CLAMP );

	if( !m_color.Initialized() || !m_depth.Initialized( ))
	{
		Free();
		return false;
	}

	// the compose shader reads the depth as a plain value: no comparison, no filtering
	GL_Bind( 0, m_depth );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE_ARB, GL_NONE );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );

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
		if( (GLuint)glState.frameBuffer == m_fbo )
			GL_BindFBO( 0 );
		pglDeleteFramebuffers( 1, &m_fbo );
		m_fbo = 0;
	}

	// P15ca.19: only textures this target still owns
	tf_tex::Release( m_color, m_colorName, "minimap_target" );
	tf_tex::Release( m_depth, m_depthName, "minimap_target" );
	m_width = m_height = 0;
}

void CMinimapTarget::Bind( void )
{
	GL_BindFBO( m_fbo );
}

/*
=============================================================================

  CMinimapBaker: lifecycle

=============================================================================
*/
void CMinimapBaker::Init( void )
{
	tf_minimap = CVAR_REGISTER( "tf_minimap", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_texel = CVAR_REGISTER( "tf_minimap_texel", "3", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
#ifdef TF_DEV_TESTS
	tf_minimap_debug = CVAR_REGISTER( "tf_minimap_debug", "0", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );	// P14e: test build only (null pointer reads 0)
#endif
	tf_minimap_slice_step = CVAR_REGISTER( "tf_minimap_slice_step", "64", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_slice_above = CVAR_REGISTER( "tf_minimap_slice_above", "56", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_slice_below = CVAR_REGISTER( "tf_minimap_slice_below", "384", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_cache = CVAR_REGISTER( "tf_minimap_cache", "6", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );

	gEngfuncs.pfnAddCommand( "tf_minimap_rebake", Minimap_Rebake_f );
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_minimap_dump", Minimap_Dump_f );	// P14e: test build only
#endif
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
	float texel = Minimap_CvarClamped( tf_minimap_texel, 1.0f, 16.0f, 3.0f );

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

	m_worldMinZ = mins.z;
	m_worldMaxZ = maxs.z;
	m_maxBand = MinimapMath::BandIndex( m_worldMaxZ, m_worldMinZ, Minimap_Step( ));

	m_oldTexel = tf_minimap_texel ? tf_minimap_texel->value : 3.0f;
	m_oldStep = Minimap_Step();
	m_oldAbove = Minimap_Above();
	m_oldBelow = Minimap_Below();
	m_oldCache = (float)Minimap_CacheSize();
	m_oldDebug = tf_minimap_debug ? tf_minimap_debug->value : 0.0f;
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

	// objectives come from the BSP entity lump (no network message needed)
	g_MinimapMarkers.ParseWorldEntities( worldmodel->entities, worldmodel->submodels, worldmodel->numsubmodels );

	if( Minimap_LogEnabled( ))
	{
		const std::vector<MinimapMarker> &obj = g_MinimapMarkers.Objectives();
		ALERT( at_console, "Minimap: %i objective(s) in the entity lump\n", (int)obj.size( ));
		for( size_t i = 0; i < obj.size(); i++ )
			ALERT( at_console, "Minimap: objective %s at (%.0f %.0f %.0f)\n", obj[i].label, obj[i].origin.x, obj[i].origin.y, obj[i].origin.z );
	}
	m_bHasWorld = true;
	m_fullQueued = true;
}

void CMinimapBaker::OnWorldFreed( void )
{
	g_MinimapMarkers.Reset();
	FreeSlices();
	FreeComposeShader();
	m_scratch.Free();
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

	FreeSlices();
	m_scratch.Free();
	m_full.Free();
	m_fullBaked = false;
	ComputeFrame();
	m_fullQueued = true;
}

/*
==================
CheckCvarChanges

tf_minimap_texel rebakes everything, the slice cvars only clear the cache
==================
*/
void CMinimapBaker::CheckCvarChanges( void )
{
	if( tf_minimap_texel && tf_minimap_texel->value != m_oldTexel )
	{
		Rebake();
		return;
	}

	if( Minimap_Step() != m_oldStep || Minimap_Above() != m_oldAbove || Minimap_Below() != m_oldBelow
		|| (float)Minimap_CacheSize() != m_oldCache || ( tf_minimap_debug && ( tf_minimap_debug->value >= 2.0f ) != ( m_oldDebug >= 2.0f )))
	{
		FreeSlices();
		m_oldStep = Minimap_Step();
		m_oldAbove = Minimap_Above();
		m_oldBelow = Minimap_Below();
		m_oldCache = (float)Minimap_CacheSize();
		m_oldDebug = tf_minimap_debug ? tf_minimap_debug->value : 0.0f;
		m_maxBand = MinimapMath::BandIndex( m_worldMaxZ, m_worldMinZ, m_oldStep );
	}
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
=============================================================================

  CMinimapBaker: render passes

=============================================================================
*/
void CMinimapBaker::SetOrtho( float zTop, float zBottom )
{
	const float cx = m_frame.worldMins.x + m_frame.worldSize.x * 0.5f;
	const float cy = m_frame.worldMins.y + m_frame.worldSize.y * 0.5f;

	memset( &m_ortho, 0, sizeof( m_ortho ));
	m_ortho.origin[0] = cx;
	m_ortho.origin[1] = cy;
	m_ortho.origin[2] = zTop;
	m_ortho.xLeft = -m_frame.worldSize.x * 0.5f;
	m_ortho.xRight = m_frame.worldSize.x * 0.5f;
	// Valve overview convention: yTop is the lower bound (GL bottom), yBottom the upper bound
	m_ortho.yTop = -m_frame.worldSize.y * 0.5f;
	m_ortho.yBottom = m_frame.worldSize.y * 0.5f;
	// Valve overview convention: zNear is the far end (distance below the camera), zFar the near end
	m_ortho.zNear = zTop - zBottom;
	m_ortho.zFar = 0.0f;
	m_ortho.flZoom = 1.0f;
}

/*
==================
RenderPass

one top-down pass between zTop and zBottom into a target (colour + depth)
==================
*/
void CMinimapBaker::RenderPass( CMinimapTarget &target, float zTop, float zBottom )
{
	GL_DEBUG_SCOPE();

	SetOrtho( zTop, zBottom );

	GLint oldFBO = glState.frameBuffer;

	R_PushRefState();
	m_bBaking = true;

	target.Bind();

	ref_viewpass_t rvp;
	memset( &rvp, 0, sizeof( rvp ));
	CViewport viewport;
	viewport.SetX( 0 );
	viewport.SetY( 0 );
	viewport.SetWidth( m_frame.width );
	viewport.SetHeight( m_frame.height );
	viewport.WriteToArray( rvp.viewport );
	rvp.vieworigin = Vector( m_ortho.origin[0], m_ortho.origin[1], zTop );
	rvp.viewangles = Vector( 90.0f, 90.0f, 0.0f );
	rvp.viewentity = 0;
	rvp.fov_x = rvp.fov_y = 90.0f;

	RefParams passParams = RP_DRAW_WORLD | RP_DRAW_OVERVIEW | RP_MINIMAPVIEW | RP_NOSHADOWS | RP_NOGRASS | RP_FORCE_NOPLAYER;
	// P15ck.4: the radar image is baked at the normal light of the map, whatever the weather's time of day
	const float savedStyle0 = tr.lightstyle[0];
	tr.lightstyle[0] = tr.lightstyleBase[0] * tf_weather_light::MinimapStyleScale();
	R_RenderScene( &rvp, passParams );
	tr.lightstyle[0] = savedStyle0;

	m_bBaking = false;
	R_PopRefState();
	GL_BindFBO( oldFBO );
	GL_BindShader( NULL );
	tr.params_changed = true;
}

void CMinimapBaker::BakeFullPass( void )
{
	double start = Sys_DoubleTime();

	m_fullQueued = false;

	if( !m_full.Init( "full", m_frame.width, m_frame.height ))
	{
		ALERT( at_warning, "Minimap: failed to create the bake target\n" );
		return;
	}

	m_fullZTop = m_worldMaxZ + 16.0f;
	m_fullD = m_fullZTop - ( m_worldMinZ - 16.0f );
	RenderPass( m_full, m_fullZTop, m_worldMinZ - 16.0f );
	m_fullBaked = true;

	if( Minimap_LogEnabled( ))
	{
		pglFinish(); // so the log shows GPU time, not only the submit time
		ALERT( at_console, "Minimap: world %ix%i texels (t=%.1f) full pass %.1f ms\n", m_frame.width, m_frame.height,
			m_frame.texelSize, ( Sys_DoubleTime() - start ) * 1000.0 );
	}
}

/*
=============================================================================

  CMinimapBaker: compose

=============================================================================
*/
static GLuint Minimap_CompileShader( GLenum type, const char *path )
{
	int len = 0;
	char *src = (char *)gEngfuncs.COM_LoadFile( (char *)path, 5, &len );
	if( !src )
	{
		ALERT( at_warning, "Minimap: can't load %s\n", path );
		return 0;
	}

	const char *parts[2] = { "#version 120\n", src };
	GLuint shader = pglCreateShader( type );
	pglShaderSource( shader, 2, parts, NULL );
	pglCompileShader( shader );
	FREE_FILE( src );

	GLint ok = 0;
	pglGetShaderiv( shader, GL_COMPILE_STATUS, &ok );
	if( !ok )
	{
		char log[1024];
		pglGetShaderInfoLog( shader, sizeof( log ), NULL, log );
		ALERT( at_warning, "Minimap: %s failed to compile: %s\n", path, log );
		pglDeleteShader( shader );
		return 0;
	}

	return shader;
}

bool CMinimapBaker::EnsureComposeShader( void )
{
	if( m_composeProg )
		return true;

	if( m_composeFailed )
		return false;

	GLuint vp = Minimap_CompileShader( GL_VERTEX_SHADER_ARB, "glsl/common/minimap_compose_vp.glsl" );
	GLuint fp = Minimap_CompileShader( GL_FRAGMENT_SHADER_ARB, "glsl/common/minimap_compose_fp.glsl" );

	if( !vp || !fp )
	{
		if( vp ) pglDeleteShader( vp );
		if( fp ) pglDeleteShader( fp );
		m_composeFailed = true;
		return false;
	}

	GLuint prog = pglCreateProgram();
	pglAttachShader( prog, vp );
	pglAttachShader( prog, fp );
	pglBindAttribLocationARB( prog, ATTR_INDEX_POSITION, "attr_Position" );
	pglLinkProgram( prog );
	pglDeleteShader( vp );
	pglDeleteShader( fp );

	GLint ok = 0;
	pglGetProgramiv( prog, GL_LINK_STATUS, &ok );
	if( !ok )
	{
		char log[1024];
		pglGetProgramInfoLog( prog, sizeof( log ), NULL, log );
		ALERT( at_warning, "Minimap: compose shader failed to link: %s\n", log );
		pglDeleteProgram( prog );
		m_composeFailed = true;
		return false;
	}

	m_composeProg = prog;
	m_uBandColor = pglGetUniformLocation( prog, "u_BandColor" );
	m_uBandDepth = pglGetUniformLocation( prog, "u_BandDepth" );
	m_uFullColor = pglGetUniformLocation( prog, "u_FullColor" );
	m_uFullDepth = pglGetUniformLocation( prog, "u_FullDepth" );
	m_uTexel = pglGetUniformLocation( prog, "u_TexelSize" );
	m_uBandRange = pglGetUniformLocation( prog, "u_BandRange" );
	m_uFullRange = pglGetUniformLocation( prog, "u_FullRange" );
	m_uBandInfo = pglGetUniformLocation( prog, "u_BandInfo" );

	// fullscreen triangle
	const float tri[6] = { -1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f };
	pglGenVertexArrays( 1, &m_composeVAO );
	pglGenBuffersARB( 1, &m_composeVBO );
	pglBindVertexArray( m_composeVAO );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, m_composeVBO );
	pglBufferDataARB( GL_ARRAY_BUFFER_ARB, sizeof( tri ), tri, GL_STATIC_DRAW_ARB );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_POSITION );
	pglVertexAttribPointerARB( ATTR_INDEX_POSITION, 2, GL_FLOAT, GL_FALSE, 2 * sizeof( float ), (void *)0 );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
	pglBindVertexArray( 0 );

	return true;
}

void CMinimapBaker::FreeComposeShader( void )
{
	if( m_composeProg ) pglDeleteProgram( m_composeProg );
	if( m_composeVBO ) pglDeleteBuffersARB( 1, &m_composeVBO );
	if( m_composeVAO ) pglDeleteVertexArrays( 1, &m_composeVAO );
	if( m_composeFBO )
	{
		if( (GLuint)glState.frameBuffer == m_composeFBO )
			GL_BindFBO( 0 );
		pglDeleteFramebuffers( 1, &m_composeFBO );
	}

	m_composeProg = m_composeVBO = m_composeVAO = m_composeFBO = 0;
	m_composeFailed = false;
}

/*
==================
Compose

stylise the raw bake of one band into the final slice texture
==================
*/
void CMinimapBaker::Compose( MinimapSlice &slice, const CMinimapTarget &bandTarget, float bandZTop, float bandD )
{
	GL_DEBUG_SCOPE();

	if( !EnsureComposeShader( ))
		return;

	const int w = m_frame.width, h = m_frame.height;

	if( !tf_tex::Valid( slice.texture, slice.texName, "minimap_slice" ))
	{
		static int sliceCounter = 0;
		Q_snprintf( slice.texName, sizeof( slice.texName ), "*minimap_slice_%i", sliceCounter++ );
		slice.texture = CREATE_TEXTURE( slice.texName, w, h, NULL, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
		if( !slice.texture.Initialized( ))
		{
			ALERT( at_warning, "Minimap: failed to create a slice texture\n" );
			return;
		}
	}

	GLint oldFBO = glState.frameBuffer;

	if( !m_composeFBO )
		pglGenFramebuffers( 1, &m_composeFBO );

	pglBindFramebuffer( GL_FRAMEBUFFER_EXT, m_composeFBO );
	glState.frameBuffer = m_composeFBO;
	pglFramebufferTexture2D( GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, slice.texture.GetGlHandle(), 0 );
	pglDrawBuffer( GL_COLOR_ATTACHMENT0_EXT );

	if( pglCheckFramebufferStatus( GL_FRAMEBUFFER_EXT ) != GL_FRAMEBUFFER_COMPLETE_EXT )
	{
		ALERT( at_warning, "Minimap: the compose FBO is incomplete\n" );
		GL_BindFBO( oldFBO );
		return;
	}

	pglViewport( 0, 0, w, h );
	GL_BindShader( NULL );
	GL_DepthTest( GL_FALSE );
	GL_Blend( GL_FALSE );
	GL_AlphaTest( GL_FALSE );
	GL_Cull( 0 );

	pglUseProgram( m_composeProg );
	GL_Bind( 0, bandTarget.GetColor( ));
	GL_Bind( 1, bandTarget.GetDepth( ));
	GL_Bind( 2, m_full.GetColor( ));
	GL_Bind( 3, m_full.GetDepth( ));
	pglUniform1iARB( m_uBandColor, 0 );
	pglUniform1iARB( m_uBandDepth, 1 );
	pglUniform1iARB( m_uFullColor, 2 );
	pglUniform1iARB( m_uFullDepth, 3 );
	pglUniform2fARB( m_uTexel, 1.0f / w, 1.0f / h );
	pglUniform2fARB( m_uBandRange, bandZTop, bandD );
	pglUniform2fARB( m_uFullRange, m_fullZTop, m_fullD );
	pglUniform3fARB( m_uBandInfo, slice.refZ, slice.zTop, Q_max( slice.refZ - slice.zBottom, 64.0f ));

	pglBindVertexArray( m_composeVAO );
	pglDrawArrays( GL_TRIANGLES, 0, 3 );
	pglBindVertexArray( 0 );
	pglUseProgram( 0 );

	// trilinear filtering for the rotating, scaled HUD draw
	GL_Bind( 0, slice.texture );
	pglGenerateMipmap( GL_TEXTURE_2D );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );

	GL_BindFBO( oldFBO );
	GL_DepthTest( GL_TRUE );
	GL_Cull( GL_FRONT );
}

/*
=============================================================================

  CMinimapBaker: slices (height bands, LRU cache)

=============================================================================
*/
MinimapSlice *CMinimapBaker::FindSlice( int band )
{
	for( int i = 0; i < MINIMAP_MAX_SLICES; i++ )
	{
		if( m_slices[i].used && m_slices[i].band == band )
			return &m_slices[i];
	}

	return NULL;
}

MinimapSlice *CMinimapBaker::AllocSlice( void )
{
	const int capacity = Minimap_CacheSize();
	int used = 0;

	for( int i = 0; i < MINIMAP_MAX_SLICES; i++ )
		used += m_slices[i].used ? 1 : 0;

	// a free slot while the cache is below its capacity
	if( used < capacity )
	{
		for( int i = 0; i < MINIMAP_MAX_SLICES; i++ )
		{
			if( !m_slices[i].used )
				return &m_slices[i];
		}
	}

	// otherwise evict the least recently used, never the slice on screen
	MinimapSlice *victim = NULL;
	for( int i = 0; i < MINIMAP_MAX_SLICES; i++ )
	{
		MinimapSlice *s = &m_slices[i];
		if( !s->used || s == m_lastGood || s->band == m_curBand )
			continue;
		if( !victim || s->lastUsed < victim->lastUsed )
			victim = s;
	}

	// capacity 1: the slice on screen is reused (the HUD waits for the new one)
	if( !victim )
	{
		for( int i = 0; i < MINIMAP_MAX_SLICES; i++ )
		{
			if( m_slices[i].used )
				return &m_slices[i];
		}
		return &m_slices[0];
	}

	return victim;
}

void CMinimapBaker::FreeSlices( void )
{
	for( int i = 0; i < MINIMAP_MAX_SLICES; i++ )
	{
		tf_tex::Release( m_slices[i].texture, m_slices[i].texName, "minimap_slice" );
		m_slices[i].used = false;
	}

	m_lastGood = NULL;
	m_curBand = -2;
	m_numJobs = 0;
}

void CMinimapBaker::QueueBand( int band )
{
	for( int i = 0; i < m_numJobs; i++ )
	{
		if( m_jobs[i] == band )
			return;
	}

	if( m_numJobs < (int)ARRAYSIZE( m_jobs ))
		m_jobs[m_numJobs++] = band;
}

void CMinimapBaker::BakeBand( int band )
{
	double start = Sys_DoubleTime();

	if( FindSlice( band ))
		return;

	// developer log only: drain the frame that is still queued first. With vsync on, the first draw of a bake
	// otherwise waits for the previous frame (about 14 ms) and that wait would be logged as bake time.
	if( Minimap_LogEnabled( ))
	{
		pglFinish();
		start = Sys_DoubleTime();
	}

	// developer log: GPU time of this bake alone (timer query), next to the old synchronised wall time
	static GLuint timerQuery = 0;
	const bool timed = Minimap_LogEnabled();
	if( timed )
	{
		if( !timerQuery ) pglGenQueriesARB( 1, &timerQuery );
		pglBeginQueryARB( 0x88BF, timerQuery ); // GL_TIME_ELAPSED
	}

	MinimapSlice *slice = AllocSlice();
	slice->band = band;
	slice->used = false;

	if( band == MINIMAP_BAND_FULL )
	{
		// the unsliced full pass (tf_minimap_debug 2)
		slice->zTop = m_worldMaxZ + 16.0f;
		slice->zBottom = m_worldMinZ - 16.0f;
		slice->refZ = ( m_worldMinZ + m_worldMaxZ ) * 0.5f;
		Compose( *slice, m_full, m_fullZTop, m_fullD );
	}
	else if( !m_scratch.Valid() && !m_scratch.Init( "band", m_frame.width, m_frame.height ))
	{
		ALERT( at_warning, "Minimap: failed to create the band target\n" );
	}
	else
	{
		Minimap_BandRange( band, m_worldMinZ, slice->refZ, slice->zTop, slice->zBottom );
		RenderPass( m_scratch, slice->zTop, slice->zBottom );
		Compose( *slice, m_scratch, slice->zTop, slice->zTop - slice->zBottom );
	}

	double cpuMs = ( Sys_DoubleTime() - start ) * 1000.0;
	if( timed )
		pglEndQueryARB( 0x88BF );

	if( !tf_tex::Valid( slice->texture, slice->texName, "minimap_slice" ))
		return;

	slice->used = true;
	slice->lastUsed = ++m_useCounter;

	if( timed )
	{
		int used = 0;
		for( int i = 0; i < MINIMAP_MAX_SLICES; i++ )
			used += m_slices[i].used ? 1 : 0;

		GLuint ns = 0;
		pglGetQueryObjectuivARB( timerQuery, 0x8866, &ns ); // GL_QUERY_RESULT, waits for this bake only
		double gpuMs = ns / 1.0e6;
		pglFinish();
		ALERT( at_console, "Minimap: band %i (z %.0f..%.0f) cpu %.1f ms gpu %.1f ms synced %.1f ms, cache %i/%i\n", band, slice->zBottom, slice->zTop,
			cpuMs, gpuMs, ( Sys_DoubleTime() - start ) * 1000.0, used, Minimap_CacheSize( ));
	}
}

/*
==================
AcquireSlice

the slice for the player's feet: the HUD keeps drawing the previous one until the new band is ready
==================
*/
const MinimapSlice *CMinimapBaker::AcquireSlice( float feetZ )
{
	if( !m_bHasWorld || !m_fullBaked )
		return NULL;

	// direction of travel for the pre-warm order
	if( feetZ > m_lastFeetZ + 4.0f ) m_travelDir = 1;
	else if( feetZ < m_lastFeetZ - 4.0f ) m_travelDir = -1;
	if( fabsf( feetZ - m_lastFeetZ ) > 4.0f ) m_lastFeetZ = feetZ;

	int band;
	if( tf_minimap_debug && tf_minimap_debug->value >= 2.0f )
	{
		band = MINIMAP_BAND_FULL;
	}
	else
	{
		const float step = Minimap_Step();
		band = MinimapMath::BandIndex( feetZ, m_worldMinZ, step );
		band = Q_min( band, m_maxBand );

		// hysteresis: the band changes only when the feet are well outside the current one
		if( m_curBand >= 0 && MinimapMath::KeepBand( m_curBand, feetZ, m_worldMinZ, step, MINIMAP_HYSTERESIS ))
			band = m_curBand;
	}

	if( band != m_curBand )
	{
		if( tf_minimap_debug && tf_minimap_debug->value >= 1.0f )
			ALERT( at_console, "Minimap: band %i -> %i (feet z %.0f)\n", m_curBand, band, feetZ );
		m_curBand = band;
	}

	MinimapSlice *slice = FindSlice( m_curBand );
	if( slice )
	{
		slice->lastUsed = ++m_useCounter;
		m_lastGood = slice;
		return slice;
	}

	QueueBand( m_curBand );
	return m_lastGood;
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

	CheckCvarChanges();

	if( !m_bHasWorld )
		return;

	if( m_fullQueued )
	{
		BakeFullPass();
		return;
	}

	if( !m_fullBaked )
		return;

	if( m_numJobs > 0 )
	{
		int band = m_jobs[0];
		for( int i = 1; i < m_numJobs; i++ )
			m_jobs[i - 1] = m_jobs[i];
		m_numJobs--;
		BakeBand( band );
		return;
	}

	// pre-warm the bands ahead, one per frame (needs room in the cache). The direction of travel decides
	// which neighbour comes first, so the band the player is about to enter is ready before the switch;
	// with a large cache the band after it is warmed too.
	if( m_curBand >= 0 && Minimap_CacheSize() >= 3 && FindSlice( m_curBand ))
	{
		const int dir = m_travelDir >= 0 ? 1 : -1;
		int ahead[3] = { m_curBand + dir, m_curBand - dir, m_curBand + 2 * dir };
		const int count = Minimap_CacheSize() >= 5 ? 3 : 2;

		for( int i = 0; i < count; i++ )
		{
			if( ahead[i] >= 0 && ahead[i] <= m_maxBand && !FindSlice( ahead[i] ))
			{
				BakeBand( ahead[i] );
				return;
			}
		}
	}
}

/*
=============================================================================

  CMinimapBaker: evidence dump

=============================================================================
*/
void CMinimapBaker::WriteTga( CMinimapTarget &target, const char *path )
{
	const int w = target.GetWidth(), h = target.GetHeight();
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
	target.Bind();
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

	if( SAVE_FILE( path, file, size + 18 ))
		ALERT( at_console, "Minimap: wrote %s (%ix%i)\n", path, w, h );
	else ALERT( at_warning, "Minimap: failed to write %s\n", path );

	free( file );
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

	cl_entity_t *localPlayer = gEngfuncs.GetLocalPlayer();
	if( localPlayer )
	{
		Vector2D uv = Vector2D(( localPlayer->origin.x - m_frame.worldMins.x ) / m_frame.worldSize.x, ( localPlayer->origin.y - m_frame.worldMins.y ) / m_frame.worldSize.y );
		ALERT( at_console, "Minimap: player at (%.0f %.0f %.0f) uv (%.4f %.4f) texel (%.0f %.0f)\n", localPlayer->origin.x, localPlayer->origin.y,
			localPlayer->origin.z, uv.x, uv.y, uv.x * m_frame.width, uv.y * m_frame.height );
	}

	char path[128];
	Q_snprintf( path, sizeof( path ), "minimap_dump/%s_full.tga", base );
	WriteTga( m_full, path );

	// the current slice: read the composed texture through the compose FBO
	if( m_lastGood && tf_tex::Valid( const_cast<MinimapSlice *>( m_lastGood )->texture, m_lastGood->texName, "minimap_slice" ) && m_composeFBO )
	{
		const int w = m_frame.width, h = m_frame.height;
		byte *file = (byte *)malloc( w * h * 4 + 18 );
		if( !file )
			return;

		memset( file, 0, 18 );
		file[2] = 2;
		file[12] = w & 0xFF; file[13] = ( w >> 8 ) & 0xFF;
		file[14] = h & 0xFF; file[15] = ( h >> 8 ) & 0xFF;
		file[16] = 32;
		file[17] = 8;

		byte *px = file + 18;
		GLint oldFBO = glState.frameBuffer;
		pglBindFramebuffer( GL_FRAMEBUFFER_EXT, m_composeFBO );
		glState.frameBuffer = m_composeFBO;
		pglFramebufferTexture2D( GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, m_lastGood->texture.GetGlHandle(), 0 );
		pglReadBuffer( GL_COLOR_ATTACHMENT0_EXT );
		pglPixelStorei( GL_PACK_ALIGNMENT, 1 );
		pglReadPixels( 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px );
		GL_BindFBO( oldFBO );

		for( int i = 0; i < w * h; i++ )
		{
			byte t = px[i * 4 + 0];
			px[i * 4 + 0] = px[i * 4 + 2];
			px[i * 4 + 2] = t;
		}

		Q_snprintf( path, sizeof( path ), "minimap_dump/%s_b%i.tga", base, m_lastGood->band );
		if( SAVE_FILE( path, file, w * h * 4 + 18 ))
			ALERT( at_console, "Minimap: wrote %s (%ix%i)\n", path, w, h );
		else ALERT( at_warning, "Minimap: failed to write %s\n", path );
		free( file );
	}
}
