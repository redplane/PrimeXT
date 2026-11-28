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
#include <math.h>

#ifdef TF_DEV_TESTS
void Minimap_RegisterSelfTest( void );
#endif

#define DISC_SEGMENTS	64
#define MARGIN_PX	16.0f
#define RIM_WIDTH	3.0f

DECLARE_MESSAGE( m_Minimap, TFRadar )

static cvar_t *tf_minimap_size = NULL;
static cvar_t *tf_minimap_zoom = NULL;
static cvar_t *tf_minimap_rotate = NULL;
static cvar_t *tf_minimap_alpha = NULL;

static TextureHandle g_hWhite;	// 1x1 white texture for untextured TriAPI draws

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

static void Tri_FillCircle( float cx, float cy, float r, int segs, float cr, float cg, float cb, float ca )
{
	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, ca );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
	Tri_Vertex( cx, cy );
	for( int i = 0; i <= segs; i++ )
	{
		float a = (float)i / segs * 2.0f * (float)M_PI;
		Tri_Vertex( cx + cosf( a ) * r, cy + sinf( a ) * r );
	}
	gEngfuncs.pTriAPI->End();
}

static void Tri_Ring( float cx, float cy, float rIn, float rOut, int segs, float cr, float cg, float cb, float ca )
{
	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, ca );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_STRIP );
	for( int i = 0; i <= segs; i++ )
	{
		float a = (float)i / segs * 2.0f * (float)M_PI;
		float c = cosf( a ), s = sinf( a );
		Tri_Vertex( cx + c * rOut, cy + s * rOut );
		Tri_Vertex( cx + c * rIn, cy + s * rIn );
	}
	gEngfuncs.pTriAPI->End();
}

// a radial line segment (a tick) at a screen angle (0 = up, clockwise)
static void Tri_RadialQuad( float cx, float cy, float angDeg, float r0, float r1, float halfWidth, float cr, float cg, float cb, float ca )
{
	float a = angDeg * (float)M_PI / 180.0f;
	float dx = sinf( a ), dy = -cosf( a );	// outward direction
	float px = -dy, py = dx;		// perpendicular

	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, ca );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	Tri_Vertex( cx + dx * r0 + px * halfWidth, cy + dy * r0 + py * halfWidth );
	Tri_Vertex( cx + dx * r1 + px * halfWidth, cy + dy * r1 + py * halfWidth );
	Tri_Vertex( cx + dx * r1 - px * halfWidth, cy + dy * r1 - py * halfWidth );
	Tri_Vertex( cx + dx * r0 - px * halfWidth, cy + dy * r0 - py * halfWidth );
	gEngfuncs.pTriAPI->End();
}

// the player arrow: a notched triangle pointing at a screen angle
static void Tri_Arrow( float cx, float cy, float angDeg, float size, float cr, float cg, float cb, float ca )
{
	float a = angDeg * (float)M_PI / 180.0f;
	float dx = sinf( a ), dy = -cosf( a );
	float px = -dy, py = dx;

	// tip, left, notch, right
	float tx = cx + dx * size, ty = cy + dy * size;
	float lx = cx - dx * size * 0.7f + px * size * 0.65f, ly = cy - dy * size * 0.7f + py * size * 0.65f;
	float nx = cx - dx * size * 0.25f, ny = cy - dy * size * 0.25f;
	float rx = cx - dx * size * 0.7f - px * size * 0.65f, ry = cy - dy * size * 0.7f - py * size * 0.65f;

	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, ca );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
	Tri_Vertex( tx, ty );
	Tri_Vertex( lx, ly );
	Tri_Vertex( nx, ny );
	Tri_Vertex( rx, ry );
	gEngfuncs.pTriAPI->End();
}

static void Tri_Diamond( float cx, float cy, float r, float cr, float cg, float cb, float ca )
{
	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, ca );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	Tri_Vertex( cx, cy - r );
	Tri_Vertex( cx + r, cy );
	Tri_Vertex( cx, cy + r );
	Tri_Vertex( cx - r, cy );
	gEngfuncs.pTriAPI->End();
}

// small height chevron: up when the marker is above the player, down when below
static void Tri_Chevron( float cx, float cy, bool up )
{
	float d = up ? -1.0f : 1.0f;
	gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, 0.95f );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLES );
	Tri_Vertex( cx, cy + d * 3.0f );
	Tri_Vertex( cx - 3.0f, cy - d * 2.0f );
	Tri_Vertex( cx + 3.0f, cy - d * 2.0f );
	gEngfuncs.pTriAPI->End();
}

static int StringWidth( const char *s )
{
	int w = 0;
	for( const byte *p = (const byte *)s; *p; p++ )
		w += gHUD.m_scrinfo.charWidths[*p];
	return w;
}

static void DrawCenteredString( float cx, float y, const char *s, int r, int g, int b )
{
	char buf[64];
	Q_strncpy( buf, s, sizeof( buf ));
	int x = (int)( cx - StringWidth( buf ) * 0.5f );
	gHUD.DrawHudString( x, (int)y, ScreenWidth, buf, r, g, b );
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
	Minimap_RegisterSelfTest();
#endif

	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudMinimap::VidInit( void )
{
	if( g_hWhite.Initialized( ))
		FREE_TEXTURE( g_hWhite );

	const byte white[4] = { 255, 255, 255, 255 };
	g_hWhite = CREATE_TEXTURE( "*minimap_white", 1, 1, white, TF_NOMIPMAP | TF_NEAREST | TF_CLAMP | TF_HAS_ALPHA );
	return 1;
}

void CHudMinimap::Reset( void )
{
}

static int Minimap_DrawImpl( void )
{
	if( !tf_minimap || tf_minimap->value == 0.0f || gHUD.m_iIntermission )
		return 1;

	if( !g_Minimap.HasWorld() || !g_Minimap.HasFullPass( ) || !g_hWhite.Initialized( ))
		return 1;

	cl_entity_t *player = gEngfuncs.GetLocalPlayer();
	if( !player )
		return 1;

	// the feet: origin minus the half hull height (not sent yet means a standing player)
	float feetZ = player->origin.z + ( player->curstate.mins.z != 0.0f ? player->curstate.mins.z : -36.0f );
	const MinimapSlice *slice = g_Minimap.AcquireSlice( feetZ );
	if( !slice || !slice->texture.Initialized( ))
		return 1;

	// layout: diameter, centre
	float diameter = tf_minimap_size ? tf_minimap_size->value : 0.0f;
	if( diameter <= 0.0f )
		diameter = 0.24f * ScreenHeight;
	diameter = bound( 128.0f, diameter, 480.0f );
	const float R = diameter * 0.5f;
	const float cx = MARGIN_PX + R + RIM_WIDTH;
	const float cy = MARGIN_PX + R + RIM_WIDTH;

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
			float a = (float)i / DISC_SEGMENTS * 2.0f * (float)M_PI;
			Vector2D off( cosf( a ) * R, -sinf( a ) * R );	// disc offset, y up
			Vector2D world = MinimapMath::DiscToWorld( off, playerXY, theta, zoom, R );
			uv = MinimapMath::WorldToUV( world, frame );
			Tri_Vertex( cx + off.x, cy - off.y, uv.x, uv.y );
		}
	}
	gEngfuncs.pTriAPI->End();

	// --- everything else is untextured
	Tri_BindWhite();

	// view cone: half-angle = half of the horizontal FOV, fading out in steps (constant colour per step,
	// the TriAPI does not take per-vertex colour reliably)
	{
		float fov = gHUD.m_iFOV ? (float)gHUD.m_iFOV : 90.0f;
		float half = bound( 10.0f, fov, 160.0f ) * 0.5f;
		float len = R * 0.45f;
		const int steps = 6, arcs = 12;

		for( int k = 0; k < steps; k++ )
		{
			float r0 = len * k / steps, r1 = len * ( k + 1 ) / steps;
			gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, 0.34f * ( 1.0f - (float)k / steps ));
			gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_STRIP );
			for( int i = 0; i <= arcs; i++ )
			{
				float a = ( facingScreen - half + ( 2.0f * half ) * i / arcs ) * (float)M_PI / 180.0f;
				Tri_Vertex( cx + sinf( a ) * r1, cy - cosf( a ) * r1 );
				Tri_Vertex( cx + sinf( a ) * r0, cy - cosf( a ) * r0 );
			}
			gEngfuncs.pTriAPI->End();
		}
	}

	// rim: dark outline, light inner line, ticks
	Tri_Ring( cx, cy, R - 1.0f, R + RIM_WIDTH, DISC_SEGMENTS, 0.03f, 0.04f, 0.06f, 0.95f );
	Tri_Ring( cx, cy, R - 1.0f, R + 0.5f, DISC_SEGMENTS, 0.72f, 0.82f, 1.0f, 0.9f );
	for( int i = 0; i < 24; i++ )
	{
		float ang = i * 15.0f - ( rotate ? viewBearing : 0.0f );
		bool major = ( i % 6 ) == 0;
		Tri_RadialQuad( cx, cy, ang, R - ( major ? 9.0f : 5.0f ), R - 1.0f, major ? 1.2f : 0.7f, 0.72f, 0.82f, 1.0f, major ? 0.95f : 0.6f );
	}

	// markers: teammates (blue dots), spotted enemies (orange diamonds), objectives (lettered badges).
	// Out of range teammates and objectives are pinned to the rim, enemies are not.
	struct Badge { float x, y; char label[4]; };
	std::vector<Badge> badges;
	{
		std::vector<MinimapMarker> markers;
		g_MinimapMarkers.Collect( markers );

		for( size_t i = 0; i < markers.size(); i++ )
		{
			const MinimapMarker &m = markers[i];
			Vector2D off = MinimapMath::WorldToDisc( Vector2D( m.origin.x, m.origin.y ), playerXY, theta, zoom, R );
			float radius = m.type == MinimapMarkerType::Objective ? 8.0f : ( m.type == MinimapMarkerType::Teammate ? 3.5f : 5.0f );
			bool pinned = false;
			Vector2D pos = MinimapMath::PinToRim( off, R, radius + RIM_WIDTH, &pinned );

			if( m.type == MinimapMarkerType::SpottedEnemy && pinned )
				continue;

			float sx = cx + pos.x, sy = cy - pos.y;

			if( m.type == MinimapMarkerType::Teammate )
			{
				float r = pinned ? 2.5f : 3.5f;
				Tri_FillCircle( sx, sy, r + 1.0f, 12, 0.03f, 0.04f, 0.06f, 0.95f );
				Tri_FillCircle( sx, sy, r, 12, 0.25f, 0.55f, 1.0f, 1.0f );
			}
			else if( m.type == MinimapMarkerType::SpottedEnemy )
			{
				Tri_Diamond( sx, sy, 6.0f, 0.03f, 0.04f, 0.06f, 0.95f );
				Tri_Diamond( sx, sy, 4.5f, 1.0f, 0.55f, 0.1f, 1.0f );
			}
			else
			{
				Tri_FillCircle( sx, sy, 9.0f, 16, 0.03f, 0.04f, 0.06f, 0.95f );
				Tri_FillCircle( sx, sy, 7.5f, 16, 1.0f, 0.78f, 0.2f, 1.0f );
				Badge b;
				b.x = sx; b.y = sy;
				Q_strncpy( b.label, m.label, sizeof( b.label ));
				badges.push_back( b );
			}

			// height hint: the marker is more than 96 units above or below the player
			float dz = m.origin.z - player->origin.z;
			if( fabsf( dz ) > 96.0f )
				Tri_Chevron( sx + radius + 4.0f, sy, dz > 0.0f );
		}
	}

	// N/E/S/W backing quads
	for( int i = 0; i < 4; i++ )
	{
		float ang = ( i * 90.0f - ( rotate ? viewBearing : 0.0f )) * (float)M_PI / 180.0f;
		float lx = cx + sinf( ang ) * ( R - 14.0f ), ly = cy - cosf( ang ) * ( R - 14.0f );
		Tri_FillCircle( lx, ly, 8.0f, 16, 0.03f, 0.04f, 0.06f, 0.75f );
	}

	// player arrow (dark outline, then white)
	Tri_Arrow( cx, cy, facingScreen, 11.0f, 0.03f, 0.04f, 0.06f, 0.95f );
	Tri_Arrow( cx, cy, facingScreen, 8.5f, 1.0f, 1.0f, 1.0f, 1.0f );

	gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, 1.0f );
	gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );

	// --- text: N/E/S/W on the rim, then the heading label under the disc
	static const char *letters[4] = { "N", "E", "S", "W" };
	for( int i = 0; i < 4; i++ )
	{
		float ang = ( i * 90.0f - ( rotate ? viewBearing : 0.0f )) * (float)M_PI / 180.0f;
		float lx = cx + sinf( ang ) * ( R - 14.0f ), ly = cy - cosf( ang ) * ( R - 14.0f );
		const bool north = ( i == 0 );
		DrawCenteredString( lx, ly - gHUD.m_scrinfo.iCharHeight * 0.5f, letters[i], north ? 255 : 220, north ? 190 : 230, north ? 60 : 255 );
	}

	// badge letters
	for( size_t i = 0; i < badges.size(); i++ )
		DrawCenteredString( badges[i].x, badges[i].y - gHUD.m_scrinfo.iCharHeight * 0.5f, badges[i].label, 20, 20, 30 );

	// zone name, resolved at 4 Hz
	{
		static char zone[64] = "";
		static float nextResolve = 0.0f;
		float now = gEngfuncs.GetClientTime();
		if( now >= nextResolve || now < nextResolve - 1.0f )
		{
			nextResolve = now + 0.25f;
			const char *name = g_MinimapZones.Resolve( Vector( player->origin.x, player->origin.y, feetZ ), g_MinimapMarkers.Objectives( ));
			Q_strncpy( zone, name, sizeof( zone ));
		}

		char label[96];
		Q_snprintf( label, sizeof( label ), "%s \xB7 %s %03d\xB0", zone, MinimapMath::Cardinal8( viewBearing ), (int)( viewBearing + 0.5f ) % 360 );
		DrawCenteredString( cx, cy + R + RIM_WIDTH + 4.0f, label, 220, 230, 255 );
	}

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
