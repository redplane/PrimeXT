/*
hud_crosshair.cpp - Tactical Force P10b: dynamic crosshair (three CS-style styles driven by the P10a spread)

Styles: 0 = four lines, 1 = four lines + centre dot, 2 = circle + centre dot. The lines approximate the spread
(a base gap plus the weapon real spread, CS-like movement factors and decay); the circle radius is the real
spread in pixels. Everything comes from the P10a accuracy sample and profile: there are no weapon ids here.

One owner decides the stock (engine-drawn) crosshair every frame: UpdateStock() is called by CHud::Redraw before the
element loop, so the stock crosshair and this one are never shown together.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "weapon_predicting_context.h"
#include "crosshair_math.h"
#include "weapons/tf_scope.h"
#include "tf_attach_draw.h"
#include "weapons/tf_weapon_registry.h"
#include "hud_sniper_scope.h"
#include "render/gl_local.h"
#include "tf_owned_texture.h"
#include <math.h>
#include <string.h>

using namespace crosshair_math;

#ifdef TF_DEV_TESTS
extern void TF_Crosshair_RegisterSelfTest( void );
#endif

static const float kPi = 3.14159265f;
static wrect_t g_nullRc;
static void FreeAlphaTextures( void );

struct CHudCrosshair::Impl
{
	Visibility visibility = Visibility::Hidden;
	SpriteHandle hZoom = 0;
	wrect_t rcZoom = {};
	int stockApplied = -1;		// last sprite passed to SetCrosshair (-1 = never)
	bool hasWeapon = false;
	int lastDebugVis = -1;
	int outerExtent = 0;		// P15ad: pixels from the centre to the outer end of what was drawn last frame

	cvar_t *cStyle = nullptr, *cSize = nullptr, *cThick = nullptr, *cGap = nullptr, *cColor = nullptr;
	cvar_t *cAlpha = nullptr, *cOutline = nullptr, *cDot = nullptr, *cDynamic = nullptr;
	cvar_t *cCrosshair = nullptr, *cDebug = nullptr;

	FrameState fs = {};		// P12l: shown gap (480-line units), radius (pixels), alpha, fire hold
	double prevTime = 0.0;
	ShotTracker tracker = {};
};

CHudCrosshair::Impl *CHudCrosshair::P( void )
{
	// CHudAmmo::Reset() runs before our Init(), so the state is created on first use
	if( !m_p )
		m_p = new Impl();
	return m_p;
}

int CHudCrosshair::Init( void )
{
	P();
	P()->cStyle = CVAR_REGISTER( "tf_crosshair_style", "0", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cSize = CVAR_REGISTER( "tf_crosshair_size", "5", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cThick = CVAR_REGISTER( "tf_crosshair_thickness", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cGap = CVAR_REGISTER( "tf_crosshair_gap", "0", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cColor = CVAR_REGISTER( "tf_crosshair_color", "50 250 50", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cAlpha = CVAR_REGISTER( "tf_crosshair_alpha", "130", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cOutline = CVAR_REGISTER( "tf_crosshair_outline", "0", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cDot = CVAR_REGISTER( "tf_crosshair_dot", "2", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cDynamic = CVAR_REGISTER( "tf_crosshair_dynamic", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	P()->cCrosshair = gEngfuncs.pfnGetCvarPointer( "crosshair" );
	P()->cDebug = gEngfuncs.pfnGetCvarPointer( "tf_spread_debug" );

#ifdef TF_DEV_TESTS
	TF_Crosshair_RegisterSelfTest();
#endif

	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudCrosshair::VidInit( void )
{
	FreeAlphaTextures();	// the textures are rebuilt on the first Draw (video restart frees GL textures)
	// P12k: a faint crosshair is easy to mistake for a missing one (a test run once left tf_crosshair_alpha 60 in a saved config)
	if( P()->cAlpha && P()->cAlpha->value < 90.0f )
		gEngfuncs.Con_DPrintf( "TFCROSS: tf_crosshair_alpha is %.0f (default 130): the crosshair is drawn but faint, set tf_crosshair_alpha 130 to restore it\n", P()->cAlpha->value );

	P()->hZoom = 0;
	P()->stockApplied = -1;
	memset( &P()->fs, 0, sizeof( P()->fs ));
	P()->tracker.init = false;
	P()->prevTime = 0.0;
	return 1;
}

void CHudCrosshair::SetStockSprites( const WEAPON *weapon, bool onTarget )
{
	// only records the zoomed sprite; UpdateStock() decides what the engine draws (the autoaim sprite is not used)
	P()->hasWeapon = weapon != NULL;
	if( weapon )
	{
		P()->hZoom = weapon->hZoomedCrosshair;
		P()->rcZoom = weapon->rcZoomedCrosshair;
	}
	else
	{
		P()->hZoom = 0;
		P()->rcZoom = g_nullRc;
	}
}

static Settings ReadSettings( CHudCrosshair::Impl *p )
{
	return Sanitize( p->cStyle->value, p->cSize->value, p->cThick->value, p->cGap->value, p->cColor->string,
		p->cAlpha->value, p->cOutline->value, p->cDot->value, p->cDynamic->value );
}

void CHudCrosshair::UpdateStock( void )
{
	Impl *p = P();
	VisState vs;
	vs.crosshairCvar = !p->cCrosshair || p->cCrosshair->value != 0.0f;
	vs.hudDraw = gHUD.m_pCvarDraw && gHUD.m_pCvarDraw->value != 0.0f;
	vs.dead = gHUD.m_fPlayerDead != 0;
	vs.intermission = gHUD.m_iIntermission != 0;
	vs.observing = gHUD.m_fPlayerDead || ( gHUD.m_iLocalFlags & ( FL_SPECTATOR | FL_PROXY )) || gHUD.m_iObserverMode != 0;
	vs.hudHidden = ( gHUD.m_iHideHUDDisplay & ( HIDEHUD_WEAPONS | HIDEHUD_ALL )) != 0;
	{	// P15d: the C4 (Equipment) shows no crosshair at all
		const tf_weapon_registry::WeaponEntry *cur = tf_weapon_registry::FindById( gHUD.m_iCurWeaponId );
		vs.hasWeapon = p->hasWeapon && !( cur && tf_weapon_registry::HidesCrosshair( cur->weaponClass ));
	}
	vs.zoomed = gHUD.m_zoomMode;
	vs.hasZoomSprite = p->hZoom != 0;
	vs.scopeActive = TF_ScopeOverlayActive();

	p->visibility = ComputeVisibility( vs );

	const int want = ( p->visibility == Visibility::StockZoom ) ? (int)p->hZoom : 0;
	if( want != p->stockApplied )
	{
		if( want )
			SetCrosshair( (SpriteHandle)want, p->rcZoom, 255, 255, 255 );
		else
			SetCrosshair( 0, g_nullRc, 0, 0, 0 );
		p->stockApplied = want;
	}

	if( p->cDebug && p->cDebug->value >= 2.0f && (int)p->visibility != p->lastDebugVis )
	{
		gEngfuncs.Con_DPrintf( "TFCROSS vis=%s stock_sprite=%d zoomed=%d\n",
			p->visibility == Visibility::Dynamic ? "dynamic" : ( p->visibility == Visibility::StockZoom ? "stockzoom" : "hidden" ), want, gHUD.m_zoomMode ? 1 : 0 );
	}
	p->lastDebugVis = (int)p->visibility;
}

/*
=============================================================================

  TriAPI drawing (screen pixels, y down)

  The engine TriAPI Color4f() in kRenderTransTexture mode multiplies the colour by alpha and sends alpha = 1.0, so
  vertex alpha is never blended (it only darkens, and a vertex alpha of 0 draws black). Real transparency and the soft
  anti-aliased edges therefore come from the texture alpha: a tiny 2x1 RGBA texture [alpha 0, alpha A] with linear
  filtering. Sampling u = 0.75 gives a solid alpha A, and u from 0.25 (transparent) to 0.75 (solid) is a linear
  1 px edge ramp. The vertex colour is plain r, g, b. kAlphaLevels such textures (A from 0.6 x alpha up to alpha) are
  built only when tf_crosshair_alpha changes; the CS fire dip just picks another level, so it changes real alpha.

=============================================================================
*/
static const float kSolidU = 0.75f;	// texture alpha A
static const float kClearU = 0.25f;	// texture alpha 0

static TextureHandle g_hAlphaTex[kAlphaLevels];
static int g_iBakedBaseAlpha = -1;	// the alpha setting the textures were baked for

static void AlphaName( int i, char *name, size_t size )
{
	Q_snprintf( name, size, "*tfcross_a%d", i );
}

// P15ca.19: frees only a texture the crosshair still owns (a map change frees them in the engine and the slots are reused), nulls every handle
static void FreeAlphaTextures( void )
{
	for( int i = 0; i < kAlphaLevels; i++ )
	{
		char name[32];
		AlphaName( i, name, sizeof( name ));
		tf_tex::Release( g_hAlphaTex[i], name, "crosshair" );
	}
	g_iBakedBaseAlpha = -1;
}

static bool AlphaTexturesLive( void )
{
	bool ok = true;
	for( int i = 0; i < kAlphaLevels; i++ )
	{
		char name[32];
		AlphaName( i, name, sizeof( name ));
		ok = tf_tex::Valid( g_hAlphaTex[i], name, "crosshair" ) && ok;
	}
	return ok;
}

static void BakeAlphaTextures( int baseAlpha )
{
	FreeAlphaTextures();
	for( int i = 0; i < kAlphaLevels; i++ )
	{
		const byte a = (byte)AlphaLevelByte( i, (float)baseAlpha );
		const byte tex[8] = { 255, 255, 255, 0, 255, 255, 255, a };
		char name[32];
		AlphaName( i, name, sizeof( name ));
		g_hAlphaTex[i] = CREATE_TEXTURE( name, 2, 1, tex, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
	}
	g_iBakedBaseAlpha = baseAlpha;
}

static inline void V( float x, float y, float u )
{
	gEngfuncs.pTriAPI->TexCoord2f( u, 0.5f );
	gEngfuncs.pTriAPI->Vertex3f( x, y, 0.0f );
}

static void BindAlpha( int level )
{
	GL_Bind( 0, g_hAlphaTex[level] );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
}

static void SetColor( float r, float g, float b )
{
	gEngfuncs.pTriAPI->Color4f( r, g, b, 1.0f );	// alpha comes from the texture
}

static void Quad( int x, int y, int w, int h, float r, float g, float b )
{
	SetColor( r, g, b );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	V( (float)x, (float)y, kSolidU );
	V( (float)( x + w ), (float)y, kSolidU );
	V( (float)( x + w ), (float)( y + h ), kSolidU );
	V( (float)x, (float)( y + h ), kSolidU );
	gEngfuncs.pTriAPI->End();
}

static int RingSegments( float r )
{
	int segs = (int)( 2.0f * kPi * r / 2.5f );	// about one segment per 2.5 px of circumference
	return segs < 48 ? 48 : ( segs > 192 ? 192 : segs );
}

// a ring band between radii r0..r1; u0, u1 are the texture coordinates of the inner and outer edge
static void RingBand( float cx, float cy, float r0, float r1, float u0, float u1, int segs, float cr, float cg, float cb )
{
	if( r1 <= 0.0f )
		return;
	if( r0 < 0.0f ) r0 = 0.0f;
	SetColor( cr, cg, cb );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_STRIP );
	for( int i = 0; i <= segs; i++ )
	{
		float ang = (float)i / segs * 2.0f * kPi;
		float c = cosf( ang ), s = sinf( ang );
		V( cx + c * r0, cy + s * r0, u0 );
		V( cx + c * r1, cy + s * r1, u1 );
	}
	gEngfuncs.pTriAPI->End();
}

// the coloured ring: a 1 px soft edge on both sides of a solid core (inner, core and outer strips)
static void DrawRingShape( float cx, float cy, float rc, float th, float cr, float cg, float cb )
{
	const float inner = rc - th * 0.5f;
	const float outer = rc + th * 0.5f;
	const int segs = RingSegments( outer + 1.0f );
	RingBand( cx, cy, inner - 1.0f, inner, kClearU, kSolidU, segs, cr, cg, cb );
	RingBand( cx, cy, inner, outer, kSolidU, kSolidU, segs, cr, cg, cb );
	RingBand( cx, cy, outer, outer + 1.0f, kSolidU, kClearU, segs, cr, cg, cb );
}

// the outline is drawn beside the ring (never under it, so it does not darken the colour): the ring feather is
// [inner-1, inner] and [outer, outer+1]; the 1 px solid black bands follow it, each with a soft edge
static void DrawRingOutline( float cx, float cy, float rc, float th )
{
	const float inner = rc - th * 0.5f;
	const float outer = rc + th * 0.5f;
	const int segs = RingSegments( outer + 3.0f );
	RingBand( cx, cy, outer + 1.0f, outer + 2.0f, kSolidU, kSolidU, segs, 0.0f, 0.0f, 0.0f );
	RingBand( cx, cy, outer + 2.0f, outer + 3.0f, kSolidU, kClearU, segs, 0.0f, 0.0f, 0.0f );
	RingBand( cx, cy, inner - 2.0f, inner - 1.0f, kSolidU, kSolidU, segs, 0.0f, 0.0f, 0.0f );
	RingBand( cx, cy, inner - 3.0f, inner - 2.0f, kClearU, kSolidU, segs, 0.0f, 0.0f, 0.0f );
}

static void DrawDotShape( float cx, float cy, float diameter, float cr, float cg, float cb )
{
	if( diameter < 4.0f )
	{
		// tiny dots stay crisp: a pixel-snapped square
		int n = (int)( diameter + 0.5f );
		if( n < 1 ) n = 1;
		Quad( (int)cx - n / 2, (int)cy - n / 2, n, n, cr, cg, cb );
		return;
	}
	const float R = diameter * 0.5f;
	const int segs = RingSegments( R + 1.0f );
	SetColor( cr, cg, cb );
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
	V( cx, cy, kSolidU );
	for( int i = 0; i <= segs; i++ )
	{
		float ang = (float)i / segs * 2.0f * kPi;
		V( cx + cosf( ang ) * ( R - 0.5f ), cy + sinf( ang ) * ( R - 0.5f ), kSolidU );
	}
	gEngfuncs.pTriAPI->End();
	RingBand( cx, cy, R - 0.5f, R + 0.5f, kSolidU, kClearU, segs, cr, cg, cb );
}

static void DrawDotOutline( float cx, float cy, float diameter )
{
	if( diameter < 4.0f )
	{
		int n = (int)( diameter + 0.5f );
		if( n < 1 ) n = 1;
		const int x = (int)cx - n / 2, y = (int)cy - n / 2;
		Quad( x - 1, y - 1, n + 2, 1, 0, 0, 0 );
		Quad( x - 1, y + n, n + 2, 1, 0, 0, 0 );
		Quad( x - 1, y, 1, n, 0, 0, 0 );
		Quad( x + n, y, 1, n, 0, 0, 0 );
		return;
	}
	const float R = diameter * 0.5f;
	const int segs = RingSegments( R + 2.0f );
	RingBand( cx, cy, R + 0.5f, R + 1.5f, kSolidU, kSolidU, segs, 0.0f, 0.0f, 0.0f );
	RingBand( cx, cy, R + 1.5f, R + 2.5f, kSolidU, kClearU, segs, 0.0f, 0.0f, 0.0f );
}

// four line rectangles; the outline is four 1 px black rectangles around each (not under it)
static void LineRects( int cx, int cy, int gap, int len, int t, int rect[4][4] )
{
	const int x0 = cx - t / 2;
	const int y0 = cy - t / 2;
	const int r[4][4] = {
		{ x0, cy - gap - len, t, len },	// top
		{ x0, cy + gap, t, len },	// bottom
		{ cx - gap - len, y0, len, t },	// left
		{ cx + gap, y0, len, t },	// right
	};
	memcpy( rect, r, sizeof( r ));
}

static void DrawLineShapes( int cx, int cy, int gap, int len, int t, float cr, float cg, float cb )
{
	int rc[4][4];
	LineRects( cx, cy, gap, len, t, rc );
	for( int i = 0; i < 4; i++ )
		Quad( rc[i][0], rc[i][1], rc[i][2], rc[i][3], cr, cg, cb );
}

static void DrawLineOutline( int cx, int cy, int gap, int len, int t )
{
	int rc[4][4];
	LineRects( cx, cy, gap, len, t, rc );
	for( int i = 0; i < 4; i++ )
	{
		const int x = rc[i][0], y = rc[i][1], w = rc[i][2], h = rc[i][3];
		Quad( x - 1, y - 1, w + 2, 1, 0, 0, 0 );
		Quad( x - 1, y + h, w + 2, 1, 0, 0, 0 );
		Quad( x - 1, y, 1, h, 0, 0, 0 );
		Quad( x + w, y, 1, h, 0, 0, 0 );
	}
}

int CHudCrosshair::LastOuterExtentPx( void ) const
{
	return m_p ? m_p->outerExtent : 0;
}

int CHudCrosshair::DrawBody( float flTime )
{
	Impl *p = P();
	p->outerExtent = 0;
	if( p->visibility != Visibility::Dynamic )
	{
		p->prevTime = 0.0;
		return 1;
	}

	const Settings st = ReadSettings( p );
	const double now = gEngfuncs.GetClientTime();
	float dt = p->prevTime > 0.0 ? (float)( now - p->prevTime ) : 0.0f;
	if( dt < 0.0f ) dt = 0.0f;
	if( dt > 0.25f ) dt = 0.25f;
	p->prevTime = now;

	LocalAccuracySample sample;
	bool have = GetLocalAccuracySample( sample ) && sample.valid;
	if( !have )
	{
		memset( &sample, 0, sizeof( sample ));
		sample.movement.onGround = true;
	}

	const int H = ScreenHeight;
	const float s = (float)H / 480.0f;
	const float fovY = tr.mainFovY > 1.0f ? tr.mainFovY : FovYFallback( gHUD.m_iFOV ? (float)gHUD.m_iFOV : 90.0f );

	// spread in tangent units, then pixels (480-line units for the gap)
	float spread = 0.0f, restSpread = 0.0f;
	if( sample.acc )
	{
		// P15dg.2: the rest reference (the line length and the Range anchor) is the best standing value: the cap without the optic minus the standing margin
		restSpread = tf_accuracy::SpreadForPercent( tf_accuracy::Cap( *sample.acc, tf_accuracy::kNoOptic, false ) - tf_accuracy::kStandingMargin );
		spread = st.dynamic ? LocalNextSpread( sample, now ) : restSpread;
	}
	const float spreadPx = SpreadToPixels( spread, fovY, H );
	const float restPx = SpreadToPixels( restSpread, fovY, H );

	// P12l: the whole frame (gap, radius, alpha, outline, line geometry) comes from the pure, sanitised StepFrame
	const bool detected = DetectShot( p->tracker, sample );
	FrameIn fi;
	fi.st = st;
	fi.hasAccuracy = sample.acc != NULL;
	fi.spreadPx = FiniteOr( spreadPx, 0.0f );
	fi.restPx = FiniteOr( restPx, 0.0f );
	fi.movement = sample.movement;
	fi.shot = st.dynamic && detected;
	fi.dt = dt;
	fi.scale = s;
	const tf_accuracy::ShotgunPattern *pattern = sample.acc ? tf_accuracy::PatternFor( sample.weaponId ) : NULL;
	fi.gapModel = pattern ? pattern->crosshair : tf_accuracy::CrosshairParams{};
	fi.aimPx = fi.spreadPx;	// the Range model adds the aim error's gap
	FrameOut fo;
	StepFrame( p->fs, fi, fo );
	if( !FrameIsValid( fo, ScreenWidth, H ))
	{
		// never draw broken geometry; restart from the rest state and log it once per occurrence
		gEngfuncs.Con_DPrintf( "TFCROSS invalid frame (gap %d len %d r %.1f alpha %.1f): state reset\n", fo.gapPx, fo.len, fo.radius, fo.alpha );
		memset( &p->fs, 0, sizeof( p->fs ));
		return 1;
	}
	if( detected && p->cDebug && p->cDebug->value != 0.0f )
	{
		const float tanHalf = tanf( fovY * 0.5f * kPi / 180.0f );
		gEngfuncs.Con_DPrintf( "TFCROSS shot w=%d style=%d radius_px=%.2f circle_tan=%.5f fovY=%.2f H=%d last_spread=%.5f\n",
			sample.weaponId, st.style, fo.radius, fo.radius * tanHalf / ( (float)H * 0.5f ), fovY, H, sample.lastShotSpread );
	}
	const float cr = st.r / 255.0f, cg = st.g / 255.0f, cb = st.b / 255.0f;
	const float dotPx = st.dot * s;
	const float thPx = st.thickness * s > 1.0f ? st.thickness * s : 1.0f;
	const int cx = ScreenWidth / 2, cy = H / 2;
	p->outerExtent = st.style == 2 ? (int)( fo.radius + thPx + 0.5f ) : fo.gapPx + fo.len;

	if( p->cDebug && p->cDebug->value >= 4.0f )	// P12l: per-frame trace of what is drawn
		gEngfuncs.Con_DPrintf( "TFCROSS frame t=%.3f have=%d profile=%d moving=%.0f air=%d spread=%.5f px=%.2f gapPx=%d len=%d r=%.2f alpha=%.1f outline=%d shot=%d fovY=%.2f H=%d gm=%s ratio=%.3f\n",
			now, have ? 1 : 0, sample.acc ? 1 : 0, sample.movement.speed2D, sample.movement.onGround ? 0 : 1, spread, spreadPx, fo.gapPx, fo.len, fo.radius, fo.alpha, fo.outline ? 1 : 0, detected ? 1 : 0, fovY, H,
			fi.gapModel.gap == tf_accuracy::CrosshairGap::Range ? "range" : "spread", fi.restPx > 0.0f ? fi.spreadPx / fi.restPx : 1.0f );

	// textures: baked for the alpha setting, rebuilt only when it changes
	const int baseAlpha = (int)( st.alpha + 0.5f );
	if( g_iBakedBaseAlpha != baseAlpha || !AlphaTexturesLive( ))
		BakeAlphaTextures( baseAlpha );
	BindAlpha( fo.alphaLevel );

	if( st.style == 2 )
	{
		if( fo.outline )
		{
			DrawRingOutline( (float)cx, (float)cy, fo.radius, thPx );
			DrawDotOutline( (float)cx, (float)cy, dotPx );
		}
		DrawRingShape( (float)cx, (float)cy, fo.radius, thPx, cr, cg, cb );
		DrawDotShape( (float)cx, (float)cy, dotPx, cr, cg, cb );
	}
	else
	{
		if( fo.outline )
		{
			DrawLineOutline( cx, cy, fo.gapPx, fo.len, fo.thicknessPx );
			if( st.style == 1 )
				DrawDotOutline( (float)cx, (float)cy, dotPx );
		}
		DrawLineShapes( cx, cy, fo.gapPx, fo.len, fo.thicknessPx, cr, cg, cb );
		if( st.style == 1 )
			DrawDotShape( (float)cx, (float)cy, dotPx, cr, cg, cb );
	}
	return 1;
}

int CHudCrosshair::Draw( float flTime )
{
	// tf_spread_debug 3: CPU time of the draw, logged every 300 frames (the P9 method)
	static double sumMs, maxMs;
	static int frames;
	Impl *p = P();
	const bool log = p->cDebug && p->cDebug->value >= 3.0f;
	const double start = log ? Sys_DoubleTime() : 0.0;
	const int result = DrawBody( flTime );
	if( log && p->visibility == Visibility::Dynamic )
	{
		const double ms = ( Sys_DoubleTime() - start ) * 1000.0;
		sumMs += ms;
		if( ms > maxMs ) maxMs = ms;
		if( ++frames >= 300 )
		{
			gEngfuncs.Con_DPrintf( "TFCROSS draw avg %.4f ms, max %.4f ms (%d frames)\n", sumMs / frames, maxMs, frames );
			sumMs = maxMs = 0.0;
			frames = 0;
		}
	}
	return result;
}

#ifdef TF_DEV_TESTS
// P15ca.19: test-build hooks of tf_hud_texture_selftest (the crosshair's textures live in this file)
void TF_Crosshair_TestBake( int baseAlpha ) { BakeAlphaTextures( baseAlpha ); }
void TF_Crosshair_TestVidInit( void ) { FreeAlphaTextures(); }	// what CHudCrosshair::VidInit does to the textures
int TF_Crosshair_TestSlot( int i ) { return i >= 0 && i < kAlphaLevels ? (int)g_hAlphaTex[i].ToInt() : 0; }
// the crosshair handles that are set but whose slot carries another name
int TF_Crosshair_TestAudit( void )
{
	int bad = 0;
	for( int i = 0; i < kAlphaLevels; i++ )
	{
		if( !g_hAlphaTex[i].Initialized( )) continue;
		char want[32];
		Q_snprintf( want, sizeof( want ), "*tfcross_a%d", i );
		if( strcmp( GET_TEXTURE_NAME( (unsigned int)g_hAlphaTex[i].ToInt( )), want )) bad++;
	}
	return bad;
}
#endif

#ifdef TF_DEV_TESTS
void TF_Crosshair_TestEnsure( void ) { if( g_iBakedBaseAlpha != 130 || !AlphaTexturesLive( )) BakeAlphaTextures( 130 ); }
void TF_Crosshair_TestEngineFree( int *slots, int maxSlots, int *count )
{
	for( int i = 0; i < kAlphaLevels; i++ )
	{
		if( !g_hAlphaTex[i].Initialized( )) continue;
		if( *count < maxSlots ) slots[( *count )++] = (int)g_hAlphaTex[i].ToInt();
		TextureHandle copy = g_hAlphaTex[i];
		FREE_TEXTURE( copy );
	}
}
#endif
