/*
hud_sniper_scope.cpp - Tactical Force P11o: the scope overlay, the scope state and the overlay-only movement blur

Look (the [CSC] sniperscope.cpp layout, drawn in code, no scope picture files for the circle, OQ-W9): a centred square of side = screen
height with a round view (black outside a circle of radius height / 2, feathered edge) and black bars left and right of the square. The
reticle is the third-party sprite scope_awp.spr (556x556, imported as sprites/weapons/awp/scope_awp.spr), drawn as a square the size of the
scope square; no code-drawn cross lines (human change 2026-11-29).

The movement blur (human change 2026-11-29: only the scope blurs, never the 3D world seen through it and never the rest of the HUD) is
done on the overlay pictures: kBlurLevels pre-blurred copies of the circle mask and of the reticle are baked once, and the copy for the
current blur amount is drawn. It needs no shader and no setting: the overlay is drawn from CHud::Redraw before the hud_draw check.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud_sniper_scope.h"
#include "utils.h"
#include "triangleapi.h"
#include "weapon_predicting_context.h"
#include "scope_math.h"
#include "tf_delayed_shells.h"
#include "tf_killcam_client.h"
#include "tf_killcam.h"
#include "weapons/tf_scope.h"
#include "tf_attach_draw.h"
#include "weapons/tf_weapon_registry.h"
#include "render/gl_local.h"
#include "tf_owned_texture.h"
#include <math.h>
#include <string.h>

#ifdef TF_DEV_TESTS
extern void TF_Scope_RegisterSelfTest( void );
extern void TF_StudioBlend_RegisterSelfTest( void );
#endif

namespace
{
const int kMaskSize = 512;
const float kMaskFeather = 0.006f;	// unit space (circle radius 1): a soft edge of about 6 px at 1080p when sharp
const float kSolidU = 0.02f, kSolidV = 0.02f;	// a corner texel of the mask: fully black at every blur level
const int kReticleMax = 1024;	// largest reticle side the baker accepts
const int kMaxReticles = 4;	// P12q: reticle cache slots, keyed by weapon id (least recently used evicted)

struct ReticleSet
{
	int weaponId = 0;		// 0 = empty
	float tap = -1.0f;
	unsigned lastUse = 0;
	TextureHandle h[scope_math::kBlurLevels];
	bool made = false;		// P15ca.19: a reticle texture was created (a missing sprite leaves none)
};

struct ScopeState
{
	bool active = false;
	const tf_scope::ScopeDef *scope = nullptr;
	float blurAmount = 0.0f;
	bool steady = true;
	int lastSteady = -1;
	double prevTime = 0.0;
	int lastViewModelHidden = -1;
	TextureHandle hMask[scope_math::kBlurLevels];
	ReticleSet reticle[kMaxReticles];
	unsigned drawCounter = 0;
	int minMask = 255;	// the least alpha of a surround pixel over all levels (logged with each reticle bake)
	bool texturesBuilt = false;
	float bakedTap = -1.0f;
#ifdef TF_DEV_TESTS
	cvar_t *cDevBlur = nullptr;
#endif
};

ScopeState g_s;

// P15ca.19: frees only a texture the scope still owns (`name` is the name it was made under)
void FreeTex( TextureHandle &h, const char *name )
{
	tf_tex::Release( h, name, "scope" );
}

void MaskName( int level, char *name, size_t size )
{
	Q_snprintf( name, size, "*tfscope_mask%d", level );
}

void ReticleName( int weaponId, int level, char *name, size_t size )
{
	Q_snprintf( name, size, "*tfscope_cross%d_%d", weaponId, level );
}

bool MasksLive( void )
{
	bool ok = true;
	for( int i = 0; i < scope_math::kBlurLevels; i++ )
	{
		char name[32];
		MaskName( i, name, sizeof( name ));
		ok = tf_tex::Valid( g_s.hMask[i], name, "scope" ) && ok;
	}
	return ok;
}

void FreeReticle( ReticleSet &r )
{
	for( int i = 0; i < scope_math::kBlurLevels; i++ )
	{
		char name[40];
		ReticleName( r.weaponId, i, name, sizeof( name ));
		FreeTex( r.h[i], name );
	}
	r.made = false;
}

bool ReticleLive( ReticleSet &r )
{
	char name[40];
	const int lv = scope_math::ReticleLevel( 0 );
	ReticleName( r.weaponId, lv, name, sizeof( name ));
	return tf_tex::Valid( r.h[lv], name, "scope" );
}

void FreeAllTex( void )
{
	for( int i = 0; i < scope_math::kBlurLevels; i++ )
	{
		char name[32];
		MaskName( i, name, sizeof( name ));
		FreeTex( g_s.hMask[i], name );
	}
	for( ReticleSet &r : g_s.reticle )
	{
		FreeReticle( r );
		r.weaponId = 0;
		r.tap = -1.0f;
	}
	g_s.texturesBuilt = false;
}

// pixels per tap at 1080 lines for the blur at full amount: the table value (the dev tuning cvar can change it, never to 0)
float TapPx( const tf_scope::ScopeDef *scope )
{
#ifdef TF_DEV_TESTS
	if( g_s.cDevBlur && g_s.cDevBlur->value >= 0.0f )
	{
		const float v = g_s.cDevBlur->value;
		return v < 0.25f ? 0.25f : ( v > 6.0f ? 6.0f : v );
	}
#endif
	return scope ? scope->blurTapPx : scope_math::kReferenceTapPx;
}

// the circle mask: shared by every scoped weapon, baked per blur tap
void BakeMask( float tapPx )
{
	FreeAllTex();
	const float sigmaFrac = scope_math::SigmaFraction( tapPx );
	const float featherBlur = scope_math::BlurFeather( sigmaFrac );

	// the circle: level k is the sharp mask cross-faded towards the blurred one (a wider soft edge)
	int minMask = 255;
	static byte mask[kMaskSize * kMaskSize * 4];
	for( int level = 0; level < scope_math::kBlurLevels; level++ )
	{
		const float t = (float)level / (float)( scope_math::kBlurLevels - 1 );
		for( int row = 0; row < kMaskSize; row++ )
		{
			for( int col = 0; col < kMaskSize; col++ )
			{
				const float x = ( col + 0.5f ) / kMaskSize * 2.0f - 1.0f;
				const float y = ( row + 0.5f ) / kMaskSize * 2.0f - 1.0f;
				const float sharp = scope_math::MaskAlpha( x, y, kMaskFeather );
				const float blur = featherBlur > 0.0f ? scope_math::BlurredMaskAlpha( x, y, kMaskFeather, featherBlur ) : sharp;
				byte *m = &mask[( row * kMaskSize + col ) * 4];
				m[0] = m[1] = m[2] = 0;
				m[3] = scope_math::BlendBlurredAlpha( (byte)( sharp + 0.5f ), (byte)( blur + 0.5f ), t );
				if( m[3] < minMask && sharp >= 255.0f )
					minMask = m[3];
			}
		}
		char name[32];
		MaskName( level, name, sizeof( name ));
		g_s.hMask[level] = CREATE_TEXTURE( name, kMaskSize, kMaskSize, mask, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
	}
	g_s.minMask = minMask;
	g_s.bakedTap = tapPx;
	g_s.texturesBuilt = true;
}

// P12q: the reticle of one weapon (its row's sprite), baked lazily into a cache slot; a missing or undecodable sprite leaves the slot with no
// texture (no reticle). Returns the slot for this weapon.
ReticleSet &EnsureReticle( const tf_scope::ScopeDef *scope, float tapPx )
{
	int ids[kMaxReticles];
	unsigned last[kMaxReticles];
	for( int i = 0; i < kMaxReticles; i++ )
	{
		ids[i] = g_s.reticle[i].weaponId;
		last[i] = g_s.reticle[i].lastUse;
	}
	ReticleSet &r = g_s.reticle[scope_math::PickReticleSlot( ids, last, kMaxReticles, scope->weaponId )];
	r.lastUse = g_s.drawCounter;
	if( r.weaponId == scope->weaponId && r.tap == tapPx && ( !r.made || ReticleLive( r )))
		return r;

	FreeReticle( r );
	r.weaponId = scope->weaponId;
	r.tap = tapPx;

	const float sigmaFrac = scope_math::SigmaFraction( tapPx );
	int minReticle = 255;	// the least alpha of a pixel that is opaque when sharp, over all levels (logged: the opacity floor)
	// the reticle: the first frame of the sprite. P12v (human 2026-11-30): the reticle is never blurred, so only the sharp copy (level 0) is baked
	// and DrawOverlay draws it whatever the mask level; the rest of the overlay (the round mask) keeps its blur levels
	int len = 0;
	byte *file = (byte *)LOAD_FILE( (char *)scope->reticleSprite, &len );
	if( !file )
	{
		ALERT( at_aiconsole, "TFSCOPE reticle sprite %s is missing (no reticle)\n", scope->reticleSprite );
	}
	else
	{
		static byte alpha[kReticleMax * kReticleMax];
		static byte rgba[kReticleMax * kReticleMax * 4];
		int w = 0, h = 0;
		if( scope_math::DecodeSpriteAlpha( file, len, alpha, (int)sizeof( alpha ), w, h ))
		{
			for( int i = 0; i < w * h; i++ )
			{
				rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255;
				rgba[i * 4 + 3] = alpha[i];
				if( alpha[i] == 255 && rgba[i * 4 + 3] < minReticle )
					minReticle = rgba[i * 4 + 3];
			}
			char name[40];
			ReticleName( scope->weaponId, scope_math::ReticleLevel( 0 ), name, sizeof( name ));
			r.h[scope_math::ReticleLevel( 0 )] = CREATE_TEXTURE( name, w, h, rgba, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
			r.made = r.h[scope_math::ReticleLevel( 0 )].Initialized();
		}
		else
			ALERT( at_aiconsole, "TFSCOPE reticle sprite %s could not be decoded\n", scope->reticleSprite );
		FREE_FILE( file );
	}

	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::FindById( scope->weaponId );
	ALERT( at_aiconsole, "TFSCOPE baked w=%s tap=%.2f sigma=%.2f px at 1080 reticle=%d min_alpha_surround=%.3f min_alpha_reticle=%.3f floor=%.2f\n", entry ? entry->code : "?",
		tapPx, sigmaFrac * 1080.0f, r.h[0].Initialized() ? 1 : 0, g_s.minMask / 255.0f, r.h[0].Initialized() ? minReticle / 255.0f : 1.0f, scope_math::kMinOpacity );
	return r;
}

inline void V( float x, float y, float u, float v )
{
	gEngfuncs.pTriAPI->TexCoord2f( u, v );
	gEngfuncs.pTriAPI->Vertex3f( x, y, 0.0f );
}

// a solid black rectangle from a corner texel of the mask (needs the mask bound)
void SolidRect( float x0, float y0, float x1, float y1 )
{
	if( x1 <= x0 || y1 <= y0 )
		return;
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	V( x0, y0, kSolidU, kSolidV );
	V( x1, y0, kSolidU, kSolidV );
	V( x1, y1, kSolidU, kSolidV );
	V( x0, y1, kSolidU, kSolidV );
	gEngfuncs.pTriAPI->End();
}

bool CurrentSteady( void )
{
	tf_accuracy::Movement mv;
	if( TF_GetViewMovement( mv ))
		return tf_scope::IsSteady( mv );

	LocalAccuracySample s;
	if( GetLocalAccuracySample( s ) && s.valid )
		return tf_scope::IsSteady( s.movement );

	return true;	// no valid sample: no blur
}
}

int CHudSniperScope::Init( void )
{
#ifdef TF_DEV_TESTS
	g_s.cDevBlur = CVAR_REGISTER( "tf_dev_scope_blur", "-1", FCVAR_CLIENTDLL );
	TF_Scope_RegisterSelfTest();
	TF_StudioBlend_RegisterSelfTest();
#endif
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudSniperScope::VidInit( void )
{
	FreeAllTex();	// GL textures are freed by a video restart: rebuilt on the first draw
	g_s.blurAmount = 0.0f;
	g_s.prevTime = 0.0;
	tf_delayed_shells::Clear();	// no shell survives a map change
	return 1;
}

void CHudSniperScope::Think( void )
{
	// the scope state: nothing here reads hud_draw, crosshair, gl_posteffects or any other display setting
	const bool observing = gHUD.m_fPlayerDead || ( gHUD.m_iLocalFlags & ( FL_SPECTATOR | FL_PROXY )) || gHUD.m_iObserverMode != 0;
	tf_killcam_client::ReplayZoom rz = {};
	const bool replay = tf_killcam_client::CurrentZoom( rz );	// P15cc.4: a kill cam shows the scope state of its killer
	if( replay )
	{
		g_s.scope = tf_scope::ScopeFor( rz.weaponId, (tf_weapon_attach::ItemId)rz.attach );	// P15db.5: an ACOG gun shows the AUG A3's scope
		g_s.active = tf_killcam::ReplayScoped( rz.weaponId, rz.fov, rz.attach );
	}
	else
	{
		g_s.scope = tf_scope::ScopeFor( gHUD.m_iCurWeaponId, tf_attach_client::ViewItem());
		g_s.active = g_s.scope && gHUD.m_zoomMode && !observing && !CL_IsDead() && !gHUD.m_iIntermission;
	}

	const double now = gEngfuncs.GetClientTime();
	const float dt = g_s.prevTime > 0.0 ? (float)( now - g_s.prevTime ) : 0.0f;
	g_s.prevTime = now;

	tf_accuracy::Movement rmv;
	rmv.onGround = rz.onGround; rmv.ducking = rz.ducking; rmv.speed2D = rz.speed2D;
	const bool steady = g_s.active ? ( replay ? tf_scope::IsSteady( rmv ) : CurrentSteady()) : true;
	g_s.blurAmount = scope_math::StepBlurAmount( g_s.blurAmount, g_s.active, steady, dt, tf_scope::kBlurFadeTime );

	if( g_s.active && ( (int)steady != g_s.lastSteady ))
		ALERT( at_aiconsole, "TFSCOPE blur steady=%d amount=%.3f\n", steady ? 1 : 0, g_s.blurAmount );
	g_s.lastSteady = g_s.active ? (int)steady : -1;
	g_s.steady = steady;
}

bool TF_ScopeOverlayActive( void )
{
	return g_s.active;
}

bool TF_ScopeHidesViewModel( void )
{
	const bool hide = g_s.active && g_s.scope && g_s.scope->hideViewModelZoomed;
	if( (int)hide != g_s.lastViewModelHidden )
	{
		g_s.lastViewModelHidden = (int)hide;
		ALERT( at_aiconsole, "TFSCOPE viewmodel hidden=%d\n", hide ? 1 : 0 );
	}
	return hide;
}

bool HUD_SniperScopeActive( void ) { return g_s.active; }	// P15ca.20

void CHudSniperScope::DrawOverlay( float flTime )
{
	if( !g_s.active || ScreenWidth <= 0 || ScreenHeight <= 0 )
		return;

	const float tap = TapPx( g_s.scope );
	g_s.drawCounter++;
	if( !g_s.texturesBuilt || tap != g_s.bakedTap || !MasksLive( ))
		BakeMask( tap );
	ReticleSet &reticle = EnsureReticle( g_s.scope, tap );

	const int level = scope_math::BlurLevel( g_s.blurAmount );
	static int s_lastLevel = -1;
	if( level != s_lastLevel )
	{
		s_lastLevel = level;
		ALERT( at_aiconsole, "TFSCOPE overlay level=%d amount=%.2f floor=%.2f\n", level, g_s.blurAmount, scope_math::kMinOpacity );
	}
	const scope_math::Layout lay = scope_math::ComputeLayout( ScreenWidth, ScreenHeight );
	const float W = (float)ScreenWidth, H = (float)ScreenHeight;

	if( !g_s.hMask[level].Initialized( ))
	{
		// no mask texture: the black bars only (the square stays clear)
		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
		gEngfuncs.pTriAPI->CullFace( TRI_NONE );
		gEngfuncs.pTriAPI->Color4f( 0.0f, 0.0f, 0.0f, 1.0f );
		gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		V( 0, 0, 0, 0 ); V( lay.left, 0, 0, 0 ); V( lay.left, H, 0, 0 ); V( 0, H, 0, 0 );
		V( lay.right, 0, 0, 0 ); V( W, 0, 0, 0 ); V( W, H, 0, 0 ); V( lay.right, H, 0, 0 );
		gEngfuncs.pTriAPI->End();
		return;
	}

	GL_Bind( 0, g_s.hMask[level] );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4f( 0.0f, 0.0f, 0.0f, 1.0f );	// black; the alpha comes from the mask texture

	// the round view: the mask over the square
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	V( lay.left, 0.0f, 0.0f, 0.0f );
	V( lay.right, 0.0f, 1.0f, 0.0f );
	V( lay.right, H, 1.0f, 1.0f );
	V( lay.left, H, 0.0f, 1.0f );
	gEngfuncs.pTriAPI->End();

	// the black bars left and right of the square
	SolidRect( 0.0f, 0.0f, lay.left, H );
	SolidRect( lay.right, 0.0f, W, H );

	// the reticle: a square the size of the scope square, centred, black
	const int reticleLevel = scope_math::ReticleLevel( level );	// P12v: always the sharp copy
	if( reticle.h[reticleLevel].Initialized( ))
	{
		const float s = scope_math::CrosshairSize( ScreenHeight ) * 0.5f;
		GL_Bind( 0, reticle.h[reticleLevel] );
		gEngfuncs.pTriAPI->Color4f( 0.0f, 0.0f, 0.0f, 1.0f );
		gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		V( lay.cx - s, lay.cy - s, 0.0f, 0.0f );
		V( lay.cx + s, lay.cy - s, 1.0f, 0.0f );
		V( lay.cx + s, lay.cy + s, 1.0f, 1.0f );
		V( lay.cx - s, lay.cy + s, 0.0f, 1.0f );
		gEngfuncs.pTriAPI->End();
	}
}

#ifdef TF_DEV_TESTS
// P15ca.19: test-build hooks of tf_hud_texture_selftest
void TF_Scope_TestEnsure( void )
{
	if( !g_s.texturesBuilt || !MasksLive( ))
		BakeMask( g_s.bakedTap > 0.0f ? g_s.bakedTap : scope_math::kReferenceTapPx );
}
void TF_Scope_TestEngineFree( int *slots, int maxSlots, int *count )
{
	for( int i = 0; i < scope_math::kBlurLevels; i++ )
	{
		if( !g_s.hMask[i].Initialized( )) continue;
		if( *count < maxSlots ) slots[( *count )++] = (int)g_s.hMask[i].ToInt();
		TextureHandle copy = g_s.hMask[i];
		FREE_TEXTURE( copy );
	}
}
int TF_Scope_TestAudit( int *live )
{
	int bad = 0, ok = 0;
	for( int i = 0; i < scope_math::kBlurLevels; i++ )
	{
		if( !g_s.hMask[i].Initialized( )) continue;
		char name[32];
		MaskName( i, name, sizeof( name ));
		if( !strcmp( tf_tex::SlotName( g_s.hMask[i] ), name )) ok++; else bad++;
	}
	if( live ) *live = ok;
	return bad;
}
#endif
