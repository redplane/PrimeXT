/*
hud_panels_draw.cpp - draws the HUD corner panels (Tactical Force P12f, P12j, P12k)
Box: gradient rows as TriAPI quads in real screen pixels; each panel is 10 % of the screen width x 10 % of its height (P12k).
Digits, slash, vest and cross are rasterised in code (hud_glyph_bake) at their exact pixel size, uploaded as nearest-filtered
textures and drawn 1:1 with TriAPI quads at integer pixels (additive, tinted): every screen pixel samples exactly one texel and
every stroke has the same width at every resolution. The ammo icons come from the HUD .spr files, smooth-resampled to size.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "hud_panels.h"
#include "hud_box_log.h"
#include "hud_glyph_bake.h"
#include "hud_firemode.h"
#include "tf_tdm_rules.h"
#include "tf_hostage_rules.h"
#include "tf_score_panel.h"
#include "tf_game_mode.h"
#include "weapons/tf_trigger_mode.h"
#include "tf_owned_texture.h"
#include "tf_zombie_hud.h"
#include "tf_survivor_rules.h"
#include <string.h>
#include <stdio.h>

using namespace hud_panels;
using hud_style::Rect;

namespace
{
struct BakedGlyph { TextureHandle tex; int w = 0, h = 0; char name[32] = ""; };	// P15ca.19: the name the texture was made under (it owns the slot only while the slot carries it)

BakedGlyph s_hDigit[10], s_aDigit[10], s_slash, s_cross, s_suit, s_white;	// health digits, ammo digits
BakedGlyph s_bullet, s_colon, s_clockIcon;	// P12o: the fire-mode indicator bullet
int s_lastFireMode = -1;
struct HKey { int dw, dh, vestW; };
struct AKey { int dw, dh, sw, sh; };
HKey s_hKey = { 0, 0, 0 };
AKey s_aKey = { 0, 0, 0, 0 };

struct AmmoSrc { bool measured, ok; char sprite[64]; wrect_t rc; GlyphSrc g; Rect crop; };
AmmoSrc s_ammoSrc[MAX_WEAPONS];
BakedGlyph s_ammoTex[MAX_WEAPONS];

// one decoded sprite at a time
byte s_rgb[256 * 256 * 3];
char s_rgbPath[128];
int s_rgbW = 0, s_rgbH = 0;
byte s_rgba[256 * 256 * 4];

bool LoadRgb( const char *path )
{
	if( s_rgbPath[0] && !Q_strcmp( s_rgbPath, path )) return true;
	s_rgbPath[0] = 0;
	int len = 0;
	byte *file = (byte *)LOAD_FILE( (char *)path, &len );
	if( !file ) return false;
	const bool ok = hud_bake::DecodeSpriteRgb( file, len, s_rgb, 256 * 256, s_rgbW, s_rgbH );
	FREE_FILE( file );
	if( ok ) Q_strncpy( s_rgbPath, path, sizeof( s_rgbPath ));
	return ok;
}

// P15ca.19: the glyph owns its texture: false when it was never made, was freed by the engine (map change) or its slot now holds another texture
bool Live( BakedGlyph &g )
{
	return tf_tex::Valid( g.tex, g.name, "hud_panels" );
}
bool AllLive( BakedGlyph *set, int n )
{
	bool ok = true;
	for( int i = 0; i < n; i++ ) ok = Live( set[i] ) && ok;
	return ok;
}

void FreeGlyph( BakedGlyph &g )
{
	tf_tex::Release( g.tex, g.name, "hud_panels" );
	g.w = g.h = 0;
}

bool MakeTexture( BakedGlyph &g, const char *name, int w, int h, const byte *rgba )
{
	FreeGlyph( g );
	g.tex = CREATE_TEXTURE( name, w, h, rgba, TF_NEAREST | TF_NOMIPMAP | TF_CLAMP );
	if( !g.tex.Initialized( )) return false;
	Q_strncpy( g.name, name, sizeof( g.name ));
	g.w = w;
	g.h = h;
	return true;
}

// every TriAPI render mode change goes through here so the exit state of a panel draw can be checked (P12k guard)
int s_mode = -1, s_exitMode[2] = { -1, -1 };
void SetMode( int mode )
{
	s_mode = mode;
	gEngfuncs.pTriAPI->RenderMode( mode );
}

void Vertex( float x, float y, float u, float v )
{
	gEngfuncs.pTriAPI->TexCoord2f( u, v );
	gEngfuncs.pTriAPI->Vertex3f( x, y, 0.0f );
}

int Clamp255( int v ) { return v < 0 ? 0 : ( v > 255 ? 255 : v ); }

// one textured quad of exactly the texture size at integer real pixels; additive, tinted
void DrawGlyph( BakedGlyph &g, int x, int y, int r, int gr, int b )
{
	if( !Live( g ) || g.w <= 0 ) return;
	GL_Bind( 0, g.tex );
	SetMode( kRenderTransAdd );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4ub( (byte)Clamp255( r ), (byte)Clamp255( gr ), (byte)Clamp255( b ), 255 );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	Vertex( (float)x, (float)y, 0.0f, 0.0f );
	Vertex( (float)( x + g.w ), (float)y, 1.0f, 0.0f );
	Vertex( (float)( x + g.w ), (float)( y + g.h ), 1.0f, 1.0f );
	Vertex( (float)x, (float)( y + g.h ), 0.0f, 1.0f );
	gEngfuncs.pTriAPI->End();
}

void FreeAllGlyphs( void )
{
	for( int i = 0; i < 10; i++ ) { FreeGlyph( s_hDigit[i] ); FreeGlyph( s_aDigit[i] ); }
	FreeGlyph( s_slash );
	FreeGlyph( s_bullet );
	FreeGlyph( s_colon );
	FreeGlyph( s_clockIcon );
	FreeGlyph( s_cross );
	FreeGlyph( s_suit );
	for( int i = 0; i < MAX_WEAPONS; i++ )
	{
		FreeGlyph( s_ammoTex[i] );
		s_ammoSrc[i].measured = false;
	}
	s_hKey = HKey{ 0, 0, 0 };
	s_aKey = AKey{ 0, 0, 0, 0 };
}

int RealParm( int parm, int fallback )
{
	const int v = RENDER_GET_PARM( parm, 0 );
	return v > 0 ? v : fallback;
}

bool BakeDigits( BakedGlyph *set, const char *prefix, int dw, int dh )
{
	if( dw > 256 || dh > 256 ) return false;
	bool ok = true;
	for( int n = 0; n < 10; n++ )
	{
		char name[24];
		Q_snprintf( name, sizeof( name ), "*tfhud_%s%d", prefix, n );
		hud_bake::BakeDigit( s_rgba, dw, dh, n );
		ok = MakeTexture( set[n], name, dw, dh, s_rgba ) && ok;
	}
	return ok;
}
}

// the box alpha comes from this ramp texture (texel i has alpha i): the engine TriAPI ignores the vertex alpha of Color4ub
static void MakeAlphaRamp( void )
{
	static byte ramp[256 * 4];
	for( int i = 0; i < 256; i++ ) { ramp[i * 4] = ramp[i * 4 + 1] = ramp[i * 4 + 2] = 255; ramp[i * 4 + 3] = (byte)i; }
	FreeGlyph( s_white );
	s_white.tex = CREATE_TEXTURE( "*tfhud_alpharamp", 256, 1, ramp, TF_NOMIPMAP | TF_NEAREST | TF_CLAMP | TF_HAS_ALPHA );
	Q_strncpy( s_white.name, "*tfhud_alpharamp", sizeof( s_white.name ));
	s_white.w = 256;
	s_white.h = 1;
}

// P15ca.19: rebuilt when the engine freed it (a map change) or another texture took its slot
static void EnsureAlphaRamp( void )
{
	if( !Live( s_white )) MakeAlphaRamp();
}

void HUD_PanelsVidInit( void )
{
	FreeAllGlyphs();
	MakeAlphaRamp();
	s_rgbPath[0] = 0;
}

Metrics HUD_PanelMetrics( void )
{
	Metrics m;
	memset( &m, 0, sizeof( m ));
	m.screenW = RealParm( PARM_SCREEN_WIDTH, ScreenWidth );
	m.screenH = RealParm( PARM_SCREEN_HEIGHT, ScreenHeight );
	m.hudScale = ScreenHeight > 0 ? (float)m.screenH / (float)ScreenHeight : 1.0f;
	return m;
}

static void EnsureHealthBaked( const HealthLayout &L )
{
	const HKey key = { L.digitW, L.digitH, L.acIcon.w };
	if( !memcmp( &key, &s_hKey, sizeof( key )) && AllLive( s_hDigit, 10 ) && Live( s_cross ) && Live( s_suit )) return;
	s_hKey = key;
	const bool ok = BakeDigits( s_hDigit, "hd", L.digitW, L.digitH );
	if( L.hpIcon.w <= 256 && L.hpIcon.h <= 256 )
	{
		hud_bake::BakeCross( s_rgba, L.hpIcon.w );
		MakeTexture( s_cross, "*tfhud_cross", L.hpIcon.w, L.hpIcon.h, s_rgba );
	}
	if( L.acIcon.w <= 256 && L.acIcon.h <= 256 )
	{
		hud_bake::BakeVest( s_rgba, L.acIcon.w, L.acIcon.h );
		MakeTexture( s_suit, "*tfhud_vest", L.acIcon.w, L.acIcon.h, s_rgba );
	}
	gEngfuncs.Con_DPrintf( "TFHUD health glyphs digits %dx%d (%s) cross %dx%d vest %dx%d\n", L.digitW, L.digitH, ok ? "baked" : "FAILED", L.hpIcon.w, L.hpIcon.h, L.acIcon.w, L.acIcon.h );
}

static void EnsureAmmoBaked( const AmmoLayout &L )
{
	const AKey key = { L.digitW, L.digitH, L.slashW, L.slashH };
	if( !memcmp( &key, &s_aKey, sizeof( key )) && AllLive( s_aDigit, 10 ) && Live( s_slash )) return;
	s_aKey = key;
	const bool ok = BakeDigits( s_aDigit, "ad", L.digitW, L.digitH );
	if( L.slashW <= 256 && L.slashH <= 256 )
	{
		hud_bake::BakeSlash( s_rgba, L.slashW, L.slashH );
		MakeTexture( s_slash, "*tfhud_slash", L.slashW, L.slashH, s_rgba );
	}
	for( int i = 0; i < MAX_WEAPONS; i++ ) FreeGlyph( s_ammoTex[i] );	// icons are baked again on first use
	gEngfuncs.Con_DPrintf( "TFHUD ammo glyphs digits %dx%d (%s) slash %dx%d\n", L.digitW, L.digitH, ok ? "baked" : "FAILED", L.slashW, L.slashH );
}

void HUD_PanelEnsureBaked( void )
{
	EnsureHealthBaked( LayoutHealth( HUD_PanelMetrics( )));
	AmmoInput in;
	memset( &in, 0, sizeof( in ));
	in.hasClip = true;
	EnsureAmmoBaked( LayoutAmmo( HUD_PanelMetrics( ), in ));
}

bool HUD_PanelTexInfo( int which, int &w, int &h, int &engineW, int &engineH )
{
	BakedGlyph *g = nullptr;
	if( which >= 0 && which < 10 ) g = &s_hDigit[which];
	else if( which == 10 ) g = &s_slash;
	else if( which == 11 ) g = &s_cross;
	else if( which == 12 ) g = &s_suit;
	else if( which >= 20 && which < 30 ) g = &s_aDigit[which - 20];
	w = h = engineW = engineH = 0;
	if( !g || !Live( *g )) return false;
	w = g->w;
	h = g->h;
	engineW = (int)g->tex.GetWidth();
	engineH = (int)g->tex.GetHeight();
	return true;
}

void HUD_DrawPanelBox( const hud_style::Rect &box, const char *name, int radius )
{
	using namespace hud_style;
	if( box.w <= 0 || box.h <= 0 ) return;
	if( radius < 0 ) radius = CornerRadius( box, ScreenHeight );
	if( radius > ( box.w < box.h ? box.w : box.h ) / 2 ) radius = ( box.w < box.h ? box.w : box.h ) / 2;

	const int screenW = RealParm( PARM_SCREEN_WIDTH, ScreenWidth ), screenH = RealParm( PARM_SCREEN_HEIGHT, ScreenHeight );
	if( hud_box_log::ShouldLog( name, { box.x, box.y, box.w, box.h }, screenW, screenH ))	// P15bz.1: once per box and screen size
		gEngfuncs.Con_DPrintf( "TFHUD box %s x=%d y=%d w=%d h=%d radius=%d screen=%dx%d\n", name, box.x, box.y, box.w, box.h, radius, screenW, screenH );

	EnsureAlphaRamp();
	GL_Bind( 0, s_white.tex );
	SetMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	for( int r = 0; r < box.h; r++ )
	{
		const int grey = RowGrey( r, box.h );
		const RowSpan span = Row( r, box.h, radius, kBoxAlpha );
		const int e = span.edgeAlpha ? 1 : 0;
		const int x = box.x + span.inset + e;
		const int w = box.w - 2 * ( span.inset + e );
		const float y = (float)( box.y + r );
		if( w > 0 )
		{
			gEngfuncs.pTriAPI->Color4ub( (byte)grey, (byte)grey, (byte)grey, 255 );
			const float ub = ( (float)kBoxAlpha + 0.5f ) / 256.0f;
			Vertex( (float)x, y, ub, 0.5f ); Vertex( (float)( x + w ), y, ub, 0.5f ); Vertex( (float)( x + w ), y + 1.0f, ub, 0.5f ); Vertex( (float)x, y + 1.0f, ub, 0.5f );
		}
		if( e )
		{
			const float xs[2] = { (float)( box.x + span.inset ), (float)( box.x + box.w - 1 - span.inset ) };
			gEngfuncs.pTriAPI->Color4ub( (byte)grey, (byte)grey, (byte)grey, 255 );
			for( int q = 0; q < 2; q++ )
			{
				const float ue = ( (float)span.edgeAlpha + 0.5f ) / 256.0f;
				Vertex( xs[q], y, ue, 0.5f ); Vertex( xs[q] + 1.0f, y, ue, 0.5f ); Vertex( xs[q] + 1.0f, y + 1.0f, ue, 0.5f ); Vertex( xs[q], y + 1.0f, ue, 0.5f );
			}
		}
	}
	gEngfuncs.pTriAPI->End();
}

#ifdef TF_DEV_TESTS
// Dev guard (human requirement 2026-11-29: smooth, no jitter): the drawn rects of a panel never change between frames unless the
// screen size or the slot (weapon, digit cells, icon size) changes. Counted and logged as "TFHUD JITTER".
static int s_jitter = 0;
int HUD_PanelJitterCount( void ) { return s_jitter; }
static void JitterGuard( int panel, const int *key, int nkey, const Rect *rects, int n )
{
	static int lastKey[2][12];
	static Rect lastRects[2][8];
	static bool valid[2] = { false, false };
	if( valid[panel] && !memcmp( lastKey[panel], key, nkey * sizeof( int )))
		for( int i = 0; i < n; i++ )
			if( memcmp( &lastRects[panel][i], &rects[i], sizeof( Rect )))
			{
				s_jitter++;
				gEngfuncs.Con_Printf( "TFHUD JITTER panel %d rect %d moved (%d,%d %dx%d -> %d,%d %dx%d) with an unchanged screen and slot\n", panel, i,
					lastRects[panel][i].x, lastRects[panel][i].y, lastRects[panel][i].w, lastRects[panel][i].h, rects[i].x, rects[i].y, rects[i].w, rects[i].h );
			}
	memcpy( lastKey[panel], key, nkey * sizeof( int ));
	memcpy( lastRects[panel], rects, n * sizeof( Rect ));
	valid[panel] = true;
}
#else
int HUD_PanelJitterCount( void ) { return 0; }
#endif

// the digits of DisplayValue( value ); a value of 0 draws a single "0"
static void DrawNumber( BakedGlyph *set, const hud_style::Rect &field, int dw, int value, bool rightAlign, int r, int g, int b, bool clip = false, int cap = kMaxDisplay )
{
	if( field.w <= 0 || field.h <= 0 ) return;
	const int v = clip ? DisplayClip( value ) : ( value < 0 ? 0 : ( value > cap ? cap : value ));	// P15ci.2: the cap is 1000 but the HP row's
	const int n = cap > kMaxDisplay && !clip ? DigitsWide( v ) : Digits( v );	// P15cs.1: the HP row may hold 5 digits
	int div = n == 5 ? 10000 : ( n == 4 ? 1000 : ( n == 3 ? 100 : ( n == 2 ? 10 : 1 )));
	for( int i = 0; i < n; i++, div /= 10 )
		DrawGlyph( set[( v / div ) % 10], rightAlign ? field.x + field.w - ( n - i ) * dw : DigitX( field, dw, v, i, rightAlign ), field.y, r, g, b );
}

#ifdef TF_DEV_TESTS
// dev only: tf_hud_test "hp ac clip reserve" overrides the shown values for screenshots (-1 or missing = keep)
static void TestValues( int &hp, int &ac, int &clip, int &reserve )
{
	static cvar_t *cv = nullptr;
	if( !cv ) cv = CVAR_REGISTER( "tf_hud_test", "", FCVAR_CLIENTDLL );
	int v[4] = { -1, -1, -1, -1 };
	if( !cv || !cv->string[0] || sscanf( cv->string, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3] ) < 1 ) return;
	if( v[0] >= 0 ) hp = v[0];
	if( v[1] >= 0 ) ac = v[1];
	if( v[2] >= 0 ) clip = v[2];
	if( v[3] >= 0 ) reserve = v[3];
}
#endif

void HUD_DrawHealthPanel( int health, int armour, int hpR, int hpG, int hpB )
{
	const Metrics m = HUD_PanelMetrics();
	const HealthLayout L = LayoutHealth( m, HealthCellsFor( tf_zombie_hud::MaxHealth()));	// P15cs.1: a fifth cell for a nemesis (10000 HP)
	EnsureHealthBaked( L );

#ifdef TF_DEV_TESTS
	{
		const int key[2] = { m.screenW, m.screenH };
		const Rect rs[7] = { L.box, L.acIcon, L.hpIcon, L.acField, L.hpField, L.acStrip, L.hpStrip };
		JitterGuard( 0, key, 2, rs, 7 );
	}
#endif
	HUD_DrawPanelBox( L.box, "health", L.radius );

	// AC row keeps the P12f colour, shows the local player's own armour (P15ba.7); HP row is red at low health, cross and number together
	int ar = gHUD.m_color.r, ag = gHUD.m_color.g, ab = gHUD.m_color.b;
	ScaleColors( ar, ag, ab, MIN_ALPHA );
	DrawGlyph( s_suit, L.acIcon.x, L.acIcon.y, ar, ag, ab );
	int shownAc = DisplayValue( armour );
#ifdef TF_DEV_TESTS
	{ int c = -1, rs = -1; TestValues( health, shownAc, c, rs ); }
#endif
	DrawNumber( s_hDigit, L.acField, L.digitW, shownAc, true, ar, ag, ab );
	DrawGlyph( s_cross, L.hpIcon.x, L.hpIcon.y, hpR, hpG, hpB );
	DrawNumber( s_hDigit, L.hpField, L.digitW, health, true, hpR, hpG, hpB, false, kMaxHealthDisplay );	// P15ci.2: a zombie's health is up to 8191
	tf_zombie_hud::DrawSkillBar( L.box.x, L.box.y, L.box.w );	// P15ci.4: the skill bar above the panel (a zombie only)
	SetMode( kRenderNormal );
	s_exitMode[0] = s_mode;
}

// the held weapon's ammo icon: measured once from the decoded .spr; false when it has none or the file is missing (P12h A5)
static bool AmmoIconSrc( const WEAPON *pw, AmmoSrc *&out )
{
	out = nullptr;
	if( pw->iId < 0 || pw->iId >= MAX_WEAPONS ) return false;
	if( !pw->hAmmo || pw->hAmmo == gHUD.m_hHudError || !pw->szAmmoSprite[0] ) return false;
	if( pw->rcAmmo.right <= pw->rcAmmo.left || pw->rcAmmo.bottom <= pw->rcAmmo.top ) return false;
	AmmoSrc &a = s_ammoSrc[pw->iId];
	if( !a.measured || Q_strcmp( a.sprite, pw->szAmmoSprite ) || memcmp( &a.rc, &pw->rcAmmo, sizeof( wrect_t )))
	{
		a.measured = true;
		a.ok = false;
		Q_strncpy( a.sprite, pw->szAmmoSprite, sizeof( a.sprite ));
		a.rc = pw->rcAmmo;
		FreeGlyph( s_ammoTex[pw->iId] );
		char path[128];
		Q_snprintf( path, sizeof( path ), "sprites/%s.spr", pw->szAmmoSprite );
		if( LoadRgb( path ))
		{
			const Rect r = { pw->rcAmmo.left, pw->rcAmmo.top, pw->rcAmmo.right - pw->rcAmmo.left, pw->rcAmmo.bottom - pw->rcAmmo.top };
			a.g = hud_bake::MeasureGlyph( s_rgb, s_rgbW, s_rgbH, r, a.crop );
			a.ok = a.g.cropW > 0;
		}
	}
	out = &a;
	return a.ok;
}


// P12o: the fire-mode indicator: 1 bullet = Semi, 2 = Full-Auto, 3 = Burst, above the ammo box, same colour as the ammo panel
static void HUD_DrawFireModeIndicator( const WEAPON *pw, const AmmoLayout &L, int r, int g, int b )
{
	const int mode = HUD_FireModeFor( pw->iId );
	const FireModeLayout fm = LayoutFireMode( HUD_PanelMetrics( ), L, mode );
	if( fm.bullets <= 0 || fm.bulletW > 256 || fm.bulletH > 256 ) return;
	if( !Live( s_bullet ) || s_bullet.w != fm.bulletW || s_bullet.h != fm.bulletH )
	{
		hud_bake::BakeBullet( s_rgba, fm.bulletW, fm.bulletH );
		MakeTexture( s_bullet, "*tfhud_bullet", fm.bulletW, fm.bulletH, s_rgba );
		gEngfuncs.Con_DPrintf( "TFHUD bullet glyph %dx%d\n", fm.bulletW, fm.bulletH );
	}
	if( s_lastFireMode != mode )
	{
		s_lastFireMode = mode;
		gEngfuncs.Con_DPrintf( "TFHUD firemode %s mode=%d bullets=%d\n", tf_trigger::ModeName( mode ), mode, fm.bullets );
	}
	for( int i = 0; i < fm.bullets; i++ )
		DrawGlyph( s_bullet, fm.cell[i].x, fm.cell[i].y, r, g, b );
}
// P15j: the round clock: the gradient box of the HP / AMMO panels and the ammo digits (the same digit size) with a baked colon
void HUD_DrawClockPanel( const char *text, int r, int g, int b )
{
	if( !text || strlen( text ) != 5 ) return;
	const Metrics m = HUD_PanelMetrics();
	const ClockLayout L = LayoutClock( m );
	AmmoInput in;
	memset( &in, 0, sizeof( in ));
	in.hasClip = true;
	EnsureAmmoBaked( LayoutAmmo( m, in ));	// the digits of the ammo row (same size as the clock's)
	if( ( !Live( s_colon ) || s_colon.w != L.colonW || s_colon.h != L.digitH ) && L.colonW <= 256 && L.digitH <= 256 )
	{
		hud_bake::BakeColon( s_rgba, L.colonW, L.digitH );
		MakeTexture( s_colon, "*tfhud_colon", L.colonW, L.digitH, s_rgba );
	}
	if( ( !Live( s_clockIcon ) || s_clockIcon.w != L.icon.w ) && L.icon.w <= 256 )
	{
		hud_bake::BakeClockIcon( s_rgba, L.icon.w );
		MakeTexture( s_clockIcon, "*tfhud_clockicon", L.icon.w, L.icon.h, s_rgba );
		gEngfuncs.Con_DPrintf( "TFHUD clock icon %dx%d\n", L.icon.w, L.icon.h );
	}
	HUD_DrawPanelBox( L.box, "clock", L.radius );
	DrawGlyph( s_clockIcon, L.icon.x, L.icon.y, r, g, b );	// the colour of the digits
	for( int i = 0; i < kClockChars; i++ )
	{
		if( i == 2 )
			DrawGlyph( s_colon, L.cell[i].x, L.cell[i].y, r, g, b );
		else if( text[i] >= '0' && text[i] <= '9' )
			DrawGlyph( s_aDigit[text[i] - '0'], L.cell[i].x, L.cell[i].y, r, g, b );
	}
	SetMode( kRenderNormal );
}

// P15s: a string of the 5x7 code font drawn as filled quads (one per run of set bits in a glyph row), soft white tinted by r, g, b
static void DrawCodeText( int x, int y, int scale, const char *text, int r, int g, int b )
{
	if( !text || scale <= 0 ) return;
	EnsureAlphaRamp();
	GL_Bind( 0, s_white.tex );
	SetMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4ub( (byte)Clamp255( r ), (byte)Clamp255( g ), (byte)Clamp255( b ), 255 );
	const float u = ( (float)kLabelAlpha + 0.5f ) / 256.0f;
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	for( const char *p = text; *p; p++ )
	{
		const Glyph *gl = FindGlyph( *p );
		const int w = gl ? gl->width : 5;
		if( gl )
		{
			for( int row = 0; row < kGlyphH; row++ )
			{
				Run runs[kGlyphH];
				const int n = RowRuns( gl->rows[row], gl->width, runs, kGlyphH );
				for( int k = 0; k < n; k++ )
				{
					const float x0 = (float)( x + runs[k].x * scale ), x1 = (float)( x + ( runs[k].x + runs[k].w ) * scale );
					const float y0 = (float)( y + row * scale ), y1 = (float)( y + ( row + 1 ) * scale );
					Vertex( x0, y0, u, 0.5f ); Vertex( x1, y0, u, 0.5f ); Vertex( x1, y1, u, 0.5f ); Vertex( x0, y1, u, 0.5f );
				}
			}
		}
		x += ( w + 1 ) * scale;
	}
	gEngfuncs.pTriAPI->End();
}

// P15y: the middle frame of the top-centre score display: the kill (frag) limit to win, the digits of the ammo row centred in the frame, no icon, no text
static void DrawLimitFrame( const ClockLayout &CL, int limit, int r, int g, int b )
{
	HUD_DrawPanelBox( CL.box, "tdm", CL.radius );
	if( limit <= 0 ) return;
	const int n = limit >= 100 ? 3 : ( limit >= 10 ? 2 : 1 );
	const hud_style::Rect field = { CL.box.x + ( CL.box.w - n * CL.digitW ) / 2, CL.box.y + ( CL.box.h - CL.digitH ) / 2, n * CL.digitW, CL.digitH };
	DrawNumber( s_aDigit, field, CL.digitW, limit, true, r, g, b );
}

// P15s: the team deathmatch score frames; P15y (human 2026-12-04): at the top centre, SF n | kill limit | REB n, no "FIRST TO" text, the round clock stays at the bottom
void HUD_DrawTdmScorePanel( int sfScore, int rebelScore, int killLimit )
{
	const Metrics m = HUD_PanelMetrics();
	const ClockLayout CL = ScoreAnchor( m );
	AmmoInput in;
	memset( &in, 0, sizeof( in ));
	in.hasClip = true;
	EnsureAmmoBaked( LayoutAmmo( m, in ));	// the digits of the ammo row (same size as the clock's)
	const TdmLayout T = LayoutTdm( m, CL, 0 );
	tf_tdm_rules::Rgb sf = { 110, 165, 255 }, reb = { 255, 110, 90 };
	tf_tdm_rules::HudColour( tf_teams::Team::SpecialForce, sf );
	tf_tdm_rules::HudColour( tf_teams::Team::Rebel, reb );
	HUD_DrawPanelBox( T.sf, "tdm", CL.radius );
	HUD_DrawPanelBox( T.rebel, "tdm", CL.radius );
	const bool zombieMatch = gHUD.m_tfMode == (int)tf_game_mode::Mode::Zombie;	// P15ci.1: the two sides are Human (the Special Force slot) and Zombie (the Rebel slot)
	DrawCodeText( T.sfLabel.x, T.sfLabel.y, T.labelScale, zombieMatch ? "HUM" : "SF", sf.r, sf.g, sf.b );
	DrawCodeText( T.rebelLabel.x, T.rebelLabel.y, T.labelScale, zombieMatch ? "ZOM" : "REB", reb.r, reb.g, reb.b );
	DrawNumber( s_aDigit, T.sfField, CL.digitW, sfScore, true, sf.r, sf.g, sf.b );
	DrawNumber( s_aDigit, T.rebelField, CL.digitW, rebelScore, true, reb.r, reb.g, reb.b );
	DrawLimitFrame( CL, killLimit, gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b );
	SetMode( kRenderNormal );
}

// P15cm.5: the hostage counts above the bottom clock: ALIVE (the HUD colour), RESCUED (the Special Force colour), DEAD (grey); never the hostage characteristic (H14)
void HUD_DrawHostageCounts( int alive, int rescued, int dead, int target )
{
	const Metrics m = HUD_PanelMetrics();
	const ClockLayout CL = LayoutClock( m );
	AmmoInput in;
	memset( &in, 0, sizeof( in ));
	in.hasClip = true;
	EnsureAmmoBaked( LayoutAmmo( m, in ));	// the digits of the ammo row (same size as the clock's)
	const HostageLayout H = LayoutHostage( m );
	tf_tdm_rules::Rgb sf = { 110, 165, 255 };
	tf_tdm_rules::HudColour( tf_teams::Team::SpecialForce, sf );
	const int hr = gHUD.m_color.r, hg = gHUD.m_color.g, hb = gHUD.m_color.b;
	const char *words[3] = { "ALIVE", "RESCUED", "DEAD" };
	const int values[3] = { alive, rescued, dead };
	const int cr[3] = { hr, sf.r, 150 }, cg[3] = { hg, sf.g, 150 }, cb[3] = { hb, sf.b, 150 };
	for( int i = 0; i < 3; i++ )
	{
		HUD_DrawPanelBox( H.frame[i], "tdm", CL.radius );
		DrawCodeText( H.label[i].x, H.label[i].y, H.labelScale, words[i], cr[i], cg[i], cb[i] );
		DrawNumber( s_aDigit, H.field[i], CL.digitW, values[i], true, cr[i], cg[i], cb[i], false, 99 );
		if( i > 0 && target > 0 )
		{
			char suffix[16];
			const int shown = i == 2 ? tf_hostage_rules::DeadTarget( alive, rescued, dead ) : target;		// P15cx.10 (H188): RESCUED x / 1, DEAD x / N
			Q_snprintf( suffix, sizeof( suffix ), "/ %d", shown > 99 ? 99 : shown );
			DrawCodeText( H.suffix[i].x, H.suffix[i].y, H.labelScale, suffix, cr[i], cg[i], cb[i] );
		}
	}
	SetMode( kRenderNormal );
}

// P15y: the free-for-all score display at the top centre: YOU (own frags) | the frag limit | TOP (the leader's frags)
void HUD_DrawFfaScorePanel( int ownFrags, int topFrags, int fragLimit, bool localLeads )
{
	const Metrics m = HUD_PanelMetrics();
	const ClockLayout CL = ScoreAnchor( m );
	AmmoInput in;
	memset( &in, 0, sizeof( in ));
	in.hasClip = true;
	EnsureAmmoBaked( LayoutAmmo( m, in ));
	const TdmLayout T = LayoutTdm( m, CL, 0 );
	const int hr = gHUD.m_color.r, hg = gHUD.m_color.g, hb = gHUD.m_color.b;
	HUD_DrawPanelBox( T.sf, "tdm", CL.radius );
	HUD_DrawPanelBox( T.rebel, "tdm", CL.radius );
	DrawCodeText( T.sfLabel.x, T.sfLabel.y, T.labelScale, "YOU", hr, hg, hb );
	DrawCodeText( T.rebelLabel.x, T.rebelLabel.y, T.labelScale, "TOP", hr, hg, hb );
	if( localLeads )
		DrawNumber( s_aDigit, T.sfField, CL.digitW, ownFrags, true, 255, 200, 60 );	// gold while the local player leads
	else
		DrawNumber( s_aDigit, T.sfField, CL.digitW, ownFrags, true, hr, hg, hb );
	DrawNumber( s_aDigit, T.rebelField, CL.digitW, topFrags, true, hr, hg, hb );
	DrawLimitFrame( CL, fragLimit, hr, hg, hb );
	SetMode( kRenderNormal );
}

// P15ch.1: the player marks: a filled square per player under the team frames; the dead one is grey with a red X (both baked from hud_panels::MarkCoverage, white with alpha, tinted)
static BakedGlyph s_markSquare, s_markCross;
static int s_markSide = 0;

static bool MakeAlphaTexture( BakedGlyph &g, const char *name, int w, int h, const byte *rgba )
{
	FreeGlyph( g );
	g.tex = CREATE_TEXTURE( name, w, h, rgba, TF_NEAREST | TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
	if( !g.tex.Initialized( )) return false;
	Q_strncpy( g.name, name, sizeof( g.name ));
	g.w = w;
	g.h = h;
	return true;
}

static void EnsureMarksBaked( int side )
{
	if( side > 256 ) side = 256;
	if( side == s_markSide && Live( s_markSquare ) && Live( s_markCross )) return;
	s_markSide = side;
	for( int shape = 0; shape < 2; shape++ )
	{
		for( int y = 0; y < side; y++ )
			for( int x = 0; x < side; x++ )
			{
				byte *p = s_rgba + ( y * side + x ) * 4;
				p[0] = p[1] = p[2] = 255;
				p[3] = (byte)MarkCoverage( x, y, side, shape ? MarkShape::Cross : MarkShape::Square );
			}
		MakeAlphaTexture( shape ? s_markCross : s_markSquare, shape ? "*tfhud_markx" : "*tfhud_marksq", side, side, s_rgba );
	}
}

static void DrawMarkQuad( BakedGlyph &g, const Rect &r, int cr, int cg, int cb )
{
	if( !Live( g )) return;
	GL_Bind( 0, g.tex );
	SetMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4ub( (byte)Clamp255( cr ), (byte)Clamp255( cg ), (byte)Clamp255( cb ), 255 );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	Vertex( (float)r.x, (float)r.y, 0.0f, 0.0f );
	Vertex( (float)( r.x + r.w ), (float)r.y, 1.0f, 0.0f );
	Vertex( (float)( r.x + r.w ), (float)( r.y + r.h ), 1.0f, 1.0f );
	Vertex( (float)r.x, (float)( r.y + r.h ), 0.0f, 1.0f );
	gEngfuncs.pTriAPI->End();
}

static MarkSize CurrentMarkSize( void )
{
	MarkSize sz;
	gHUD.m_PlayerMarks.Size( sz.sideOfFrame, sz.gapOfSide );
	return sz;
}

void HUD_DrawPlayerMarks( const tf_player_marks::List &list, int vipIndex )
{
	tf_player_marks::Side sf, reb;
	tf_player_marks::Split( list, sf, reb );
	if( sf.n + reb.n == 0 ) return;
	const Metrics m = HUD_PanelMetrics();
	const MarksLayout L = LayoutMarks( m, sf.n, reb.n, CurrentMarkSize());
	EnsureMarksBaked( L.side );
	EnsureAlphaRamp();
	tf_tdm_rules::Rgb csf = { 110, 165, 255 }, creb = { 255, 110, 90 };
	tf_tdm_rules::HudColour( tf_teams::Team::SpecialForce, csf );
	tf_tdm_rules::HudColour( tf_teams::Team::Rebel, creb );
	for( int team = 0; team < 2; team++ )
	{
		const tf_player_marks::Side &s = team ? reb : sf;
		const tf_tdm_rules::Rgb &c = team ? creb : csf;
		for( int k = 0; k < s.n; k++ )
		{
			const Rect &r = team ? L.rebel[k] : L.sf[k];
			if( s.e[k].alive )
			{
				if( s.e[k].index == vipIndex ) DrawMarkQuad( s_markSquare, r, 255, 200, 60 );	// the VIP: gold
				else DrawMarkQuad( s_markSquare, r, c.r, c.g, c.b );
			}
			else
			{
				DrawMarkQuad( s_markSquare, r, 110, 110, 110 );
				DrawMarkQuad( s_markCross, r, 230, 40, 40 );
			}
		}
	}
	SetMode( kRenderNormal );
}

// the rect of the marks as drawn now (empty when the marks are not shown): the neighbours start below it
static Rect MarksBoundsNow( void )
{
	if( !gHUD.m_PlayerMarks.ShownNow()) return Rect{ 0, 0, 0, 0 };
	tf_player_marks::Side sf, reb;
	tf_player_marks::Split( gHUD.m_PlayerMarks.Effective(), sf, reb );
	return LayoutMarks( HUD_PanelMetrics(), sf.n, reb.n, CurrentMarkSize()).bounds;
}

// P15y: the Tab scoreboard starts below the score display in team deathmatch and free-for-all (the display is shown while Live and Ended); P15ch.1: and below the player marks
int HUD_ScoreboardTop( void )
{
	const bool shown = tf_score_panel::PanelFor( gHUD.m_tfMode, gHUD.m_tfRoundPhase, gEngfuncs.GetMaxClients() > 1, gHUD.m_iIntermission != 0 ) != tf_score_panel::Panel::None;
	const Metrics m = HUD_PanelMetrics();
	const Rect marks = MarksBoundsNow();
	if( marks.w <= 0 ) return ScoreboardTop( m, shown );
	MarksLayout L;
	memset( &L, 0, sizeof( L ));
	L.bounds = marks;
	return ScoreboardTopFor( m, MatchHudBounds( m, L ));
}

// P15y: the death notices start at y = 32 as in HL, or below the top-centre score frames when the two would meet (a narrow screen); P15ch.1: the marks count as part of the frames
int HUD_DeathNoticeTop( void )
{
	if( tf_score_panel::PanelFor( gHUD.m_tfMode, gHUD.m_tfRoundPhase, gEngfuncs.GetMaxClients() > 1, gHUD.m_iIntermission != 0 ) == tf_score_panel::Panel::None )
		return 32;
	const Metrics m = HUD_PanelMetrics();
	MarksLayout L;
	memset( &L, 0, sizeof( L ));
	L.bounds = MarksBoundsNow();
	return DeathNoticeTop( m, MatchHudBounds( m, L ));
}

// P15k: the bomb circle: the box of the HP / AMMO panels (same gradient grey, alpha ramp and rounded-row drawing) with a corner radius of half its size
void HUD_DrawBombCircle( const hud_style::Rect &circle )
{
	if( circle.w <= 0 || circle.h <= 0 ) return;
	HUD_DrawPanelBox( circle, "bomb", ( circle.w < circle.h ? circle.w : circle.h ) / 2 );
	SetMode( kRenderNormal );
}

void HUD_DrawAmmoPanel( const WEAPON *pw, int reserve, int r, int g, int b, int a )
{
	if( !pw ) return;
	( void )a;
	const Metrics m = HUD_PanelMetrics();
	AmmoSrc *icon = nullptr;
	const bool hasIcon = AmmoIconSrc( pw, icon );

	AmmoInput in;
	memset( &in, 0, sizeof( in ));
	in.clip = pw->iClip;
	in.reserve = reserve;
	in.maxReserve = pw->iMax1;
	in.hasClip = pw->iClip >= 0;
#ifdef TF_DEV_TESTS
	{ int h = -1, ac = -1, c = in.clip, rs = reserve; TestValues( h, ac, c, rs ); if( in.hasClip ) in.clip = c; reserve = rs; in.reserve = rs; }
#endif
	if( hasIcon )
	{
		in.iconW = icon->g.cropW;
		in.iconH = icon->g.cropH;
		in.iconInkX = icon->g.inkX;
		in.iconInkY = icon->g.inkY;
		in.iconInkW = icon->g.inkW;
		in.iconInkH = icon->g.inkH;
	}
	const AmmoLayout L = LayoutAmmo( m, in );
	EnsureAmmoBaked( L );

	// bake the weapon's icon at the shared scale when it is missing or has another size
	bool iconDrawn = false;
	if( L.icon.w > 0 && hasIcon )
	{
		BakedGlyph &t = s_ammoTex[pw->iId];
		if( !Live( t ) || t.w != L.icon.w || t.h != L.icon.h )
		{
			FreeGlyph( t );
			char tn[24];
			Q_snprintf( tn, sizeof( tn ), "*tfhud_ammo%d", pw->iId );
			char path[128];
			Q_snprintf( path, sizeof( path ), "sprites/%s.spr", pw->szAmmoSprite );
			if( L.icon.w <= 256 && L.icon.h <= 256 && LoadRgb( path ) && hud_bake::ResampleSmooth( s_rgb, s_rgbW, icon->crop, s_rgba, L.icon.w, L.icon.h ))
				MakeTexture( t, tn, L.icon.w, L.icon.h, s_rgba );
		}
		iconDrawn = Live( t );
	}

	static char s_lastName[MAX_WEAPON_NAME];
	static int s_lastIW = -1, s_lastIH = -1;
	if( Q_strcmp( s_lastName, pw->szName ) || s_lastIW != L.icon.w || s_lastIH != L.icon.h )
	{
		Q_strncpy( s_lastName, pw->szName, sizeof( s_lastName ));
		s_lastIW = L.icon.w;
		s_lastIH = L.icon.h;
		char ic[24];
		if( iconDrawn ) Q_snprintf( ic, sizeof( ic ), "%dx%d", L.icon.w, L.icon.h );
		else Q_strncpy( ic, "none", sizeof( ic ));
		gEngfuncs.Con_DPrintf( "TFHUD ammo panel %s icon=%s digits %dx%d\n", pw->szName, ic, L.digitW, L.digitH );
	}

#ifdef TF_DEV_TESTS
	{
		const hud_panels::FireModeLayout fm = LayoutFireMode( m, L, HUD_FireModeFor( pw->iId ));
		const int key[9] = { m.screenW, m.screenH, pw->iId, L.clipCells, L.reserveCells, in.hasClip ? 1 : 0, L.icon.w, L.icon.h, fm.bullets };
		const Rect rs[7] = { L.box, L.icon, L.clip, L.slash, L.reserve, fm.strip, fm.cell[0] };
		JitterGuard( 1, key, 9, rs, 7 );
	}
#endif
	HUD_DrawPanelBox( L.box, "ammo", L.radius );

	if( AmmoIsEmpty( in.hasClip, in.clip, reserve ))
	{
		r = 250;
		g = 0;
		b = 0;
	}
	if( iconDrawn )
		DrawGlyph( s_ammoTex[pw->iId], L.icon.x, L.icon.y, r, g, b );
	if( in.hasClip )
	{
		DrawNumber( s_aDigit, L.clip, L.digitW, in.clip, true, r, g, b, true );
		DrawGlyph( s_slash, L.slash.x, L.slash.y, r, g, b );	// r,g,b are already scaled by the fade alpha
	}
	if( tf_survivor_rules::UnlimitedReserve( gEngfuncs.PhysInfo_ValueForKey( tf_survivor_rules::kUnlimitedPhysKey )))	// P15cr.4: a survivor's reserve is unlimited: the infinity mark instead of the number
	{
		const int sc = L.digitH / kGlyphH > 0 ? L.digitH / kGlyphH : 1;
		DrawCodeText( L.reserve.x, L.reserve.y + ( L.digitH - kGlyphH * sc ) / 2, sc, "~", r, g, b );
	}
	else
		DrawNumber( s_aDigit, L.reserve, L.digitW, reserve, false, r, g, b );
	HUD_DrawFireModeIndicator( pw, L, r, g, b );	// P12o: after the numbers, same colour (red when empty)
	SetMode( kRenderNormal );
	s_exitMode[1] = s_mode;
}

// the render mode each panel draw left behind (-1 = not drawn yet): must be kRenderNormal, the state every other HUD element starts from
bool HUD_PanelExitModes( int &health, int &ammo )
{
	health = s_exitMode[0];
	ammo = s_exitMode[1];
	return health >= 0 || ammo >= 0;
}

#ifdef TF_DEV_TESTS
// P15ca.19: test-build hooks of tf_hud_texture_selftest
static void ForEachGlyph( void (*fn)( BakedGlyph &, void * ), void *arg )
{
	for( int i = 0; i < 10; i++ ) { fn( s_hDigit[i], arg ); fn( s_aDigit[i], arg ); }
	fn( s_slash, arg ); fn( s_cross, arg ); fn( s_suit, arg ); fn( s_white, arg ); fn( s_bullet, arg ); fn( s_colon, arg ); fn( s_clockIcon, arg );
	for( int i = 0; i < MAX_WEAPONS; i++ ) fn( s_ammoTex[i], arg );
}
// The redraw path: the eager glyphs (digits, slash, cross, vest, ramp) are rebuilt by the Ensure calls. The lazy ones (the fire-mode bullet,
// the clock colon and icon, the ammo icons) are rebuilt by their own draw function, whose first step is Live(): it nulls a handle whose slot
// another texture took (nothing is freed). A session that has drawn the round clock holds them, so the hook runs that same first step.
void TF_HudPanels_TestEnsure( void )
{
	HUD_PanelEnsureBaked();
	EnsureAlphaRamp();
	ForEachGlyph( []( BakedGlyph &g, void * ) { Live( g ); }, nullptr );
}
// what a map change does: the engine frees the texture, the HUD keeps its handle
void TF_HudPanels_TestEngineFree( int *slots, int maxSlots, int *count )
{
	struct A { int *slots, max, *count; } a = { slots, maxSlots, count };
	ForEachGlyph( []( BakedGlyph &g, void *p ) {
		A &a = *(A *)p;
		if( !g.tex.Initialized( )) return;
		if( *a.count < a.max ) a.slots[( *a.count )++] = (int)g.tex.ToInt();
		TextureHandle copy = g.tex;
		FREE_TEXTURE( copy );
	}, &a );
}
// the glyph handles that are set but whose slot carries another name; *live counts the valid ones
int TF_HudPanels_TestAudit( int *live )
{
	struct A { int bad, live; } a = { 0, 0 };
	ForEachGlyph( []( BakedGlyph &g, void *p ) {
		A &a = *(A *)p;
		if( !g.tex.Initialized( )) return;
		if( !strcmp( tf_tex::SlotName( g.tex ), g.name )) a.live++; else a.bad++;
	}, &a );
	if( live ) *live = a.live;
	return a.bad;
}
#endif
