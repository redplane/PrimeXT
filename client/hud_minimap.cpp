/*
hud_minimap.cpp - circular HUD minimap (Tactical Force P9)

The disc is a TriAPI textured triangle fan: every rim vertex carries the UV of the world point under it,
so rotation and translation of the map are texture-coordinate maths only. No stencil, no custom shader.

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
#include "triangleapi.h"
#include "parsemsg.h"
#include <vector>
#include "gl_minimap.h"
#include "minimap_markers.h"
#include "hud_font_metrics.h"
#include "tf_owned_texture.h"
#include <math.h>
#include <stdio.h>

#ifdef TF_DEV_TESTS
void Minimap_RegisterSelfTest( void );
#endif

#define DISC_SEGMENTS	96
#define CONE_STRENGTH	0.12f	// additive strength of the view cone tint
#define WEDGE_ALPHA	1.0f	// the wedge texture keeps full alpha: low alpha values would fail the TriAPI alpha test

DECLARE_MESSAGE( m_Minimap, TFRadar )

static cvar_t *tf_minimap_size = NULL;
static cvar_t *tf_minimap_zoom = NULL;
static cvar_t *tf_minimap_rotate = NULL;
static cvar_t *tf_minimap_alpha = NULL;
#ifdef TF_DEV_TESTS
static cvar_t *tf_dev_radar_grey = NULL;	// P14u: "<top> <bottom> [alpha%]" ring tuning (empty = the constants)
static cvar_t *tf_dev_radar_border = NULL;	// P14s: border width in px (0 = the constant rule)
static cvar_t *tf_dev_radar_bg = NULL;		// P14s: background colour "r g b" (empty = the constant)
#endif

static TextureHandle g_hWhite;	// 1x1 white texture for untextured TriAPI draws

/*
=============================================================================

  Anti-aliased shapes

  Raw TriAPI polygons have stair-stepped edges. Every shape is instead a quad textured with a small RGBA
  mask whose alpha falls off smoothly (about 1.2 pixel wide) at the edge; bilinear filtering then gives
  smooth edges at any size. Masks are built once in VidInit. A mask draws a shape of "radius" r with a
  quad of half size r / MASK_FILL.

=============================================================================
*/
#define MASK_SIZE	64
#define MASK_FILL	0.8f		// the shape fills 80 percent of the half size, the rest is the feather
#define FEATHER_PX	MinimapMath::kFeatherPx	// width of the soft edge on screen

static TextureHandle g_hCircleS, g_hCircleL, g_hDiamond, g_hArrow, g_hTriangle, g_hBorder, g_hWedge, g_hSkirt;
static int g_iWedgeFov = -1;
static int g_iBorderPx = -1;	// the width the g_hBorder profile was made for
static int g_iBorderAlpha = -1;	// the opacity (0..255) it was made for

// signed distance (unit space, negative inside)
typedef float (*MaskShapeFn)( float x, float y );

static float PolyDistance( const float *pts, int n, float x, float y )
{
	float best = 1.0e9f;
	bool inside = false;

	for( int i = 0, j = n - 1; i < n; j = i++ )
	{
		float ax = pts[j * 2], ay = pts[j * 2 + 1], bx = pts[i * 2], by = pts[i * 2 + 1];
		float ex = bx - ax, ey = by - ay;
		float t = ( ( x - ax ) * ex + ( y - ay ) * ey ) / ( ex * ex + ey * ey );
		t = t < 0.0f ? 0.0f : ( t > 1.0f ? 1.0f : t );
		float dx = x - ( ax + ex * t ), dy = y - ( ay + ey * t );
		float d = sqrtf( dx * dx + dy * dy );
		if( d < best ) best = d;

		if(( ay > y ) != ( by > y ) && x < ( bx - ax ) * ( y - ay ) / ( by - ay ) + ax )
			inside = !inside;
	}

	return inside ? -best : best;
}

static float ShapeCircle( float x, float y ) { return sqrtf( x * x + y * y ) - MASK_FILL; }
static float ShapeDiamond( float x, float y ) { return ( fabsf( x ) + fabsf( y ) - MASK_FILL ) * 0.70710678f; }

// notched arrow, tip up (y up in unit space)
static float ShapeArrow( float x, float y )
{
	static const float pts[8] = { 0.0f, 0.8f, -0.52f, -0.56f, 0.0f, -0.2f, 0.52f, -0.56f };
	return PolyDistance( pts, 4, x, y );
}

// small triangle, tip up
static float ShapeTriangle( float x, float y )
{
	static const float pts[6] = { 0.0f, 0.8f, -0.8f, -0.6f, 0.8f, -0.6f };
	return PolyDistance( pts, 3, x, y );
}

// shape mask: white, alpha = soft coverage. halfPx is the on-screen half size the mask is made for.
static TextureHandle MakeMask( const char *name, MaskShapeFn shape, float halfPx )
{
	static byte pixels[MASK_SIZE * MASK_SIZE * 4];
	const float feather = FEATHER_PX / halfPx;	// in unit space

	for( int row = 0; row < MASK_SIZE; row++ )
	{
		for( int col = 0; col < MASK_SIZE; col++ )
		{
			float x = ( col + 0.5f ) / MASK_SIZE * 2.0f - 1.0f;
			float y = ( row + 0.5f ) / MASK_SIZE * 2.0f - 1.0f;	// row 0 is the bottom of the texture
			float a = 0.5f - shape( x, y ) / feather;
			a = a < 0.0f ? 0.0f : ( a > 1.0f ? 1.0f : a );
			byte *p = &pixels[( row * MASK_SIZE + col ) * 4];
			p[0] = p[1] = p[2] = 255;
			p[3] = (byte)( a * 255.0f + 0.5f );
		}
	}

	return CREATE_TEXTURE( name, MASK_SIZE, MASK_SIZE, pixels, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
}

// P14u: cross-section of the ring (u across the quad, 0 = inner edge, 1 = outer edge). RGB 255; alpha = the ring opacity,
// with a soft ramp of FEATHER_PX at the outer edge only (the inner edge meets the opaque disc). The opacity lives here
// because the TriAPI never passes vertex alpha to GL.
static TextureHandle MakeRingProfile( const char *name, int widthPx, float opacity )
{
	const int W = 32, H = 2;
	byte pixels[W * H * 4];

	for( int col = 0; col < W; col++ )
	{
		float d = ( 1.0f - ( col + 0.5f ) / W ) * (float)widthPx;	// pixels from the outer edge
		float a = MinimapMath::RingProfileAlpha( d, widthPx, opacity );
		for( int row = 0; row < H; row++ )
		{
			byte *p = &pixels[( row * W + col ) * 4];
			p[0] = p[1] = p[2] = 255;
			p[3] = (byte)( a * 255.0f + 0.5f );
		}
	}

	return CREATE_TEXTURE( name, W, H, pixels, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
}

// P14u: the anti-aliasing skirt of the disc edge: white, alpha 1 at the inner edge falling to 0 at the outer edge (u across the quad)
static TextureHandle MakeSkirt( const char *name )
{
	const int W = 32, H = 2;
	byte pixels[W * H * 4];

	for( int col = 0; col < W; col++ )
	{
		float a = 1.0f - ( col + 0.5f ) / W;
		for( int row = 0; row < H; row++ )
		{
			byte *p = &pixels[( row * W + col ) * 4];
			p[0] = p[1] = p[2] = 255;
			p[3] = (byte)( a * 255.0f + 0.5f );
		}
	}

	return CREATE_TEXTURE( name, W, H, pixels, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
}

// the view cone: a wedge of half angle halfDeg pointing up, fading out towards the tip of the cone
static TextureHandle MakeWedge( const char *name, float halfDeg )
{
	const int S = 128;
	static byte pixels[S * S * 4];
	const float len = MASK_FILL;
	const float feather = 0.03f;

	for( int row = 0; row < S; row++ )
	{
		for( int col = 0; col < S; col++ )
		{
			float x = ( col + 0.5f ) / S * 2.0f - 1.0f;
			float y = ( row + 0.5f ) / S * 2.0f - 1.0f;
			float r = sqrtf( x * x + y * y );
			float ang = atan2f( x, y ) * 180.0f / (float)M_PI;	// from up
			float dAng = ( fabsf( ang ) - halfDeg ) * (float)M_PI / 180.0f * r;
			float sd = dAng > r - len ? dAng : r - len;
			float a = 0.5f - sd / feather;
			a = a < 0.0f ? 0.0f : ( a > 1.0f ? 1.0f : a );
			a *= WEDGE_ALPHA * ( 1.0f - 0.5f * ( r / len > 1.0f ? 1.0f : r / len ));	// strongest at the player
			byte *p = &pixels[( row * S + col ) * 4];
			p[0] = p[1] = p[2] = 255;
			p[3] = (byte)( a * 255.0f + 0.5f );
		}
	}

	return CREATE_TEXTURE( name, S, S, pixels, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
}

// P15ca.19: frees only a texture the minimap still owns (`name` is the name it was made under)
static void FreeMask( TextureHandle &h, const char *name )
{
	tf_tex::Release( h, name, "minimap" );
}

static void BuildMasks( void )
{
	FreeMask( g_hCircleS, "*minimap_circle_s" ); FreeMask( g_hCircleL, "*minimap_circle_l" ); FreeMask( g_hDiamond, "*minimap_diamond" ); FreeMask( g_hArrow, "*minimap_arrow" );
	FreeMask( g_hTriangle, "*minimap_triangle" ); FreeMask( g_hBorder, "*minimap_ring" ); FreeMask( g_hWedge, "*minimap_wedge" ); FreeMask( g_hSkirt, "*minimap_skirt" );
	g_iBorderPx = -1;
	g_iBorderAlpha = -1;

	g_hCircleS = MakeMask( "*minimap_circle_s", ShapeCircle, 5.5f );
	g_hCircleL = MakeMask( "*minimap_circle_l", ShapeCircle, 11.0f );
	g_hDiamond = MakeMask( "*minimap_diamond", ShapeDiamond, 7.0f );
	g_hArrow = MakeMask( "*minimap_arrow", ShapeArrow, 13.0f );
	g_hTriangle = MakeMask( "*minimap_triangle", ShapeTriangle, 4.0f );
	g_hSkirt = MakeSkirt( "*minimap_skirt" );
	g_hWedge = MakeWedge( "*minimap_wedge", 45.0f );	// the default FOV (90); rebuilt on a FOV change
	g_iWedgeFov = 90;
}

// P15ca.19: the masks (the ring and the wedge are rebuilt where they are drawn) and the white texture a map change freed or another texture took
static bool MasksLive( void )
{
	bool ok = tf_tex::Valid( g_hCircleS, "*minimap_circle_s", "minimap" );
	ok = tf_tex::Valid( g_hCircleL, "*minimap_circle_l", "minimap" ) && ok;
	ok = tf_tex::Valid( g_hDiamond, "*minimap_diamond", "minimap" ) && ok;
	ok = tf_tex::Valid( g_hArrow, "*minimap_arrow", "minimap" ) && ok;
	ok = tf_tex::Valid( g_hTriangle, "*minimap_triangle", "minimap" ) && ok;
	ok = tf_tex::Valid( g_hSkirt, "*minimap_skirt", "minimap" ) && ok;
	return ok;
}

static void MakeWhite( void )
{
	const byte white[4] = { 255, 255, 255, 255 };
	FreeMask( g_hWhite, "*minimap_white" );
	g_hWhite = CREATE_TEXTURE( "*minimap_white", 1, 1, white, TF_NOMIPMAP | TF_NEAREST | TF_CLAMP | TF_HAS_ALPHA );
}

static void EnsureMinimapTextures( void )
{
	if( !tf_tex::Valid( g_hWhite, "*minimap_white", "minimap" ))
		MakeWhite();
	if( !MasksLive( ))
		BuildMasks();
}

/*
=============================================================================

  TriAPI helpers (screen pixels, y down)

=============================================================================
*/
static inline void Tri_Vertex( float x, float y, float u = 0.0f, float v = 0.0f )
{
	gEngfuncs.pTriAPI->TexCoord2f( u, v );
	gEngfuncs.pTriAPI->Vertex3f( x, y, 0.0f );
}

static void Tri_BindWhite( void )
{
	GL_Bind( 0, g_hWhite );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
}

// a mask quad of the given half size, rotated clockwise by angDeg (0 = shape points up)
static void Tri_Sprite( TextureHandle tex, float cx, float cy, float half, float angDeg, float cr, float cg, float cb, float ca )
{
	float a = angDeg * (float)M_PI / 180.0f;
	float c = cosf( a ), s = sinf( a );
	// corners in screen space (y down): top-left, top-right, bottom-right, bottom-left
	static const float corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	static const float uv[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };

	GL_Bind( 0, tex );
	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, ca );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	for( int i = 0; i < 4; i++ )
	{
		float x = corner[i][0] * half, y = corner[i][1] * half;
		Tri_Vertex( cx + x * c - y * s, cy + x * s + y * c, uv[i][0], uv[i][1] );
	}
	gEngfuncs.pTriAPI->End();
}

// the segs argument is kept from the old polygon version and ignored
static void Tri_FillCircle( float cx, float cy, float r, int segs, float cr, float cg, float cb, float ca )
{
	Tri_Sprite( r < 6.5f ? g_hCircleS : g_hCircleL, cx, cy, r / MASK_FILL, 0.0f, cr, cg, cb, ca );
}

// P14u: one cos/sin table shared by the background disc, the map fan and the ring, so the ring's inner vertices are
// bit-identical to the disc rim (no seam, no double blend between the opaque disc and the translucent ring)
static float g_rimCos[DISC_SEGMENTS + 1], g_rimSin[DISC_SEGMENTS + 1];
static bool g_rimReady = false;

static void BuildRimTable( void )
{
	if( g_rimReady ) return;
	for( int i = 0; i <= DISC_SEGMENTS; i++ )
	{
		float a = (float)i / DISC_SEGMENTS * 2.0f * (float)M_PI;
		g_rimCos[i] = cosf( a );
		g_rimSin[i] = sinf( a );
	}
	g_rimReady = true;
}

// P14s: the opaque background disc (untextured, alpha 1.0 = opaque), drawn under the map
static void Tri_FillDisc( float cx, float cy, float r, float cr, float cg, float cb )
{
	BuildRimTable();
	Tri_BindWhite();
	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, 1.0f );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
	Tri_Vertex( cx, cy );
	for( int i = 0; i <= DISC_SEGMENTS; i++ )
	{
		Tri_Vertex( cx + g_rimCos[i] * r, cy - g_rimSin[i] * r );
	}
	gEngfuncs.pTriAPI->End();
}

// P14u: the TriAPI never touches GL_ALPHA_TEST, so a HUD pass inherits it from whatever the engine drew last: the 2D setup enables it
// and a masked studio texture (the view model) leaves its func at GREATER 0.5, which cuts a texture alpha under 50 % to nothing (the
// 45 % ring would vanish). Only GL_SetRenderMode (reached through the sprite calls) switches it: kRenderTransAdd turns it off, kRenderTransAlpha
// on again. A one-pixel sprite drawn far off screen is the way to reach it (no engine change). Returns false when no sprite is loaded.
static bool Tri_AlphaTest( bool on )
{
	SpriteHandle spr = gHUD.m_hHudError ? gHUD.m_hHudError : gHUD.GetSprite( gHUD.m_HUD_number_0 );
	if( !spr ) return false;
	wrect_t rc = { 0, 1, 0, 1 };
	SPR_Set( spr, 255, 255, 255 );
	if( on ) SPR_Draw( 0, -4096, -4096, &rc );
	else SPR_DrawAdditive( 0, -4096, -4096, &rc );
	return true;
}

// P14u: the border ring from ringInner (= the disc edge) to ringOuter. Grey per vertex (ramp through MinimapMath::BorderGreyAt),
// vertex alpha stays 1 (the engine forces it anyway); the opacity and the soft outer edge come from the ring texture alpha.
static void Tri_GradientRing( const MinimapMath::RadarLayout &L, const hud_style::GreyRamp &ramp, float opacity, float bgr, float bgg, float bgb )
{
	BuildRimTable();
	const int alphaByte = (int)( bound( 0.0f, opacity, 1.0f ) * 255.0f + 0.5f );
	if( L.borderPx != g_iBorderPx || alphaByte != g_iBorderAlpha || !tf_tex::Valid( g_hBorder, "*minimap_ring", "minimap" ))
	{
		FreeMask( g_hBorder, "*minimap_ring" );
		g_hBorder = MakeRingProfile( "*minimap_ring", L.borderPx, opacity );
		g_iBorderPx = L.borderPx;
		g_iBorderAlpha = alphaByte;
	}

	const bool alphaTestOff = Tri_AlphaTest( false );	// blend only: a texture alpha of 45 % must not be cut by a stale alpha test
	Tri_BindWhite();	// RenderMode( kRenderTransTexture ) again after the sprite call

	// 1 px anti-aliasing skirt of the background colour just outside the disc (fading 1 -> 0), so the polygon edge of the opaque disc is
	// not stair-stepped under the translucent ring; it is pixel coverage, not a band
	if( g_hSkirt.Initialized( ))
	{
		GL_Bind( 0, g_hSkirt );
		gEngfuncs.pTriAPI->Color4f( bgr, bgg, bgb, 1.0f );
		gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_STRIP );
		for( int i = 0; i <= DISC_SEGMENTS; i++ )
		{
			const float c = g_rimCos[i], s = g_rimSin[i], ro = L.ringInner + 1.0f;
			Tri_Vertex( L.cx + c * ro, L.cy - s * ro, 1.0f, 0.5f );
			Tri_Vertex( L.cx + c * L.ringInner, L.cy - s * L.ringInner, 0.0f, 0.5f );
		}
		gEngfuncs.pTriAPI->End();
	}

	GL_Bind( 0, g_hBorder );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_STRIP );
	for( int i = 0; i <= DISC_SEGMENTS; i++ )
	{
		float c = g_rimCos[i], s = g_rimSin[i];
		float yo = L.cy - s * L.ringOuter, yi = L.cy - s * L.ringInner;
		float go = MinimapMath::BorderGreyAt( L, yo, ramp ) / 255.0f, gi = MinimapMath::BorderGreyAt( L, yi, ramp ) / 255.0f;
		gEngfuncs.pTriAPI->Color4f( go, go, go, 1.0f );
		Tri_Vertex( L.cx + c * L.ringOuter, yo, 1.0f, 0.5f );
		gEngfuncs.pTriAPI->Color4f( gi, gi, gi, 1.0f );
		Tri_Vertex( L.cx + c * L.ringInner, yi, 0.0f, 0.5f );
	}
	gEngfuncs.pTriAPI->End();

	if( alphaTestOff )
	{
		Tri_AlphaTest( true );	// give the rest of the radar the state it had before the ring
		Tri_BindWhite();
	}
}

// the player arrow: a notched triangle pointing at a screen angle; size is the tip distance
static void Tri_Arrow( float cx, float cy, float angDeg, float size, float cr, float cg, float cb, float ca )
{
	Tri_Sprite( g_hArrow, cx, cy, size / MASK_FILL, angDeg, cr, cg, cb, ca );
}

static void Tri_Diamond( float cx, float cy, float r, float cr, float cg, float cb, float ca )
{
	Tri_Sprite( g_hDiamond, cx, cy, r / MASK_FILL, 0.0f, cr, cg, cb, ca );
}

// P15i: the C4 mark, a filled square with a dark outline (red-orange, the C4 colour); alpha 1 = full, lower = the dim half of the planted blink
static void Tri_BombSquare( float cx, float cy, float half, float alpha )
{
	Tri_Sprite( g_hWhite, cx, cy, half + 1.0f, 0.0f, 0.03f, 0.04f, 0.06f, 0.95f * alpha );
	Tri_Sprite( g_hWhite, cx, cy, half, 0.0f, 1.0f, 0.25f, 0.08f, alpha );
}

// P15cq.7 (H75): the hostage mark: a light-yellow square with a white outline inside a dark one, and a dark figure (head and shoulders) on it; team neutral and square like the C4 mark
// but pale and larger, so it is told from the blue dot, the red diamond and the red-orange C4 square at a glance
static void Tri_Hostage( float cx, float cy, float half )
{
	Tri_Sprite( g_hWhite, cx, cy, half + 1.5f, 0.0f, 0.03f, 0.04f, 0.06f, 0.95f );
	Tri_Sprite( g_hWhite, cx, cy, half + 0.5f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f );
	Tri_Sprite( g_hWhite, cx, cy, half - 0.5f, 0.0f, MinimapMath::kHostageRgb[0], MinimapMath::kHostageRgb[1], MinimapMath::kHostageRgb[2], 1.0f );
	Tri_FillCircle( cx, cy - half * 0.38f, half * 0.28f, 8, 0.12f, 0.1f, 0.05f, 1.0f );
	Tri_Sprite( g_hTriangle, cx, cy + half * 0.38f, half * 0.62f / MASK_FILL, 0.0f, 0.12f, 0.1f, 0.05f, 1.0f );
}

// small height chevron: up when the marker is above the player, down when below
static void Tri_Chevron( float cx, float cy, bool up )
{
	Tri_Sprite( g_hTriangle, cx, cy, 3.5f / MASK_FILL, up ? 0.0f : 180.0f, 1.0f, 1.0f, 1.0f, 0.95f );
}


/*
=============================================================================

  CHudMinimap

=============================================================================
*/
int CHudMinimap::Init( void )
{
	HOOK_MESSAGE( TFRadar );
	tf_minimap_size = CVAR_REGISTER( "tf_minimap_size", "0", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_zoom = CVAR_REGISTER( "tf_minimap_zoom", "1500", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_rotate = CVAR_REGISTER( "tf_minimap_rotate", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	tf_minimap_alpha = CVAR_REGISTER( "tf_minimap_alpha", "0.9", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );

#ifdef TF_DEV_TESTS
	tf_dev_radar_border = CVAR_REGISTER( "tf_dev_radar_border", "0", FCVAR_CLIENTDLL );
	tf_dev_radar_grey = CVAR_REGISTER( "tf_dev_radar_grey", "", FCVAR_CLIENTDLL );
	tf_dev_radar_bg = CVAR_REGISTER( "tf_dev_radar_bg", "", FCVAR_CLIENTDLL );
	Minimap_RegisterSelfTest();
#endif

	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudMinimap::VidInit( void )
{
	MakeWhite();
	BuildMasks();
	hud_font::g_InkCache.Reset();	// P14t: the engine reloads the HUD font on a video restart
	return 1;
}

// P15cv.4 (C3): the rescue zones: a green outline (2 px) and a 20 % fill in the zone's real shape, clipped to the disc. The shape is turned to disc offsets (y up) with the same
// WorldToDisc as every other marker, the fill is clipped by Sutherland-Hodgman against a 32-sided polygon just inside the rim, each outline edge by the same half-planes.
static void ClipHalfPlane( const std::vector<Vector2D> &in, std::vector<Vector2D> &out, const Vector2D &n, float d )
{
	out.clear();
	for( size_t i = 0; i < in.size(); i++ )
	{
		const Vector2D &a = in[i], &b = in[( i + 1 ) % in.size()];
		const float da = n.x * a.x + n.y * a.y - d, db = n.x * b.x + n.y * b.y - d;
		if( da <= 0.0f )
			out.push_back( a );
		if(( da < 0.0f && db > 0.0f ) || ( da > 0.0f && db < 0.0f ))
		{
			const float t = da / ( da - db );
			out.push_back( Vector2D( a.x + ( b.x - a.x ) * t, a.y + ( b.y - a.y ) * t ));
		}
	}
}

static bool ClipSegment( Vector2D &a, Vector2D &b, float clipR )
{
	const int sides = 32;
	const float d = clipR * cosf( (float)M_PI / sides );
	float t0 = 0.0f, t1 = 1.0f;
	const Vector2D dir( b.x - a.x, b.y - a.y );
	for( int i = 0; i < sides; i++ )
	{
		const float ang = ( (float)i + 0.5f ) / sides * 2.0f * (float)M_PI;
		const Vector2D n( cosf( ang ), sinf( ang ));
		const float da = n.x * a.x + n.y * a.y - d, dd = n.x * dir.x + n.y * dir.y;
		if( fabsf( dd ) < 1e-6f )
		{
			if( da > 0.0f )
				return false;
			continue;
		}
		const float t = -da / dd;
		if( dd > 0.0f ) { if( t < t1 ) t1 = t; }
		else if( t > t0 ) t0 = t;
		if( t0 > t1 )
			return false;
	}
	const Vector2D a0 = a;
	a = Vector2D( a0.x + dir.x * t0, a0.y + dir.y * t0 );
	b = Vector2D( a0.x + dir.x * t1, a0.y + dir.y * t1 );
	return true;
}

static void Tri_Line( float x0, float y0, float x1, float y1, float width, float cr, float cg, float cb, float ca )
{
	const float dx = x1 - x0, dy = y1 - y0, len = sqrtf( dx * dx + dy * dy );
	if( len < 0.01f )
		return;
	const float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, ca );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	Tri_Vertex( x0 + nx, y0 + ny );
	Tri_Vertex( x1 + nx, y1 + ny );
	Tri_Vertex( x1 - nx, y1 - ny );
	Tri_Vertex( x0 - nx, y0 - ny );
	gEngfuncs.pTriAPI->End();
}

static void DrawRescueZones( float cx, float cy, float R, const Vector2D &playerXY, float theta, float zoom )
{
	const std::vector<tf_hostage_rules::Zone> &zones = g_MinimapMarkers.RescueZones();
	if( zones.empty())
		return;
	const float clipR = R - 1.0f;
	const float *rgb = MinimapMath::kRescueZoneRgb;
	Tri_BindWhite();
	for( size_t zi = 0; zi < zones.size(); zi++ )
	{
		Vector2D world[MinimapMath::kMaxZonePolyVerts];
		const int n = MinimapMath::ZonePolygon( zones[zi], world, MinimapMath::kMaxZonePolyVerts );
		if( n < 3 )
			continue;
		std::vector<Vector2D> poly, a, b;
		for( int i = 0; i < n; i++ )
			poly.push_back( MinimapMath::WorldToDisc( world[i], playerXY, theta, zoom, R ));
		// the fill
		a = poly;
		const int sides = 32;
		const float d = clipR * cosf( (float)M_PI / sides );
		for( int i = 0; i < sides && !a.empty(); i++ )
		{
			const float ang = ( (float)i + 0.5f ) / sides * 2.0f * (float)M_PI;
			ClipHalfPlane( a, b, Vector2D( cosf( ang ), sinf( ang )), d );
			a.swap( b );
		}
		if( a.size() >= 3 )
		{
			gEngfuncs.pTriAPI->Color4f( rgb[0], rgb[1], rgb[2], MinimapMath::kRescueZoneFill );
			gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
			for( size_t i = 0; i < a.size(); i++ )
				Tri_Vertex( cx + a[i].x, cy - a[i].y );
			gEngfuncs.pTriAPI->End();
		}
		// the outline
		for( int i = 0; i < n; i++ )
		{
			Vector2D p0 = poly[i], p1 = poly[( i + 1 ) % n];
			if( ClipSegment( p0, p1, clipR ))
				Tri_Line( cx + p0.x, cy - p0.y, cx + p1.x, cy - p1.y, MinimapMath::kRescueZoneLinePx, rgb[0], rgb[1], rgb[2], 1.0f );
		}
	}
}

void CHudMinimap::Reset( void )
{
}

static int Minimap_DrawImpl( void )
{
	if( !tf_minimap || tf_minimap->value == 0.0f || gHUD.m_iIntermission )
		return 1;

	if( !g_Minimap.HasWorld() || !g_Minimap.HasFullPass( ))
		return 1;
	EnsureMinimapTextures();
	if( !g_hWhite.Initialized( ))
		return 1;

	cl_entity_t *player = gEngfuncs.GetLocalPlayer();
	if( !player )
		return 1;

	// the feet: origin minus the half hull height (not sent yet means a standing player)
	float feetZ = player->origin.z + ( player->curstate.mins.z != 0.0f ? player->curstate.mins.z : -36.0f );
	const MinimapSlice *slice = g_Minimap.AcquireSlice( feetZ );
	if( !slice || !slice->texture.Initialized( ) || !tf_tex::Valid( const_cast<MinimapSlice *>( slice )->texture, slice->texName, "minimap_slice" ))
		return 1;

	// layout (P14s): diameter, border width, ring radii and centre come from the pure MinimapMath functions
	int borderPx = MinimapMath::BorderWidth( ScreenHeight );
	hud_style::GreyRamp ringRamp = MinimapMath::kRingRamp;
	float ringOpacity = MinimapMath::kRingOpacity;
	int bgR = MinimapMath::kRadarBgR, bgG = MinimapMath::kRadarBgG, bgB = MinimapMath::kRadarBgB;
#ifdef TF_DEV_TESTS
	if( tf_dev_radar_border && tf_dev_radar_border->value >= 1.0f )
		borderPx = bound( 1, (int)tf_dev_radar_border->value, 64 );
	if( tf_dev_radar_bg && tf_dev_radar_bg->string[0] )
	{
		int r, g, b;
		if( sscanf( tf_dev_radar_bg->string, "%d %d %d", &r, &g, &b ) == 3 )
		{
			bgR = bound( 0, r, 255 ); bgG = bound( 0, g, 255 ); bgB = bound( 0, b, 255 );
		}
	}
	if( tf_dev_radar_grey && tf_dev_radar_grey->string[0] )
	{
		int t, b, a;
		const int n = sscanf( tf_dev_radar_grey->string, "%d %d %d", &t, &b, &a );
		if( n >= 2 )
		{
			ringRamp.top = (float)bound( 0, t, 255 ); ringRamp.bottom = (float)bound( 0, b, 255 );
			if( n >= 3 ) ringOpacity = (float)bound( 0, a, 100 ) / 100.0f;
		}
	}
#endif
	const MinimapMath::RadarLayout L = MinimapMath::Layout( MinimapMath::Diameter( tf_minimap_size ? tf_minimap_size->value : 0.0f, ScreenHeight ), borderPx );
	const float R = L.R, cx = L.cx, cy = L.cy;

	{
		static int lastBorder = -1, lastScreenH = -1, lastBg = -1, lastGrey = -1;
		static float lastR = -1.0f;
		const int bgKey = ( bgR << 16 ) | ( bgG << 8 ) | bgB;
		const int ringTop = (int)( ringRamp.top + 0.5f ), ringBottom = (int)( ringRamp.bottom + 0.5f );
		const int ringAlphaPct = (int)( ringOpacity * 100.0f + 0.5f );
		const int greyKey = ( ringTop << 16 ) | ( ringBottom << 8 ) | ringAlphaPct;
		if( borderPx != lastBorder || ScreenHeight != lastScreenH || bgKey != lastBg || R != lastR || greyKey != lastGrey )
		{
			lastBorder = borderPx; lastScreenH = ScreenHeight; lastBg = bgKey; lastR = R; lastGrey = greyKey;
			gEngfuncs.Con_DPrintf( "TFMINIMAP style diameter=%.0f border=%d ringInner=%.1f ringOuter=%.1f centre=%.1f bg=%d,%d,%d grey=%d..%d alpha=%d screen=%dx%d\n",
				R * 2.0f, borderPx, L.ringInner, L.ringOuter, cx, bgR, bgG, bgB, ringTop, ringBottom, ringAlphaPct, ScreenWidth, ScreenHeight );
		}
	}

	const float zoom = bound( 400.0f, tf_minimap_zoom ? tf_minimap_zoom->value : 1500.0f, 6000.0f );
	const float alpha = bound( 0.2f, tf_minimap_alpha ? tf_minimap_alpha->value : 0.9f, 1.0f );
	const bool rotate = tf_minimap_rotate ? tf_minimap_rotate->value != 0.0f : true;

	vec3_t viewAngles;
	gEngfuncs.GetViewAngles( viewAngles );
	const float yaw = viewAngles[YAW];
	const float viewBearing = MinimapMath::BearingFromYaw( yaw );
	const float theta = rotate ? yaw - 90.0f : 0.0f;
	const float facingScreen = rotate ? 0.0f : viewBearing;	// arrow angle on screen
	const Vector2D playerXY( player->origin.x, player->origin.y );
	const MinimapFrame &frame = g_Minimap.GetFrame();

	// --- P14s: solid background first, so nothing behind the radar shows through the map's transparent texels
	BuildRimTable();
	Tri_FillDisc( cx, cy, R, bgR / 255.0f, bgG / 255.0f, bgB / 255.0f );

	// --- the disc: every rim vertex gets the UV of the world point under it
	GL_Bind( 0, slice->texture );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, alpha );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
	{
		Vector2D uv = MinimapMath::WorldToUV( playerXY, frame );
		Tri_Vertex( cx, cy, uv.x, uv.y );
		for( int i = 0; i <= DISC_SEGMENTS; i++ )
		{
			Vector2D off( g_rimCos[i] * R, g_rimSin[i] * R );	// disc offset, y up (same rim points as the background disc)
			Vector2D world = MinimapMath::DiscToWorld( off, playerXY, theta, zoom, R );
			uv = MinimapMath::WorldToUV( world, frame );
			Tri_Vertex( cx + off.x, cy - off.y, uv.x, uv.y );
		}
	}
	gEngfuncs.pTriAPI->End();

	// --- everything else is untextured
	Tri_BindWhite();

	// view cone: half-angle = half of the horizontal FOV, a soft wedge texture drawn additively at a low strength
	// (CONE_STRENGTH), a light warm tint that keeps the contrast under it. Rebuilt when the integer FOV changes.
	{
		int fov = gHUD.m_iFOV ? gHUD.m_iFOV : 90;
		fov = bound( 10, fov, 160 );
		if( fov != g_iWedgeFov || !tf_tex::Valid( g_hWedge, "*minimap_wedge", "minimap" ))
		{
			FreeMask( g_hWedge, "*minimap_wedge" );
			g_hWedge = MakeWedge( "*minimap_wedge", fov * 0.5f );
			g_iWedgeFov = fov;
			if( tf_minimap_debug && tf_minimap_debug->value >= 1.0f )
				ALERT( at_console, "Minimap: cone wedge fov %i, texture %s\n", fov, g_hWedge.Initialized() ? "ok" : "FAILED" );
		}

		gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
		Tri_Sprite( g_hWedge, cx, cy, R * 0.5f / MASK_FILL, facingScreen, 1.0f, 0.88f, 0.45f, CONE_STRENGTH );
		gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	}

	// P14u: one translucent ring, grey ramp 200 -> 128 at 45 % (no rim ticks, no outline, no bevel)
	Tri_GradientRing( L, ringRamp, ringOpacity, bgR / 255.0f, bgG / 255.0f, bgB / 255.0f );

	// P15cv.4: the rescue zones (both teams, spectators), under the markers
	DrawRescueZones( cx, cy, R, playerXY, theta, zoom );

	// markers: teammates (blue dots), enemies heard firing, or spotted NPCs (red diamonds), objectives (lettered badges).
	// Out of range teammates and objectives are pinned to the rim, enemies are not (P15cs.3: except the humans a living nemesis tracks).
	struct Badge { int drawX, drawY; char label[4]; };
	std::vector<Badge> badges;
	{
		std::vector<MinimapMarker> markers;
		g_MinimapMarkers.Collect( markers );

		for( size_t i = 0; i < markers.size(); i++ )
		{
			const MinimapMarker &m = markers[i];
			Vector2D off = MinimapMath::WorldToDisc( Vector2D( m.origin.x, m.origin.y ), playerXY, theta, zoom, R );
			const bool bombOnCarrier = m.type == MinimapMarkerType::Bomb && m.bombKind == 1 && !m.isLocal;	// P15i: shares the carrier's dot or diamond
			float radius = m.type == MinimapMarkerType::Objective ? 8.0f : ( ( m.type == MinimapMarkerType::Teammate || ( bombOnCarrier && !m.onEnemy )) ? 3.5f : ( m.type == MinimapMarkerType::Hostage ? 6.5f : 5.0f ));
			bool pinned = false;
			Vector2D pos = MinimapMath::PinToRim( off, R, radius + MinimapMath::kPinGapPx, &pinned );
			if( m.type == MinimapMarkerType::Bomb && m.isLocal )
				pos = Vector2D( 0.0f, 0.0f );

			if(( m.type == MinimapMarkerType::SpottedEnemy || ( bombOnCarrier && m.onEnemy )) && pinned && !m.tracked )	// P15cs.3: a tracked human (the nemesis's view) is pinned to the rim, never dropped
				continue;

			float sx = cx + pos.x, sy = cy - pos.y;
			float chevX = sx, chevY = sy;	// where the height chevron is anchored: the drawn marker centre

			if( m.type == MinimapMarkerType::Teammate )
			{
				float r = pinned ? 2.5f : 3.5f;
				Tri_FillCircle( sx, sy, r + 1.0f, 12, 0.03f, 0.04f, 0.06f, 0.95f );
				Tri_FillCircle( sx, sy, r, 12, MinimapMath::kTeammateRgb[0], MinimapMath::kTeammateRgb[1], MinimapMath::kTeammateRgb[2], 1.0f );
			}
			else if( m.type == MinimapMarkerType::Hostage )
				Tri_Hostage( sx, sy, pinned ? 4.5f : 5.5f );
			else if( m.type == MinimapMarkerType::SpottedEnemy )
			{
				const float dr = pinned ? 0.8f : 1.0f;	// a pinned (far) tracked marker is a little smaller, as a pinned teammate is
				Tri_Diamond( sx, sy, 6.0f * dr, 0.03f, 0.04f, 0.06f, 0.95f );
				Tri_Diamond( sx, sy, 4.5f * dr, MinimapMath::kEnemyRgb[0], MinimapMath::kEnemyRgb[1], MinimapMath::kEnemyRgb[2], 1.0f );
			}
			else if( m.type == MinimapMarkerType::Bomb )
			{
				// P15i: carried: a small square at the upper right of the carrier's dot / diamond (the local carrier: a larger one at the
				// disc centre, under the player arrow); dropped: a steady square; planted: a square blinking at 2 Hz (full, then dim)
				if( m.isLocal )
					Tri_BombSquare( sx, sy, 7.0f, 1.0f );
				else if( m.bombKind == 1 )
					Tri_BombSquare( sx + ( m.onEnemy ? 6.0f : 5.0f ), sy - ( m.onEnemy ? 6.0f : 5.0f ), 3.0f, 1.0f );
				else
				{
					const bool bright = m.bombKind != 3 || fmodf( gEngfuncs.GetClientTime(), 0.5f ) < 0.25f;
					Tri_BombSquare( sx, sy, 4.5f, bright ? 1.0f : 0.35f );
				}
			}
			else
			{
				// P14t: the letter is centred on its visible pixels (the real HUD-font glyph ink box). The letter is
				// drawn on whole pixels, so the circle moves (at most half a pixel) onto the letter's exact ink centre.
				const byte ch = (byte)m.label[0];
				hud_font::GlyphPlacement gp = hud_font::CentreGlyph( sx, sy, hud_font::g_InkCache.Get( ch ), hud_font::g_InkCache.Scale(),
					gHUD.m_scrinfo.charWidths[ch], gHUD.m_scrinfo.iCharHeight );
				chevX = gp.inkCx; chevY = gp.inkCy;
				Tri_FillCircle( chevX, chevY, 9.0f, 16, 1.0f, 0.78f, 0.2f, 1.0f );
				Tri_FillCircle( chevX, chevY, 7.5f, 16, 0.06f, 0.07f, 0.1f, 0.97f );
				Badge b;
				b.drawX = gp.drawX; b.drawY = gp.drawY;
				b.label[0] = m.label[0]; b.label[1] = 0;
				badges.push_back( b );
			}

			// height hint: the marker is more than 96 units above or below the player
			float dz = m.origin.z - player->origin.z;
			if( fabsf( dz ) > 96.0f )
				Tri_Chevron( chevX + radius + 4.0f, chevY, dz > 0.0f );
		}
	}

	// player arrow (dark outline, then white)
	Tri_Arrow( cx, cy, facingScreen, 11.0f, 0.03f, 0.04f, 0.06f, 0.95f );
	Tri_Arrow( cx, cy, facingScreen, 8.5f, 1.0f, 1.0f, 1.0f, 1.0f );

	gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, 1.0f );
	gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );

	// --- text: the objective badge letters
	// P12b (human, 2026-11-29): no N/E/S/W letters or backing discs on the rim, in either mode
	// badge letters
	for( size_t i = 0; i < badges.size(); i++ )
		gHUD.DrawHudString( badges[i].drawX, badges[i].drawY, ScreenWidth, badges[i].label, 255, 200, 50 );


	return 1;
}

int CHudMinimap::Draw( float flTime )
{
	const bool log = tf_minimap_debug && tf_minimap_debug->value >= 1.0f;
	static double sumMs = 0.0, maxMs = 0.0;
	static int frames = 0;

	double start = log ? Sys_DoubleTime() : 0.0;
	int result = Minimap_DrawImpl();

	// developer log: average and worst CPU time of the HUD draw every 300 frames
	if( log )
	{
		double ms = ( Sys_DoubleTime() - start ) * 1000.0;
		sumMs += ms;
		maxMs = Q_max( maxMs, ms );
		if( ++frames >= 300 )
		{
			ALERT( at_console, "Minimap: HUD draw avg %.3f ms, max %.3f ms (%i frames)\n", sumMs / frames, maxMs, frames );
			sumMs = maxMs = 0.0;
			frames = 0;
		}
	}

	return result;
}

int CHudMinimap::MsgFunc_TFRadar( const char *pszName, int iSize, void *pbuf )
{
	return g_MinimapMarkers.MsgFunc_TFRadar( pszName, iSize, pbuf );
}

#ifdef TF_DEV_TESTS
// P15ca.19: test-build hooks of tf_hud_texture_selftest
static void MinimapTable( TextureHandle *&h, const char *&name, int i )
{
	static TextureHandle *const hs[] = { &g_hWhite, &g_hCircleS, &g_hCircleL, &g_hDiamond, &g_hArrow, &g_hTriangle, &g_hSkirt };
	static const char *const ns[] = { "*minimap_white", "*minimap_circle_s", "*minimap_circle_l", "*minimap_diamond", "*minimap_arrow", "*minimap_triangle", "*minimap_skirt" };
	h = hs[i];
	name = ns[i];
}
void TF_Minimap_TestEnsure( void ) { EnsureMinimapTextures(); }
void TF_Minimap_TestEngineFree( int *slots, int maxSlots, int *count )
{
	for( int i = 0; i < 7; i++ )
	{
		TextureHandle *h; const char *n;
		MinimapTable( h, n, i );
		if( !h->Initialized( )) continue;
		if( *count < maxSlots ) slots[( *count )++] = (int)h->ToInt();
		TextureHandle copy = *h;
		FREE_TEXTURE( copy );
	}
}
int TF_Minimap_TestAudit( int *live )
{
	int bad = 0, ok = 0;
	for( int i = 0; i < 7; i++ )
	{
		TextureHandle *h; const char *n;
		MinimapTable( h, n, i );
		if( !h->Initialized( )) continue;
		if( !strcmp( tf_tex::SlotName( *h ), n )) ok++; else bad++;
	}
	if( live ) *live = ok;
	return bad;
}
#endif
