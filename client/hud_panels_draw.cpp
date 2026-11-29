/*
hud_panels_draw.cpp - draws the HUD corner panels (Tactical Force P12f, P12j)
Box: gradient rows as TriAPI quads in real screen pixels. Digits, slash, health cross and ammo icons: decoded from the
HUD .spr files, area-resampled on the CPU to their exact pixel size (hud_glyph_bake), uploaded as nearest-filtered textures and
drawn 1:1 with TriAPI quads (additive, tinted), so every screen pixel samples exactly one texel.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "hud_panels.h"
#include "hud_glyph_bake.h"
#include "weapons/tf_weapon_registry.h"
#include <string.h>

using namespace hud_panels;
using hud_style::Rect;

namespace
{
struct BakedGlyph { TextureHandle tex; int w = 0, h = 0; };

// where a glyph comes from: the .spr file, the rect resampled (src) and the measured crop / ink
struct SrcRec { char path[128]; Rect src; GlyphSrc g; bool ok; };

SrcRec s_digitSrc[10], s_crossSrc;
int s_digitCellW = 12, s_digitCellH = 16, s_digitInkY = 0, s_digitInkH = 0;
bool s_digitsOk = false, s_digitsFrom320 = false;

BakedGlyph s_digit[10], s_slash, s_cross, s_suit, s_white;
struct BakeKey { int R, dw, dh, sw, sh, cw, ch, uw, uh; };
BakeKey s_key = { -1, 0, 0, 0, 0, 0, 0, 0, 0 };
bool s_baked = false;

struct AmmoSrc { bool measured, ok; char sprite[64]; wrect_t rc; GlyphSrc g; Rect crop; };
AmmoSrc s_ammoSrc[MAX_WEAPONS];
BakedGlyph s_ammoTex[MAX_WEAPONS];

// one decoded sprite at a time (the digits share a file)
byte s_rgb[256 * 256 * 3];
char s_rgbPath[128];
int s_rgbW = 0, s_rgbH = 0;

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

void FreeGlyph( BakedGlyph &g )
{
	if( g.tex.Initialized( )) FREE_TEXTURE( g.tex );
	g.tex = TextureHandle::Null();
	g.w = g.h = 0;
}

bool MakeTexture( BakedGlyph &g, const char *name, int w, int h, const byte *rgba )
{
	FreeGlyph( g );
	g.tex = CREATE_TEXTURE( name, w, h, rgba, TF_NEAREST | TF_NOMIPMAP | TF_CLAMP );
	if( !g.tex.Initialized( )) return false;
	g.w = w;
	g.h = h;
	return true;
}

bool BakeFromRec( const SrcRec &rec, int dw, int dh, BakedGlyph &out, const char *name )
{
	static byte rgba[256 * 256 * 4];
	FreeGlyph( out );
	if( !rec.ok || dw <= 0 || dh <= 0 || !LoadRgb( rec.path )) return false;
	if( !hud_bake::AreaResample( s_rgb, s_rgbW, rec.src, rgba, dw, dh )) return false;
	return MakeTexture( out, name, dw, dh, rgba );
}

// the source record of a glyph: file, rect, crop and ink from the decoded pixels
bool MeasureRec( SrcRec &rec, const client_sprite_t *p, bool wholeRect )
{
	rec.ok = false;
	memset( &rec.g, 0, sizeof( rec.g ));
	if( !p ) return false;
	Q_snprintf( rec.path, sizeof( rec.path ), "sprites/%s.spr", p->szSprite );
	if( !LoadRgb( rec.path )) return false;
	const Rect r = { p->rc.left, p->rc.top, p->rc.right - p->rc.left, p->rc.bottom - p->rc.top };
	Rect crop;
	rec.g = hud_bake::MeasureGlyph( s_rgb, s_rgbW, s_rgbH, r, crop );
	if( rec.g.cropW <= 0 ) return false;
	rec.src = wholeRect ? r : crop;
	rec.ok = true;
	return true;
}

void Vertex( float x, float y, float u, float v )
{
	gEngfuncs.pTriAPI->TexCoord2f( u, v );
	gEngfuncs.pTriAPI->Vertex3f( x, y, 0.0f );
}

int Clamp255( int v ) { return v < 0 ? 0 : ( v > 255 ? 255 : v ); }

// one textured quad of exactly the texture size at integer real pixels; additive, tinted
void DrawGlyph( const BakedGlyph &g, int x, int y, int r, int gr, int b )
{
	if( !g.tex.Initialized( ) || g.w <= 0 ) return;
	GL_Bind( 0, g.tex );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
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
	for( int i = 0; i < 10; i++ ) FreeGlyph( s_digit[i] );
	FreeGlyph( s_slash );
	FreeGlyph( s_cross );
	FreeGlyph( s_suit );
	for( int i = 0; i < MAX_WEAPONS; i++ )
	{
		FreeGlyph( s_ammoTex[i] );
		s_ammoSrc[i].measured = false;
	}
	s_baked = false;
	s_key.R = -1;
}

int RealParm( int parm, int fallback )
{
	const int v = RENDER_GET_PARM( parm, 0 );
	return v > 0 ? v : fallback;
}
}

void HUD_PanelsVidInit( void )
{
	FreeAllGlyphs();
	// the box alpha comes from this ramp texture (texel i has alpha i): the engine TriAPI ignores the vertex alpha of Color4ub
	static byte ramp[256 * 4];
	for( int i = 0; i < 256; i++ ) { ramp[i * 4] = ramp[i * 4 + 1] = ramp[i * 4 + 2] = 255; ramp[i * 4 + 3] = (byte)i; }
	FreeGlyph( s_white );
	s_white.tex = CREATE_TEXTURE( "*tfhud_alpharamp", 256, 1, ramp, TF_NOMIPMAP | TF_NEAREST | TF_CLAMP | TF_HAS_ALPHA );
	s_white.w = 256;
	s_white.h = 1;
	s_rgbPath[0] = 0;

	// digits: the small 320 set, else the 640 set, else none
	s_digitsOk = false;
	s_digitsFrom320 = false;
	const int resOrder[2] = { kSmallDigitRes, 640 };
	for( int ri = 0; ri < 2 && !s_digitsOk; ri++ )
	{
		bool all = true;
		int minY = 1 << 20, maxY = -1;
		for( int n = 0; n < 10 && all; n++ )
		{
			char name[16];
			Q_snprintf( name, sizeof( name ), "number_%d", n );
			const client_sprite_t *p = gHUD.FindListSprite( name, resOrder[ri] );
			if( !MeasureRec( s_digitSrc[n], p, true ))
			{
				// a digit with no visible pixels is a broken file: this set is not usable
				all = false;
				break;
			}
			// the union of the ink rows over the whole cell
			const Rect r = s_digitSrc[n].src;
			const Rect ink = hud_bake::InkBox( s_rgb, s_rgbW, s_rgbH, r, kInkThreshold );
			if( ink.w > 0 )
			{
				if( ink.y - r.y < minY ) minY = ink.y - r.y;
				if( ink.y - r.y + ink.h > maxY ) maxY = ink.y - r.y + ink.h;
			}
			if( n == 0 )
			{
				s_digitCellW = r.w;
				s_digitCellH = r.h;
			}
		}
		if( all )
		{
			s_digitsOk = true;
			s_digitsFrom320 = resOrder[ri] == kSmallDigitRes;
			s_digitInkY = maxY > minY ? minY : 0;
			s_digitInkH = maxY > minY ? maxY - minY : 0;
		}
		else
			gEngfuncs.Con_Printf( "TFHUD small digits: res %d missing or unreadable\n", resOrder[ri] );
	}
	if( !s_digitsOk )
	{
		s_digitCellW = 12;
		s_digitCellH = 16;
		s_digitInkY = s_digitInkH = 0;
		gEngfuncs.Con_Printf( "TFHUD panels: no digits\n" );
	}

	// the health icons: the 640 art (more detail), else the 320 art, else none
	const int iconRes[2] = { 640, kSmallDigitRes };
	SrcRec *recs[1] = { &s_crossSrc };
	const char *names[1] = { "cross" };
	for( int i = 0; i < 1; i++ )
	{
		recs[i]->ok = false;
		for( int ri = 0; ri < 2 && !recs[i]->ok; ri++ )
			MeasureRec( *recs[i], gHUD.FindListSprite( names[i], iconRes[ri] ), false );
		if( recs[i]->ok )
			gEngfuncs.Con_DPrintf( "TFHUD live glyph %s src %s rect %d %d %d %d crop %dx%d ink %dx%d\n", names[i], recs[i]->path, recs[i]->src.x, recs[i]->src.y, recs[i]->src.w, recs[i]->src.h,
				recs[i]->g.cropW, recs[i]->g.cropH, recs[i]->g.inkW, recs[i]->g.inkH );
		else
			gEngfuncs.Con_Printf( "TFHUD panels: health icon %s missing (no icon)\n", names[i] );
	}
	gEngfuncs.Con_DPrintf( "TFHUD digits %dx%d ink rows %d+%d from res %d\n", s_digitCellW, s_digitCellH, s_digitInkY, s_digitInkH, s_digitsFrom320 ? kSmallDigitRes : 640 );
}

bool HUD_SmallDigitsLoaded( void ) { return s_digitsOk && s_digitsFrom320; }

Metrics HUD_PanelMetrics( void )
{
	Metrics m;
	memset( &m, 0, sizeof( m ));
	m.screenW = RealParm( PARM_SCREEN_WIDTH, ScreenWidth );
	m.screenH = RealParm( PARM_SCREEN_HEIGHT, ScreenHeight );
	m.hudScale = ScreenHeight > 0 ? (float)m.screenH / (float)ScreenHeight : 1.0f;
	m.digitW = s_digitCellW;
	m.digitH = s_digitCellH;
	m.digitInkY = s_digitInkY;
	m.digitInkH = s_digitInkH;
	if( s_crossSrc.ok ) m.cross = s_crossSrc.g;
	m.suit = GlyphSrc{ 1, 1, 0, 0, 0, 0 };	// the vest is drawn in code (always available): a non-zero crop only switches it on
	return m;
}

// bake the digits, slash, cross and suit for this scale when it is not the baked one (first use, resolution change)
static void EnsureBaked( const Scaled &s, const Metrics &m )
{
	const BakeKey key = { s.R, s.digitW, s.digitH, s.slashW, s.slashH, s.cross.texW * 4096 + s.cross.texH, 0, s.suit.texW * 4096 + s.suit.texH, m.screenW * 8192 + m.screenH };
	if( s_baked && !memcmp( &key, &s_key, sizeof( key ))) return;
	s_key = key;
	s_baked = true;

	char name[24];
	int ok = 0;
	if( s_digitsOk )
		for( int n = 0; n < 10; n++ )
		{
			Q_snprintf( name, sizeof( name ), "*tfhud_d%d", n );
			ok += BakeFromRec( s_digitSrc[n], s.digitW, s.digitH, s_digit[n], name ) ? 1 : 0;
		}
	static byte slash[256 * 256 * 4];
	if( s.slashW <= 256 && s.slashH <= 256 )
	{
		hud_bake::BakeSlash( slash, s.slashW, s.slashH );
		MakeTexture( s_slash, "*tfhud_slash", s.slashW, s.slashH, slash );
	}
	const bool crossOk = s.cross.texW > 0 && BakeFromRec( s_crossSrc, s.cross.texW, s.cross.texH, s_cross, "*tfhud_cross" );
	bool suitOk = false;
	if( s.suit.texW > 0 )
	{
		static byte vest[256 * 256 * 4];
		if( s.suit.texW <= 256 && s.suit.texH <= 256 )
		{
			hud_bake::BakeVest( vest, s.suit.texW, s.suit.texH );
			suitOk = MakeTexture( s_suit, "*tfhud_vest", s.suit.texW, s.suit.texH, vest );
		}
	}
	if( !crossOk ) FreeGlyph( s_cross );
	if( !suitOk ) FreeGlyph( s_suit );
	// the weapon icons follow the scale: forget them, they are baked again on first use
	for( int i = 0; i < MAX_WEAPONS; i++ ) FreeGlyph( s_ammoTex[i] );

	char cross[16] = "none", suit[16] = "none";
	if( crossOk ) Q_snprintf( cross, sizeof( cross ), "%dx%d", s.cross.texW, s.cross.texH );
	if( suitOk ) Q_snprintf( suit, sizeof( suit ), "%dx%d", s.suit.texW, s.suit.texH );
	gEngfuncs.Con_DPrintf( "TFHUD scale R=%d hud=%.2f digits %dx%d (%d baked) slash %dx%d cross %s vest %s caps %dx%d screen %dx%d\n", s.R, s.hudScale, s.digitW, s.digitH, ok, s.slashW, s.slashH, cross, suit, s.capW, s.capH, m.screenW, m.screenH );
}

void HUD_PanelEnsureBaked( void )
{
	const Metrics m = HUD_PanelMetrics();
	EnsureBaked( PanelScale( m ), m );
}

bool HUD_PanelTexInfo( int which, int &w, int &h, int &engineW, int &engineH )
{
	const BakedGlyph *g = nullptr;
	if( which >= 0 && which < 10 ) g = &s_digit[which];
	else if( which == 10 ) g = &s_slash;
	else if( which == 11 ) g = &s_cross;
	else if( which == 12 ) g = &s_suit;
	w = h = engineW = engineH = 0;
	if( !g || !g->tex.Initialized( )) return false;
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

	static Rect s_last[2] = { { -1, 0, 0, 0 }, { -1, 0, 0, 0 } };
	Rect &last = s_last[name[0] == 'a' ? 1 : 0];
	if( last.x != box.x || last.y != box.y || last.w != box.w || last.h != box.h )
	{
		last = box;
		gEngfuncs.Con_DPrintf( "TFHUD box %s x=%d y=%d w=%d h=%d radius=%d screen=%dx%d\n", name, box.x, box.y, box.w, box.h, radius, RealParm( PARM_SCREEN_WIDTH, ScreenWidth ), RealParm( PARM_SCREEN_HEIGHT, ScreenHeight ));
	}

	GL_Bind( 0, s_white.tex );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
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
// screen size, R or the slot (weapon, digit cells, icon size) changes. Counted and logged as "TFHUD JITTER".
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
				gEngfuncs.Con_Printf( "TFHUD JITTER panel %d rect %d moved (%d,%d %dx%d -> %d,%d %dx%d) with an unchanged screen, R and slot\n", panel, i,
					lastRects[panel][i].x, lastRects[panel][i].y, lastRects[panel][i].w, lastRects[panel][i].h, rects[i].x, rects[i].y, rects[i].w, rects[i].h );
			}
	memcpy( lastKey[panel], key, nkey * sizeof( int ));
	memcpy( lastRects[panel], rects, n * sizeof( Rect ));
	valid[panel] = true;
}
#endif

// the digits of DisplayValue( value ); a value of 0 draws a single "0"
static void DrawNumber( const hud_style::Rect &field, int dw, int value, bool rightAlign, int r, int g, int b )
{
	if( field.w <= 0 || field.h <= 0 ) return;
	const int v = DisplayValue( value );
	const int n = Digits( v );
	int div = n == 3 ? 100 : ( n == 2 ? 10 : 1 );
	for( int i = 0; i < n; i++, div /= 10 )
		DrawGlyph( s_digit[( v / div ) % 10], DigitX( field, dw, v, i, rightAlign ), field.y, r, g, b );
}

void HUD_DrawHealthPanel( int health, int hpR, int hpG, int hpB )
{
	const Metrics m = HUD_PanelMetrics();
	const HealthLayout L = LayoutHealth( m );
	EnsureBaked( L.s, m );

#ifdef TF_DEV_TESTS
	{
		const int key[3] = { m.screenW, m.screenH, L.s.R };
		const Rect rs[5] = { L.box, L.acIcon, L.hpIcon, L.ac.field1, L.hp.field1 };
		JitterGuard( 0, key, 3, rs, 5 );
	}
#endif
	HUD_DrawPanelBox( L.box, "health", L.s.radius );

	// AC row keeps P12f's colour (placeholder 0, not wired to armour); HP row is red at low health, cross and number together
	int ar = gHUD.m_color.r, ag = gHUD.m_color.g, ab = gHUD.m_color.b;
	ScaleColors( ar, ag, ab, MIN_ALPHA );
	DrawGlyph( s_suit, L.acIcon.x, L.acIcon.y, ar, ag, ab );
	DrawNumber( L.ac.field1, L.s.digitW, kArmorPlaceholder, false, ar, ag, ab );
	DrawGlyph( s_cross, L.hpIcon.x, L.hpIcon.y, hpR, hpG, hpB );
	DrawNumber( L.hp.field1, L.s.digitW, health, false, hpR, hpG, hpB );
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
}

static void DrawGlyphText( int x, int y, const char *s, int scale, int r, int g, int b, int a )
{
	if( !s ) return;
	for( ; *s; s++ )
	{
		const Glyph *gl = FindGlyph( *s );
		if( !gl ) gl = FindGlyph( ' ' );
		for( int row = 0; row < kGlyphH; row++ )
		{
			Run runs[5];
			const int n = RowRuns( gl->rows[row], gl->width, runs, 5 );
			for( int i = 0; i < n; i++ )
				gEngfuncs.pfnFillRGBABlend( x + runs[i].x * scale, y + row * scale, runs[i].w * scale, scale, r, g, b, a );
		}
		x += ( gl->width + 1 ) * scale;
	}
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

void HUD_DrawAmmoPanel( const WEAPON *pw, int reserve, int r, int g, int b, int a )
{
	if( !pw ) return;
	const Metrics m = HUD_PanelMetrics();
	const int k = LabelScale( m.digitH );

	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( pw->szName );
	const char *name = ( e && IsCovered( e->hudName )) ? e->hudName : nullptr;
	const bool haveSil = pw->hInactive && pw->hInactive != gHUD.m_hHudError;
	AmmoSrc *icon = nullptr;
	const bool hasIcon = AmmoIconSrc( pw, icon );

	AmmoInput in;
	memset( &in, 0, sizeof( in ));
	in.clip = pw->iClip;
	in.reserve = reserve;
	in.maxReserve = pw->iMax1;
	in.hasClip = pw->iClip >= 0;
	in.nameW = name ? TextWidth( name, k ) : 0;
	in.silW = haveSil ? pw->rcInactive.right - pw->rcInactive.left : 0;
	in.silH = haveSil ? pw->rcInactive.bottom - pw->rcInactive.top : 0;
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
	EnsureBaked( L.s, m );

	// bake the weapon's icon at the shared scale when it is missing or has another size
	bool iconDrawn = false;
	if( L.icon.w > 0 && hasIcon )
	{
		BakedGlyph &t = s_ammoTex[pw->iId];
		if( !t.tex.Initialized( ) || t.w != L.icon.w || t.h != L.icon.h )
		{
			SrcRec rec;
			memset( &rec, 0, sizeof( rec ));
			Q_snprintf( rec.path, sizeof( rec.path ), "sprites/%s.spr", pw->szAmmoSprite );
			rec.src = icon->crop;
			rec.g = icon->g;
			rec.ok = true;
			char tn[24];
			Q_snprintf( tn, sizeof( tn ), "*tfhud_ammo%d", pw->iId );
			BakeFromRec( rec, L.icon.w, L.icon.h, t, tn );
		}
		iconDrawn = t.tex.Initialized();
	}

	static char s_lastName[MAX_WEAPON_NAME];
	static int s_lastW = -1, s_lastH = -1, s_lastIW = -1, s_lastIH = -1, s_lastR = -1;
	if( Q_strcmp( s_lastName, pw->szName ) || s_lastW != in.silW || s_lastH != in.silH || s_lastIW != L.icon.w || s_lastIH != L.icon.h || s_lastR != L.s.R )
	{
		Q_strncpy( s_lastName, pw->szName, sizeof( s_lastName ));
		s_lastW = in.silW;
		s_lastH = in.silH;
		s_lastIW = L.icon.w;
		s_lastIH = L.icon.h;
		s_lastR = L.s.R;
		char ic[24];
		if( iconDrawn ) Q_snprintf( ic, sizeof( ic ), "%dx%d", L.icon.w, L.icon.h );
		else Q_strncpy( ic, "none", sizeof( ic ));
		if( in.silW > 0 )
			gEngfuncs.Con_DPrintf( "TFHUD ammo panel %s name=%s silhouette=%dx%d icon=%s\n", pw->szName, name ? name : "-", in.silW, in.silH, ic );
		else
			gEngfuncs.Con_DPrintf( "TFHUD ammo panel %s name=%s silhouette=none icon=%s\n", pw->szName, name ? name : "-", ic );
	}

#ifdef TF_DEV_TESTS
	{
		const int key[9] = { m.screenW, m.screenH, L.s.R, pw->iId, L.clipCells, L.reserveCells, in.hasClip ? 1 : 0, L.icon.w, L.icon.h };
		const Rect rs[5] = { L.box, L.icon, L.ammo.field1, L.ammo.slash, L.ammo.field2 };
		JitterGuard( 1, key, 9, rs, 5 );
	}
#endif
	HUD_DrawPanelBox( L.box, "ammo", L.s.radius );

	const int lr = gHUD.m_color.r, lg = gHUD.m_color.g, lb = gHUD.m_color.b;
	if( L.name.w > 0 )
		DrawGlyphText( L.name.x, L.name.y, name, k, lr, lg, lb, kLabelAlpha );
	if( L.silhouette.w > 0 )
	{
		int sr = lr, sg = lg, sb = lb;
		ScaleColors( sr, sg, sb, kSilhouetteAlpha );
		SPR_Set( pw->hInactive, sr, sg, sb );
		SPR_DrawAdditive( 0, L.silhouette.x, L.silhouette.y, &pw->rcInactive );
	}

	if( AmmoIsEmpty( in.hasClip, in.clip, reserve ))
	{
		r = 250;
		g = 0;
		b = 0;
		a = 255;
	}
	if( iconDrawn )
		DrawGlyph( s_ammoTex[pw->iId], L.icon.x, L.icon.y, r, g, b );
	if( in.hasClip )
	{
		DrawNumber( L.ammo.field1, L.s.digitW, in.clip, true, r, g, b );
		DrawGlyph( s_slash, L.ammo.slash.x, L.ammo.slash.y, r, g, b );	// r,g,b are already scaled by the fade alpha
	}
	DrawNumber( L.ammo.field2, L.s.digitW, reserve, false, r, g, b );
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
}
