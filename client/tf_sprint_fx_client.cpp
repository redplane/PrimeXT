/*
tf_sprint_fx_client.cpp - Tactical Force P15cr.1: the zombie sprint's wider view and speed streaks
*/
#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "tf_owned_texture.h"
#include "tf_sprint_fx.h"
#include "tf_sprint_fx_client.h"
#include <math.h>

namespace tf_sprint_fx_client
{
namespace
{
tf_sprint_fx::Ramp g_ramp;
TextureHandle g_white;
int g_target = -1;
float g_loggedLevel = -1.0f;

float Now( void )
{
	return (float)gEngfuncs.GetClientTime();
}
}

void Reset( void )
{
	g_ramp = tf_sprint_fx::Ramp();
	g_loggedLevel = -1.0f;
}

void NoteServer( int flag )
{
	const bool on = flag != 0;
	if( on != g_ramp.on )
		gEngfuncs.Con_DPrintf( "TFZOMBIE sprintfx %s\n", on ? "on" : "off" );
	tf_sprint_fx::Note( g_ramp, on, Now());
}

void NoteObserverTarget( int target )
{
	if( target != g_target )
	{
		g_target = target;
		Reset();
	}
}

float LevelNow( void )
{
	return tf_sprint_fx::Level( g_ramp, Now());
}

float FovAdd( void )
{
	return tf_sprint_fx::FovAdd( g_ramp, Now());
}

void Draw( void )
{
	const float now = Now();
	const float level = tf_sprint_fx::Level( g_ramp, now );
	if( !( level > 0.0f ))
		return;
	if( !tf_tex::Valid( g_white, "*tf_sprint_white", "sprintfx" ))
	{
		tf_tex::Release( g_white, "*tf_sprint_white", "sprintfx" );
		const byte white[4] = { 255, 255, 255, 255 };
		g_white = CREATE_TEXTURE( "*tf_sprint_white", 1, 1, white, TF_NOMIPMAP | TF_NEAREST | TF_CLAMP | TF_HAS_ALPHA );
		if( !g_white.Initialized())
			return;
	}
	const float W = (float)ScreenWidth, H = (float)ScreenHeight;
	const float aspect = H > 0.0f ? W / H : 1.0f;
	const float halfW = 0.0015f * H + 1.0f;	// half the line width in pixels (about 2 px at 1080p)
	GL_Bind( 0, g_white );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	for( int i = 0; i < tf_sprint_fx::kStreakCount; i++ )
	{
		const tf_sprint_fx::Streak s = tf_sprint_fx::StreakAt( i, now, level, aspect );
		if( !( s.alpha > 0.001f ))
			continue;
		const float x0 = s.x0 * W, y0 = s.y0 * H, x1 = s.x1 * W, y1 = s.y1 * H;
		const float dx = x1 - x0, dy = y1 - y0;
		const float len = sqrtf( dx * dx + dy * dy );
		if( len < 1.0f )
			continue;
		const float nx = -dy / len * halfW, ny = dx / len * halfW;	// the line's width direction
		gEngfuncs.pTriAPI->Color4f( 210.0f / 255.0f, 230.0f / 255.0f, 1.0f, s.alpha );
		gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( x0 - nx, y0 - ny, 0.0f );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 0.0f ); gEngfuncs.pTriAPI->Vertex3f( x0 + nx, y0 + ny, 0.0f );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( x1 + nx, y1 + ny, 0.0f );
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 1.0f ); gEngfuncs.pTriAPI->Vertex3f( x1 - nx, y1 - ny, 0.0f );
		gEngfuncs.pTriAPI->End();
	}
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
}
}
