/*
tf_hud_texture_selftest.cpp - Tactical Force P15ca.19: the HUD texture ownership self-test (console command tf_hud_texture_selftest)
Compiled only when TF_DEV_TESTS is defined (never in real builds). A HUD element must free only a texture it still owns: the engine frees client
textures on a map change and reuses the slots, so a handle kept across it can name another texture.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "enginecallback.h"
#include "tf_owned_texture.h"
#include <string.h>
#include <stdio.h>

void TF_Crosshair_TestBake( int baseAlpha );
void TF_Crosshair_TestVidInit( void );
int TF_Crosshair_TestSlot( int i );
int TF_Crosshair_TestAudit( void );
void TF_Crosshair_TestEnsure( void );
void TF_Crosshair_TestEngineFree( int *slots, int maxSlots, int *count );
void TF_HudPanels_TestEnsure( void );
void TF_HudPanels_TestEngineFree( int *slots, int maxSlots, int *count );
int TF_HudPanels_TestAudit( int *live );
void TF_Scope_TestEnsure( void );
void TF_Scope_TestEngineFree( int *slots, int maxSlots, int *count );
int TF_Scope_TestAudit( int *live );
void TF_Minimap_TestEnsure( void );
void TF_Minimap_TestEngineFree( int *slots, int maxSlots, int *count );
int TF_Minimap_TestAudit( int *live );

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

const byte kPx[8] = { 255, 255, 255, 0, 255, 255, 255, 255 };

TextureHandle Make( const char *name )
{
	return CREATE_TEXTURE( name, 2, 1, kPx, TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA );
}

bool Named( const TextureHandle &h, const char *name )
{
	return h.Initialized() && !strcmp( GET_TEXTURE_NAME( (unsigned int)h.ToInt( )), name );
}

// FREE_TEXTURE( h ) must leave the caller's handle empty (it took the handle by value, so a freed handle stayed set and was freed again)
void TestFreeTextureNullsHandle( void )
{
	TextureHandle h = Make( "*tftest_free" );
	const bool made = h.Initialized();
	FREE_TEXTURE( h );
	Check( made && !h.Initialized(), "P15ca.19 FREE_TEXTURE( h ) leaves the handle empty" );
}

// the map change: the crosshair frees its 12 textures (VidInit), the engine reuses the slots for the new map, the crosshair bakes again
void TestCrosshairVidInitNoDoubleFree( void )
{
	TF_Crosshair_TestBake( 130 );
	int slot[12];
	for( int i = 0; i < 12; i++ ) slot[i] = TF_Crosshair_TestSlot( i );

	TF_Crosshair_TestVidInit();	// the map change

	TextureHandle victim[64];
	char name[64][32];
	int hit = -1;
	for( int i = 0; i < 64 && hit < 0; i++ )
	{
		snprintf( name[i], sizeof( name[i] ), "*tftest_victim%d", i );
		victim[i] = Make( name[i] );
		for( int k = 0; k < 12; k++ )
			if( victim[i].ToInt() == slot[k] ) hit = i;
	}
	gEngfuncs.Con_Printf( "TFTEXTEST victim %d took crosshair slot %d\n", hit, hit >= 0 ? (int)victim[hit].ToInt() : 0 );

	TF_Crosshair_TestBake( 130 );	// the first crosshair draw on the new map
	const bool alive = hit >= 0 && Named( victim[hit], name[hit] );
	const int bad = TF_Crosshair_TestAudit();

	for( int i = 0; i < 64 && victim[i].Initialized(); i++ )
		if( Named( victim[i], name[i] ))
			FREE_TEXTURE( victim[i] );
	TF_Crosshair_TestVidInit();

	Check( hit >= 0, "P15ca.19 a texture of the new map takes a freed crosshair slot (the test forces the reuse)" );
	Check( alive, "P15ca.19 the crosshair bake after a map change does not free another texture (the victim keeps its name)" );
	Check( bad == 0, "P15ca.19 every crosshair handle names its own texture after the bake" );
}

// tf_tex::Valid / Release / Create semantics: a slot another texture took is never freed and the owner finds out
void TestOwnedDetectsStolenSlot( void )
{
	TextureHandle mine = Make( "*tftest_own" );
	Check( tf_tex::Valid( mine, "*tftest_own", "selftest" ), "P15ca.19 Valid: a fresh texture is valid under its name" );
	Check( !tf_tex::Valid( mine, "*tftest_other", "selftest" ) && !mine.Initialized(), "P15ca.19 Valid: another name is stale, logged and the handle nulled" );
	TextureHandle none;
	Check( !tf_tex::Valid( none, "*tftest_own", "selftest" ), "P15ca.19 Valid: an empty handle is not valid (and is not logged)" );

	mine = Make( "*tftest_own" );
	TextureHandle raw = mine;
	FREE_TEXTURE( raw );	// the engine frees it (a map change): `mine` keeps the stale handle
	const int stale0 = tf_tex::StaleCount();
	Check( !tf_tex::Valid( mine, "*tftest_own", "selftest" ) && !mine.Initialized() && tf_tex::StaleCount() == stale0, "P15ca.19 Valid: a slot the engine freed is silently invalid (no stale log)" );

	mine = Make( "*tftest_own" );
	raw = mine;
	FREE_TEXTURE( raw );
	TextureHandle thief = Make( "*tftest_thief" );
	const bool took = thief.Initialized() && thief.ToInt() == mine.ToInt();
	const int stale1 = tf_tex::StaleCount();
	tf_tex::Release( mine, "*tftest_own", "selftest" );	// must NOT free the thief
	Check( took, "P15ca.19 the engine gives the freed slot to the next texture (the test forces the reuse)" );
	Check( Named( thief, "*tftest_thief" ), "P15ca.19 Release: a slot another texture took is not freed" );
	Check( !mine.Initialized() && tf_tex::StaleCount() == stale1 + 1, "P15ca.19 Release: the stale handle is nulled and counted once" );

	TextureHandle own2 = Make( "*tftest_own2" );
	tf_tex::Release( own2, "*tftest_own2", "selftest" );
	TextureHandle probe = Make( "*tftest_probe" );
	Check( !own2.Initialized() && probe.ToInt() > 0, "P15ca.19 Release: an owned texture is freed and the handle nulled" );
	tf_tex::Release( own2, "*tftest_own2", "selftest" );	// an empty handle: nothing happens
	Check( !own2.Initialized() && Named( probe, "*tftest_probe" ), "P15ca.19 Release: an empty handle is a no-op" );
	if( Named( probe, "*tftest_probe" )) FREE_TEXTURE( probe );
	if( Named( thief, "*tftest_thief" )) FREE_TEXTURE( thief );
}

// the whole HUD: a map change frees every HUD texture in the engine and the next map's textures take the slots; the HUD's own redraw path
// rebuilds what it lost and never frees or draws a texture that is now someone else's
void TestHudOwnersAfterMapChange( void )
{
	for( int round = 0; round < 2; round++ )
	{
		TF_HudPanels_TestEnsure();
		TF_Scope_TestEnsure();
		TF_Minimap_TestEnsure();
		TF_Crosshair_TestEnsure();

		static int slots[512];
		int n = 0;
		TF_HudPanels_TestEngineFree( slots, 512, &n );
		TF_Scope_TestEngineFree( slots, 512, &n );
		TF_Minimap_TestEngineFree( slots, 512, &n );
		TF_Crosshair_TestEngineFree( slots, 512, &n );

		// the new map's textures take the freed slots
		static TextureHandle thief[512];
		static char tname[512][32];
		int took = 0, made = 0;
		for( int i = 0; i < 512 && took < n; i++ )
		{
			snprintf( tname[i], sizeof( tname[i] ), "*tftest_map%d", i );
			thief[i] = Make( tname[i] );
			made++;
			for( int k = 0; k < n; k++ )
				if( thief[i].ToInt() == slots[k] ) { took++; break; }
		}

		// the redraw path of every element
		TF_HudPanels_TestEnsure();
		TF_Scope_TestEnsure();
		TF_Minimap_TestEnsure();
		TF_Crosshair_TestEnsure();

		bool intact = true;
		for( int i = 0; i < made; i++ )
			intact = Named( thief[i], tname[i] ) && intact;
		int liveP = 0, liveS = 0, liveM = 0;
		const int bad = TF_HudPanels_TestAudit( &liveP ) + TF_Scope_TestAudit( &liveS ) + TF_Minimap_TestAudit( &liveM ) + TF_Crosshair_TestAudit();
		gEngfuncs.Con_Printf( "TFTEXTEST round %d freed %d slots, the map took %d, panels live %d scope live %d minimap live %d\n", round, n, took, liveP, liveS, liveM );

		for( int i = 0; i < made; i++ )
			if( Named( thief[i], tname[i] )) FREE_TEXTURE( thief[i] );

		Check( n > 0 && took == n, "P15ca.19 the next map's textures take every freed HUD slot (the test forces the reuse)" );
		Check( intact, "P15ca.19 after the HUD redraw path every texture of the next map keeps its name (the HUD freed none of them)" );
		Check( bad == 0 && liveP > 0 && liveS > 0 && liveM == 7, "P15ca.19 after the HUD redraw path every HUD handle names its own texture (rebuilt, never a taken slot)" );
	}
	TF_Crosshair_TestVidInit();
}

void HudTextureSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestFreeTextureNullsHandle();
	TestCrosshairVidInitNoDoubleFree();
	TestOwnedDetectsStolenSlot();
	TestHudOwnersAfterMapChange();
	gEngfuncs.Con_Printf( "tf_hud_texture_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_HudTexture_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_hud_texture_selftest", HudTextureSelfTest_f );
}

#endif // TF_DEV_TESTS
