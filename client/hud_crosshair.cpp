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
#include "render/gl_local.h"
#include <math.h>
#include <string.h>

using namespace crosshair_math;

#ifdef TF_DEV_TESTS
extern void TF_Crosshair_RegisterSelfTest( void );
#endif

static TextureHandle g_hCrossWhite;
static const float kPi = 3.14159265f;
static wrect_t g_nullRc;

struct CHudCrosshair::Impl
{
	Visibility visibility = Visibility::Hidden;
	SpriteHandle hZoom = 0;
	wrect_t rcZoom = {};
	int stockApplied = -1;		// last sprite passed to SetCrosshair (-1 = never)
	bool hasWeapon = false;
	int lastDebugVis = -1;

	cvar_t *cStyle = nullptr, *cSize = nullptr, *cThick = nullptr, *cGap = nullptr, *cColor = nullptr;
	cvar_t *cAlpha = nullptr, *cOutline = nullptr, *cDot = nullptr, *cDynamic = nullptr;
	cvar_t *cCrosshair = nullptr, *cDebug = nullptr;

	float shownGap = 0.0f;		// 480-line units
	float shownRadius = 0.0f;	// pixels
	float alphaCur = -1.0f;		// absolute alpha 0..255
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
	if( g_hCrossWhite.Initialized( ))
		FREE_TEXTURE( g_hCrossWhite );

	const byte white[4] = { 255, 255, 255, 255 };
	g_hCrossWhite = CREATE_TEXTURE( "*tfcross_white", 1, 1, white, TF_NOMIPMAP | TF_NEAREST | TF_CLAMP | TF_HAS_ALPHA );

	P()->hZoom = 0;
	P()->stockApplied = -1;
	P()->shownGap = 0.0f;
	P()->shownRadius = 0.0f;
	P()->alphaCur = -1.0f;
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
	vs.hasSuit = gHUD.HasWeapon( WEAPON_SUIT ) != 0;
	vs.hasWeapon = p->hasWeapon;
	vs.zoomed = gHUD.m_zoomMode;
	vs.hasZoomSprite = p->hZoom != 0;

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
		gEngfuncs.Con_Printf( "TFCROSS vis=%s stock_sprite=%d zoomed=%d\n",
			p->visibility == Visibility::Dynamic ? "dynamic" : ( p->visibility == Visibility::StockZoom ? "stockzoom" : "hidden" ), want, gHUD.m_zoomMode ? 1 : 0 );
	}
	p->lastDebugVis = (int)p->visibility;
}

/*
=============================================================================

  TriAPI drawing (screen pixels, y down)

=============================================================================
*/
static inline void V( float x, float y )
{
	gEngfuncs.pTriAPI->Vertex3f( x, y, 0.0f );
}

static void BindWhite( void )
{
	GL_Bind( 0, g_hCrossWhite );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->TexCoord2f( 0.5f, 0.5f );
}

static void Quad( int x, int y, int w, int h, float r, float g, float b, float a )
{
	gEngfuncs.pTriAPI->Color4f( r, g, b, a );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	V( (float)x, (float)y );
	V( (float)( x + w ), (float)y );
	V( (float)( x + w ), (float)( y + h ));
	V( (float)x, (float)( y + h ));
	gEngfuncs.pTriAPI->End();
}

// a ring between radii r0..r1 with alpha a0 at r0 and a1 at r1
static void RingBand( float cx, float cy, float r0, float r1, float a0, float a1, int segs, float cr, float cg, float cb )
{
	if( r1 <= 0.0f )
		return;
	if( r0 < 0.0f ) r0 = 0.0f;
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_STRIP );
	for( int i = 0; i <= segs; i++ )
	{
		float ang = (float)i / segs * 2.0f * kPi;
		float c = cosf( ang ), s = sinf( ang );
		gEngfuncs.pTriAPI->Color4f( cr, cg, cb, a0 );
		V( cx + c * r0, cy + s * r0 );
		gEngfuncs.pTriAPI->Color4f( cr, cg, cb, a1 );
		V( cx + c * r1, cy + s * r1 );
	}
	gEngfuncs.pTriAPI->End();
}

// a ring of thickness th centred on rc, with a 1 px feather on both sides (per-vertex alpha, no textures)
static void DrawRingShape( float cx, float cy, float rc, float th, float cr, float cg, float cb, float a, float grow )
{
	const float inner = rc - th * 0.5f - grow;
	const float outer = rc + th * 0.5f + grow;
	int segs = (int)( 2.0f * kPi * outer / 3.0f );
	segs = segs < 32 ? 32 : ( segs > 128 ? 128 : segs );
	RingBand( cx, cy, inner - 1.0f, inner, 0.0f, a, segs, cr, cg, cb );
	RingBand( cx, cy, inner, outer, a, a, segs, cr, cg, cb );
	RingBand( cx, cy, outer, outer + 1.0f, a, 0.0f, segs, cr, cg, cb );
}

static void DrawDotShape( float cx, float cy, float diameter, float cr, float cg, float cb, float a, float grow )
{
	if( diameter < 4.0f )
	{
		// tiny dots stay crisp: a pixel-snapped square
		int n = (int)( diameter + 0.5f ) + (int)( grow * 2.0f );
		if( n < 1 ) n = 1;
		Quad( (int)cx - n / 2, (int)cy - n / 2, n, n, cr, cg, cb, a );
		return;
	}
	const float R = diameter * 0.5f + grow;
	const int segs = 48;
	gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
	gEngfuncs.pTriAPI->Color4f( cr, cg, cb, a );
	V( cx, cy );
	for( int i = 0; i <= segs; i++ )
	{
		float ang = (float)i / segs * 2.0f * kPi;
		V( cx + cosf( ang ) * ( R - 0.5f ), cy + sinf( ang ) * ( R - 0.5f ));
	}
	gEngfuncs.pTriAPI->End();
	RingBand( cx, cy, R - 0.5f, R + 0.5f, a, 0.0f, segs, cr, cg, cb );
}

static void DrawLineShapes( int cx, int cy, int gap, int len, int t, float cr, float cg, float cb, float a, int grow )
{
	const int x0 = cx - t / 2;
	const int y0 = cy - t / 2;
	Quad( x0 - grow, cy - gap - len - grow, t + 2 * grow, len + 2 * grow, cr, cg, cb, a );	// top
	Quad( x0 - grow, cy + gap - grow, t + 2 * grow, len + 2 * grow, cr, cg, cb, a );	// bottom
	Quad( cx - gap - len - grow, y0 - grow, len + 2 * grow, t + 2 * grow, cr, cg, cb, a );	// left
	Quad( cx + gap - grow, y0 - grow, len + 2 * grow, t + 2 * grow, cr, cg, cb, a );	// right
}

int CHudCrosshair::Draw( float flTime )
{
	Impl *p = P();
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
	const tf_accuracy::Movement still = { true, false, 0.0f };
	float spread = 0.0f, restSpread = 0.0f;
	if( sample.profile )
	{
		tf_accuracy::State reset;
		tf_accuracy::ResetState( *sample.profile, reset );
		restSpread = tf_accuracy::NextSpread( *sample.profile, tf_accuracy::FireMode::Primary, reset, still );
		spread = st.dynamic ? LocalNextSpread( sample, now ) : restSpread;
	}
	const float spreadPx = SpreadToPixels( spread, fovY, H );
	const float restPx = SpreadToPixels( restSpread, fovY, H );

	// --- line gap (480-line units)
	const float target = TargetGap( spreadPx / s, sample.movement, st.gap, st.dynamic );
	const float restGap = TargetGap( restPx / s, still, st.gap, false );
	if( !st.dynamic || target >= p->shownGap )
		p->shownGap = target;
	else
		p->shownGap = target + DecayExcess( p->shownGap - target, dt );

	// --- shots: alpha dip (CS) and the E4 log line
	const bool detected = DetectShot( p->tracker, sample );
	const bool shot = st.dynamic && detected;
	if( p->alphaCur < 0.0f || !st.dynamic )
		p->alphaCur = st.alpha;
	if( shot )
	{
		const float floorA = st.alpha * 0.6f;
		p->alphaCur = p->alphaCur - 40.0f;
		if( p->alphaCur < floorA ) p->alphaCur = floorA;
	}
	if( detected && p->cDebug && p->cDebug->value != 0.0f )
	{
		const float tanHalf = tanf( fovY * 0.5f * kPi / 180.0f );
		gEngfuncs.Con_Printf( "TFCROSS shot w=%d style=%d radius_px=%.2f circle_tan=%.5f fovY=%.2f H=%d last_spread=%.5f\n",
			sample.weaponId, st.style, p->shownRadius, p->shownRadius * tanHalf / ( (float)H * 0.5f ), fovY, H, sample.lastShotSpread );
	}
	p->alphaCur += 200.0f * dt;
	if( p->alphaCur > st.alpha ) p->alphaCur = st.alpha;
	const float alpha = p->alphaCur / 255.0f;
	const float cr = st.r / 255.0f, cg = st.g / 255.0f, cb = st.b / 255.0f;

	// --- circle radius (pixels). Weapons without a profile: the line gap (movement only).
	const float dotPx = st.dot * s;
	const float thPx = st.thickness * s > 1.0f ? st.thickness * s : 1.0f;
	const float rMin = MinRadiusPx( dotPx, thPx, s );
	float r;
	if( sample.profile )
		r = spreadPx + ( st.gap > 0.0f ? st.gap * s : 0.0f );
	else
		r = p->shownGap * s;
	if( r < rMin ) r = rMin;
	// the circle is capped at the largest CS line gap (kMaxGap, plus a positive user gap): above it the circle is no longer exact
	const float rMax = ( kMaxGap + ( st.gap > 0.0f ? st.gap : 0.0f )) * s;
	if( r > rMax ) r = rMax;
	if( r >= p->shownRadius || !st.dynamic )
		p->shownRadius = r;
	else
		p->shownRadius = r + ( p->shownRadius - r ) * expf( -dt / 0.04f );

	const int cx = ScreenWidth / 2, cy = H / 2;

	BindWhite();
	if( st.style == 2 )
	{
		if( st.outline )
		{
			DrawRingShape( (float)cx, (float)cy, p->shownRadius, thPx, 0.0f, 0.0f, 0.0f, alpha, 1.0f );
			DrawDotShape( (float)cx, (float)cy, dotPx, 0.0f, 0.0f, 0.0f, alpha, 1.0f );
		}
		DrawRingShape( (float)cx, (float)cy, p->shownRadius, thPx, cr, cg, cb, alpha, 0.0f );
		DrawDotShape( (float)cx, (float)cy, dotPx, cr, cg, cb, alpha, 0.0f );
	}
	else
	{
		int t = (int)( st.thickness * s + 0.5f );
		if( t < 1 ) t = 1;
		const int gapPx = (int)( p->shownGap * s + 0.5f );
		int len = (int)( LineLength( p->shownGap, restGap, st.size ) * s + 0.5f );
		if( len < 1 ) len = 1;
		if( st.outline )
		{
			DrawLineShapes( cx, cy, gapPx, len, t, 0.0f, 0.0f, 0.0f, alpha, 1 );
			if( st.style == 1 )
				DrawDotShape( (float)cx, (float)cy, dotPx, 0.0f, 0.0f, 0.0f, alpha, 1.0f );
		}
		DrawLineShapes( cx, cy, gapPx, len, t, cr, cg, cb, alpha, 0 );
		if( st.style == 1 )
			DrawDotShape( (float)cx, (float)cy, dotPx, cr, cg, cb, alpha, 0.0f );
	}
	return 1;
}
