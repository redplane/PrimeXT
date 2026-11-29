/*
hud_panels_draw.cpp - draws the HUD corner panels (Tactical Force P12f)
Box: normal alpha blending (pfnFillRGBABlend). Digits: HL's small 320-resolution number sprites.
Labels and weapon name: the 5x7 code font of hud_panels.cpp, one fill per horizontal pixel run.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "hud_panels.h"
#include "weapons/tf_weapon_registry.h"

using namespace hud_panels;

static SpriteHandle s_hDigit[10];
static wrect_t s_rcDigit[10];
static bool s_smallLoaded = false;

void HUD_PanelsVidInit( void )
{
	bool ok = true;
	SpriteHandle h[10];
	wrect_t rc[10];
	char name[16], path[128];

	for( int n = 0; n < 10 && ok; n++ )
	{
		Q_snprintf( name, sizeof( name ), "number_%d", n );
		const client_sprite_t *p = gHUD.FindListSprite( name, kSmallDigitRes );
		if( !p )
		{
			gEngfuncs.Con_Printf( "TFHUD small digits: res %d %s missing, using res %d\n", kSmallDigitRes, name, gHUD.m_iRes );
			ok = false;
			break;
		}
		Q_snprintf( path, sizeof( path ), "sprites/%s.spr", p->szSprite );
		h[n] = SPR_Load( path );
		rc[n] = p->rc;
		if( !h[n] ) ok = false;
	}

	s_smallLoaded = ok;
	for( int n = 0; n < 10; n++ )
	{
		if( ok )
		{
			s_hDigit[n] = h[n];
			s_rcDigit[n] = rc[n];
		}
		else
		{
			s_hDigit[n] = gHUD.GetSprite( gHUD.m_HUD_number_0 + n );
			s_rcDigit[n] = gHUD.GetSpriteRect( gHUD.m_HUD_number_0 + n );
		}
	}

	if( ok )
	{
		const int sw = s_rcDigit[0].right - s_rcDigit[0].left, sh = s_rcDigit[0].bottom - s_rcDigit[0].top;
		const wrect_t &big = gHUD.GetSpriteRect( gHUD.m_HUD_number_0 );
		gEngfuncs.Con_DPrintf( "TFHUD small digits %dx%d (P12a digits %dx%d)\n", sw, sh, big.right - big.left, big.bottom - big.top );
	}
}

bool HUD_SmallDigitsLoaded( void ) { return s_smallLoaded; }

Metrics HUD_PanelMetrics( void )
{
	Metrics m;
	m.screenW = ScreenWidth;
	m.screenH = ScreenHeight;
	m.digitW = s_rcDigit[0].right - s_rcDigit[0].left;
	m.digitH = s_rcDigit[0].bottom - s_rcDigit[0].top;
	if( m.digitW <= 0 || m.digitH <= 0 )
	{
		m.digitW = 12;
		m.digitH = 16;
	}
	return m;
}

void HUD_DrawPanelBox( const hud_style::Rect &box, const char *name )
{
	using namespace hud_style;
	if( box.w <= 0 || box.h <= 0 ) return;
	const int radius = CornerRadius( box, ScreenHeight );

	static Rect s_last[2] = { { -1, 0, 0, 0 }, { -1, 0, 0, 0 } };
	Rect &last = s_last[name[0] == 'a' ? 1 : 0];
	if( last.x != box.x || last.y != box.y || last.w != box.w || last.h != box.h )
	{
		last = box;
		gEngfuncs.Con_DPrintf( "TFHUD box %s x=%d y=%d w=%d h=%d radius=%d screen=%dx%d\n", name, box.x, box.y, box.w, box.h, radius, ScreenWidth, ScreenHeight );
	}

	for( int r = 0; r < box.h; r++ )
	{
		const int grey = RowGrey( r, box.h );
		const RowSpan span = Row( r, box.h, radius, kBoxAlpha );
		const int e = span.edgeAlpha ? 1 : 0;
		const int x = box.x + span.inset + e;
		const int w = box.w - 2 * ( span.inset + e );
		if( w > 0 )
			gEngfuncs.pfnFillRGBABlend( x, box.y + r, w, 1, grey, grey, grey, kBoxAlpha );
		if( e )
		{
			gEngfuncs.pfnFillRGBABlend( box.x + span.inset, box.y + r, 1, 1, grey, grey, grey, span.edgeAlpha );
			gEngfuncs.pfnFillRGBABlend( box.x + box.w - 1 - span.inset, box.y + r, 1, 1, grey, grey, grey, span.edgeAlpha );
		}
	}
}

// the digits of DisplayValue( value ); a value of 0 draws a single "0"
static void DrawSmallNumber( const hud_style::Rect &field, int value, bool rightAlign, int r, int g, int b )
{
	if( field.w <= 0 || field.h <= 0 ) return;
	const int v = DisplayValue( value );
	const int n = Digits( v );
	const int dw = s_rcDigit[0].right - s_rcDigit[0].left;
	int div = n == 3 ? 100 : ( n == 2 ? 10 : 1 );
	for( int i = 0; i < n; i++, div /= 10 )
	{
		const int d = ( v / div ) % 10;
		SPR_Set( s_hDigit[d], r, g, b );
		SPR_DrawAdditive( 0, DigitX( field, dw, v, i, rightAlign ), field.y, &s_rcDigit[d] );
	}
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

// the slash is additive, like the digits, so it takes the same colour (including red); anti-aliased by scaling the colour with the pixel coverage
static void DrawSlash( const hud_style::Rect &slash, int scale, int r, int g, int b, int a )
{
	if( slash.w <= 0 || slash.h <= 0 ) return;
	for( int py = 0; py < slash.h; py++ )
		for( int px = 0; px < slash.w; px++ )
		{
			const int c = SlashCoverage( px, py, scale );
			if( c > 0 )
				FillRGBA( slash.x + px, slash.y + py, 1, 1, r * c / 255, g * c / 255, b * c / 255, a );
		}
}

void HUD_DrawHealthPanel( int health, int hpR, int hpG, int hpB )
{
	const Metrics m = HUD_PanelMetrics();
	const HealthLayout L = LayoutHealth( m );
	const int k = LabelScale( m.digitH );

	HUD_DrawPanelBox( L.box, "health" );

	const int lr = gHUD.m_color.r, lg = gHUD.m_color.g, lb = gHUD.m_color.b;
	DrawGlyphText( L.ac.label.x, L.ac.label.y, "AC", k, lr, lg, lb, kLabelAlpha );
	DrawGlyphText( L.hp.label.x, L.hp.label.y, "HP", k, lr, lg, lb, kLabelAlpha );

	int ar = lr, ag = lg, ab = lb;
	ScaleColors( ar, ag, ab, MIN_ALPHA );
	DrawSmallNumber( L.ac.field1, kArmorPlaceholder, true, ar, ag, ab );
	DrawSmallNumber( L.hp.field1, health, true, hpR, hpG, hpB );
}

// P12h: the held weapon's ammo icon (WEAPON::hAmmo) and its rect size; false when it has none or the file is missing
static bool AmmoIcon( const WEAPON *pw, int &w, int &h )
{
	w = h = 0;
	if( !pw->hAmmo || pw->hAmmo == gHUD.m_hHudError ) return false;
	const int iw = pw->rcAmmo.right - pw->rcAmmo.left, ih = pw->rcAmmo.bottom - pw->rcAmmo.top;
	if( iw <= 0 || ih <= 0 ) return false;
	w = iw;
	h = ih;
	return true;
}

void HUD_DrawAmmoPanel( const WEAPON *pw, int reserve, int r, int g, int b, int a )
{
	if( !pw ) return;
	const Metrics m = HUD_PanelMetrics();
	const int k = LabelScale( m.digitH );

	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( pw->szName );
	const char *name = ( e && IsCovered( e->hudName )) ? e->hudName : nullptr;
	const bool haveSil = pw->hInactive && pw->hInactive != gHUD.m_hHudError;
	int iconW, iconH;
	AmmoIcon( pw, iconW, iconH );

	AmmoInput in;
	in.clip = pw->iClip;
	in.reserve = reserve;
	in.maxReserve = pw->iMax1;
	in.hasClip = pw->iClip >= 0;
	in.nameW = name ? TextWidth( name, k ) : 0;
	in.silW = haveSil ? pw->rcInactive.right - pw->rcInactive.left : 0;
	in.silH = haveSil ? pw->rcInactive.bottom - pw->rcInactive.top : 0;
	in.iconW = iconW;
	in.iconH = iconH;
	const AmmoLayout L = LayoutAmmo( m, in );

	static char s_lastName[MAX_WEAPON_NAME];
	static int s_lastW = -1, s_lastH = -1, s_lastIW = -1, s_lastIH = -1;
	if( Q_strcmp( s_lastName, pw->szName ) || s_lastW != in.silW || s_lastH != in.silH || s_lastIW != iconW || s_lastIH != iconH )
	{
		Q_strncpy( s_lastName, pw->szName, sizeof( s_lastName ));
		s_lastW = in.silW;
		s_lastH = in.silH;
		s_lastIW = iconW;
		s_lastIH = iconH;
		char icon[24];
		if( iconW > 0 ) Q_snprintf( icon, sizeof( icon ), "%dx%d", iconW, iconH );
		else Q_strncpy( icon, "none", sizeof( icon ));
		if( in.silW > 0 )
			gEngfuncs.Con_DPrintf( "TFHUD ammo panel %s name=%s silhouette=%dx%d icon=%s\n", pw->szName, name ? name : "-", in.silW, in.silH, icon );
		else
			gEngfuncs.Con_DPrintf( "TFHUD ammo panel %s name=%s silhouette=none icon=%s\n", pw->szName, name ? name : "-", icon );
	}

	HUD_DrawPanelBox( L.box, "ammo" );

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
	if( L.icon.w > 0 )
	{
		SPR_Set( pw->hAmmo, r, g, b );
		SPR_DrawAdditive( 0, L.icon.x, L.icon.y, &pw->rcAmmo );
	}
	if( in.hasClip )
	{
		DrawSmallNumber( L.ammo.field1, in.clip, true, r, g, b );
		DrawSlash( L.ammo.slash, SlashScale( m.digitH ), r, g, b, 255 );	// r,g,b are already scaled by the fade alpha
	}
	DrawSmallNumber( L.ammo.field2, reserve, false, r, g, b );
}
