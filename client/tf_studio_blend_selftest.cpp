/*
tf_studio_blend_selftest.cpp - tf_studio_blend_selftest console command (Tactical Force P14j)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Exercises the pure studio draw class rule
and, when installed, the texture flags of models/npc/blackops/blackops.mdl.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "studio.h"
#include "tf_studio_blend.h"
#include "render/tf_load_entity.h"
#include "render/tf_instance_handle.h"
#include <string.h>

using tf_studio_blend::DrawClass;
using tf_studio_blend::Classify;

static int g_passed, g_failed, g_skipped;

static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static void TestStudioBlendClassify( void )
{
	static_assert( tf_studio_blend::kFlagAdditive == STUDIO_NF_ADDITIVE, "additive bit" );
	static_assert( tf_studio_blend::kFlagMasked == STUDIO_NF_MASKED, "masked bit" );
	static_assert( tf_studio_blend::kFlagAlphaToCoverage == STUDIO_NF_ALPHATOCOVERAGE, "a2c bit" );

	Check( Classify( 0, false, false ) == DrawClass::Opaque, "P14j none, no alpha -> Opaque" );
	Check( Classify( 0, true, false ) == DrawClass::Opaque, "P14j none, alpha -> Opaque" );
	Check( Classify( STUDIO_NF_FLATSHADE | STUDIO_NF_CHROME | STUDIO_NF_FULLBRIGHT, false, false ) == DrawClass::Opaque, "P14j flat/chrome/fullbright alone -> Opaque" );
	Check( Classify( STUDIO_NF_ADDITIVE, false, false ) == DrawClass::Additive, "P14j additive, no alpha -> Additive" );
	Check( Classify( STUDIO_NF_ADDITIVE, true, false ) == DrawClass::AlphaBlend, "P14j additive + alpha -> AlphaBlend (external texture path)" );
	Check( Classify( STUDIO_NF_ADDITIVE, true, true ) == DrawClass::Opaque, "P14j additive + alpha + a2c -> Opaque (a2c path)" );
	Check( Classify( STUDIO_NF_ADDITIVE | STUDIO_NF_FULLBRIGHT, false, false ) == DrawClass::Additive, "P14j additive + fullbright -> Additive" );
	Check( Classify( STUDIO_NF_ADDITIVE | STUDIO_NF_CHROME | STUDIO_NF_FLATSHADE, false, false ) == DrawClass::Additive, "P14j additive + chrome -> Additive" );
	Check( Classify( STUDIO_NF_MASKED, false, false ) == DrawClass::AlphaTest, "P14j masked, no alpha -> AlphaTest" );
	Check( Classify( STUDIO_NF_MASKED, true, false ) == DrawClass::AlphaBlend, "P14j masked + alpha -> AlphaBlend (current path)" );
	Check( Classify( STUDIO_NF_MASKED, true, true ) == DrawClass::Opaque, "P14j masked + alpha + a2c -> Opaque (a2c path)" );
	Check( Classify( STUDIO_NF_MASKED | STUDIO_NF_ADDITIVE, false, false ) == DrawClass::Additive, "P14j masked + additive, no alpha -> Additive" );

	Check( tf_studio_blend::CastsShadow( DrawClass::Opaque ) && tf_studio_blend::CastsShadow( DrawClass::AlphaTest ) && tf_studio_blend::CastsShadow( DrawClass::AlphaBlend ), "P14j Opaque, AlphaTest, AlphaBlend cast a shadow" );
	Check( !tf_studio_blend::CastsShadow( DrawClass::Additive ), "P14j Additive casts no shadow" );
	Check( tf_studio_blend::InTransList( DrawClass::AlphaBlend ) && tf_studio_blend::InTransList( DrawClass::Additive ), "P14j AlphaBlend and Additive are in the trans list" );
	Check( !tf_studio_blend::InTransList( DrawClass::Opaque ) && !tf_studio_blend::InTransList( DrawClass::AlphaTest ), "P14j Opaque and AlphaTest are not in the trans list" );
}

static bool IsOneOf( const char *name, const char *const *list, int n )
{
	// texture names in the model carry the extension ("Laser_beam.bmp")
	char base[64];
	Q_strncpy( base, name, sizeof( base ));
	char *dot = strrchr( base, 46 );
	if( dot ) *dot = 0;
	for( int i = 0; i < n; i++ )
		if( !Q_stricmp( base, list[i] )) return true;
	return false;
}

// P15ck.1: a faded model never hides what is behind it; an opaque model and a wall still do
static void TestWritesDepthInTransPass( void )
{
	using tf_studio_blend::WritesDepthInTransPass;
	static_assert( tf_studio_blend::kRenderTransColor == kRenderTransColor, "const.h kRenderTransColor" );
	static_assert( tf_studio_blend::kRenderTransTexture == kRenderTransTexture, "const.h kRenderTransTexture" );

	Check( !WritesDepthInTransPass( kRenderTransTexture, 13, DrawClass::Opaque ), "P15ck.1 a ghost at 13 (5 %) writes no depth" );
	Check( !WritesDepthInTransPass( kRenderTransTexture, 26, DrawClass::AlphaBlend ), "P15ck.1 a ghost at 26, alpha-blended texture, writes no depth" );
	Check( !WritesDepthInTransPass( kRenderTransTexture, 102, DrawClass::Opaque ), "P15ck.1 a ghost at 102 (40 %) writes no depth" );
	Check( !WritesDepthInTransPass( kRenderTransTexture, 254, DrawClass::Opaque ), "P15ck.1 254 is still faded" );
	Check( !WritesDepthInTransPass( kRenderTransColor, 100, DrawClass::Opaque ), "P15ck.1 a faded TransColor model writes no depth" );
	Check( WritesDepthInTransPass( kRenderTransTexture, 255, DrawClass::Opaque ), "P15ck.1 full opacity behaves as opaque" );
	Check( WritesDepthInTransPass( kRenderNormal, 255, DrawClass::Opaque ), "P15ck.1 a normal opaque model writes depth" );
	Check( WritesDepthInTransPass( kRenderNormal, 0, DrawClass::Opaque ), "P15ck.1 renderamt is ignored for kRenderNormal" );
	Check( WritesDepthInTransPass( kRenderNormal, 0, DrawClass::AlphaBlend ), "P15ck.1 a normal alpha-blended mesh keeps its depth write" );
	Check( !WritesDepthInTransPass( kRenderNormal, 255, DrawClass::Additive ) && !WritesDepthInTransPass( kRenderTransTexture, 255, DrawClass::Additive )
		&& !WritesDepthInTransPass( kRenderTransTexture, 10, DrawClass::Additive ), "P15ck.1 additive never writes depth (P14j)" );

	// D1.5: fog changes rgb only, so a ghost in fog keeps its own alpha (no shader change needed)
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( "glsl/forward/scene_studio_fp.glsl", 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP P15ck.1 fog shader check: glsl/forward/scene_studio_fp.glsl cannot be read\n" );
		return;
	}
	const char *src = (const char *)file;
	Check( strstr( src, "result.rgb = CalculateFog(" ) != NULL && strstr( src, "result = CalculateFog(" ) == NULL && strstr( src, "result.a = CalculateFog(" ) == NULL, "P15ck.1 fog is applied to result.rgb only (alpha untouched)" );
	gEngfuncs.COM_FreeFile( file );
}

static void TestStudioBlendBlackops( void )
{
	static const char *kPath = "models/npc/blackops/blackops.mdl";
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestStudioBlendBlackops: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPath );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)file;
	const mstudiotexture_t *tex = (const mstudiotexture_t *)( (const byte *)hdr + hdr->textureindex );
	static const char *const kAdditive[] = { "Laser_beam", "Laserfront", "Glass2", "lens", "dot2", "nvg_beam", "GlassEfect_Chrome", "Lente_Chrome", "reflection" };
	static const char *const kMust[] = { "Laser_beam", "Laserfront", "Glass2", "lens", "dot2", "nvg_beam" };
	bool additiveOk = true, opaqueOk = true;
	int found = 0;
	for( int i = 0; i < hdr->numtextures; i++ )
	{
		const DrawClass c = Classify( tex[i].flags, false, false );
		const bool want = IsOneOf( tex[i].name, kAdditive, 9 );
		if( want ) { additiveOk = additiveOk && c == DrawClass::Additive; }
		else opaqueOk = opaqueOk && c == DrawClass::Opaque;
		if( IsOneOf( tex[i].name, kMust, 6 )) found++;
	}
	Check( found == 6, "P14j blackops has Laser_beam, Laserfront, Glass2, lens, dot2, nvg_beam" );
	Check( additiveOk, "P14j blackops additive textures classify Additive with no external texture" );
	Check( opaqueOk, "P14j every other blackops texture classifies Opaque" );
	gEngfuncs.COM_FreeFile( file );
}

// P15at: client entity 0 for load-time render code
static void TestLoadEntityFallback( void )
{
	using namespace tf_load_entity;
	cl_entity_t local;
	memset( &local, 0, sizeof( local ));
	Check( WorldOrFallback( &local ) == &local, "P15at WorldOrFallback returns a non-null entity as is" );
	cl_entity_t *f = WorldOrFallback( nullptr );
	Check( f != nullptr && IsFallback( f ), "P15at WorldOrFallback( nullptr ) returns the fallback" );
	Check( f->index == 0 && f->model == nullptr, "P15at fallback has index 0 and no model" );
	Check( f->curstate.rendermode == kRenderNormal && f->curstate.effects == 0 && f->curstate.iuser1 == 0, "P15at fallback is a normal entity (no fullbright, not static)" );
	f->curstate.rendermode = kRenderTransAdd;
	f->curstate.effects = EF_FULLBRIGHT;
	f = Fallback();
	Check( f->curstate.rendermode == kRenderNormal && f->curstate.effects == 0, "P15at Fallback re-zeroes the entity on every call" );
	Check( !IsFallback( &local ) && !IsFallback( nullptr ), "P15at IsFallback false for a local entity and nullptr" );
	Check( !strcmp( SiteName( Site::Studio ), "studio" ) && !strcmp( SiteName( Site::World ), "world" ) && !strcmp( SiteName( (Site)99 ), "" ), "P15at SiteName" );

	const float saved = gEngfuncs.pfnGetCvarFloat( "tf_dev_load_fallback" );
	gEngfuncs.Cvar_SetValue( "tf_dev_load_fallback", 1.0f );
	Check( IsFallback( ForLoad( Site::Studio, "selftest.mdl" )), "P15at tf_dev_load_fallback 1 forces the fallback" );
	gEngfuncs.Cvar_SetValue( "tf_dev_load_fallback", 0.0f );
	cl_entity_t *w = GET_ENTITY( 0 );
	if( w ) Check( ForLoad( Site::Studio, "selftest.mdl" ) == w, "P15at tf_dev_load_fallback 0 with a map returns client entity 0" );
	else { Check( IsFallback( ForLoad( Site::Studio, "selftest.mdl" )), "P15at no client entities -> the fallback" ); }
	if( !w ) { g_skipped++; gEngfuncs.Con_Printf( "SKIP P15at live half of ForLoad: no map running\n" ); }
	gEngfuncs.Cvar_SetValue( "tf_dev_load_fallback", saved );
}

static void TestInstanceHandle( void )
{
	using namespace tf_instance_handle;
	int a = 0, b = 0;
	Check( Owns( 3, true, &a, &a ), "P15cg.8 a live slot set up for this entity is owned" );
	Check( !Owns( kInvalid, true, &a, &a ), "P15cg.8 the invalid handle owns nothing" );
	Check( !Owns( 3, false, &a, &a ), "P15cg.8 a handle kept across a map change (the slot is gone) is stale" );
	Check( !Owns( 0, true, &b, &a ), "P15cg.8 a zeroed cl_entity_t (handle 0) does not own the first slot, which belongs to another entity" );
	Check( !Owns( 3, true, nullptr, &a ), "P15cg.8 a slot with no entity is not owned" );
	Check( !Owns( -1, true, &a, &a ), "P15cg.8 a negative handle owns nothing" );
	// sparse list: 3 live elements out of indices {0, 5, 9} -> Count() 3, MaxElementIndex() 10: a sweep to Count() reaches only index 0 .. 2 and misses 5 and 9
	Check( SweepEnd( 3, 10 ) == 10 && SweepEnd( 0, 0 ) == 0 && SweepEnd( 4, 4 ) == 4 && SweepEnd( 5, 3 ) == 5, "P15cg.8 the sweep reaches the highest live index of a sparse list (never less than Count())" );
}

static void StudioBlendSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = 0;
	TestStudioBlendClassify();
	TestWritesDepthInTransPass();
	TestStudioBlendBlackops();
	TestLoadEntityFallback();
	TestInstanceHandle();
	gEngfuncs.Con_Printf( "tf_studio_blend_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}

void TF_StudioBlend_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_studio_blend_selftest", StudioBlendSelfTest_f );
}

#endif // TF_DEV_TESTS
