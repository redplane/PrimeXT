/*
tf_gore_selftest.cpp - tf_gore_selftest console command (Tactical Force P15bp.1)
Compiled only when TF_DEV_TESTS is defined. Exercises the pure no-blood / no-gibs rule of game_shared/tf_gore.h, and (in a map) checks that the
client holds no gib model or blood sprite and that its decal code refuses a blood decal.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "render/gl_studio.h"
#include "tf_gore.h"
#include <math.h>
#include <string.h>

using namespace tf_gore;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestRule( void )
{
	Check( !kBlood && !kGibs, "gore: kBlood and kGibs are false (no setting)" );
	Check( !ShowBlood( true ) && !ShowBlood( false ), "gore: ShowBlood is false for a bleeder and a non-bleeder" );
	Check( !AllowGib(), "gore: AllowGib is false" );
}

void TestStockWouldGib( void )
{
	Check( StockWouldGib( kGibNormal, -31.0f, -30.0f ), "stock gib: normal at -31 (gib health -30) gibs" );
	Check( !StockWouldGib( kGibNormal, -30.0f, -30.0f ), "stock gib: normal at -30 does not gib" );
	Check( !StockWouldGib( kGibNormal, -29.0f, -30.0f ), "stock gib: normal at -29 does not gib" );
	Check( !StockWouldGib( kGibNever, -1000.0f, -30.0f ), "stock gib: never at -1000 does not gib" );
	Check( StockWouldGib( kGibAlways, 100.0f, -30.0f ), "stock gib: always at 100 gibs" );
	Check( !StockWouldGib( 7, -1000.0f, -30.0f ), "stock gib: an unknown iGib does not gib" );
	Check( !StockWouldGib( kGibNormal, NAN, -30.0f ), "stock gib: NaN health does not gib" );
}

void TestIsBloodDecal( void )
{
	static const char *const yes[] = { "redblood", "yellowblood", "bodyhurt_red", "bodyhurt_yellow", "redblood@blood1", "{blood3", "yblood6", "{yblood1", "blood2", "REDBLOOD" };
	for( const char *n : yes )
	{
		char buf[96];
		sprintf_s( buf, sizeof( buf ), "blood decal: '%s' is a blood decal", n );
		Check( IsBloodDecal( n ), buf );
	}
	static const char *const no[] = { "shot", "shot_glass", "bodyhurt", "blood", "{blood7", "{blood0", "scorch", "" };
	for( const char *n : no )
	{
		char buf[96];
		sprintf_s( buf, sizeof( buf ), "blood decal: '%s' is not a blood decal", n );
		Check( !IsBloodDecal( n ), buf );
	}
	Check( !IsBloodDecal( nullptr ), "blood decal: NULL is not a blood decal" );
}

void TestIsGoreModel( void )
{
	Check( GoreModelCount() == 8 && GoreModelAt( 0 ) && !GoreModelAt( -1 ) && !GoreModelAt( 8 ), "gore models: 8 listed, out of range -> NULL" );
	bool all = true;
	for( int i = 0; i < GoreModelCount(); i++ ) all = all && IsGoreModel( GoreModelAt( i ));
	Check( all, "gore models: every listed path is a gore model" );
	Check( IsGoreModel( "MODELS\\HGIBS.MDL" ), "gore models: case and backslash are normalised" );
	Check( !IsGoreModel( "models/woodgibs.mdl" ) && !IsGoreModel( "models/metalplategibs.mdl" ) && !IsGoreModel( "models/glassgibs.mdl" ), "gore models: wood, metal and glass debris are not gore" );
	Check( !IsGoreModel( "models/weapons/ak-47/p_ak-47.mdl" ) && !IsGoreModel( nullptr ) && !IsGoreModel( "" ), "gore models: a weapon model, NULL and empty are not gore" );
}

void TestKindName( void )
{
	bool all = true;
	for( int k = 0; k < (int)Kind::Count; k++ ) all = all && strcmp( KindName( (Kind)k ), "?" ) != 0;
	Check( all && !strcmp( KindName( Kind::Count ), "?" ) && !strcmp( KindName( Kind::BodyDecal ), "BodyDecal" ), "kind names: every kind has a name, Count is '?'" );
}

// in a map: the client's model list holds no gore model, and the decal code refuses a blood decal
void TestLoadedMap( void )
{
	if( !IEngineStudio.GetModelByIndex( 1 ))
	{
		gEngfuncs.Con_Printf( "SKIP gore: not in a map (the client model and decal checks need one)\n" );
		return;
	}
	int count = 0;
	bool anyGore = false;
	for( int i = 1; i < 4096; i++ )
	{
		model_t *mod = IEngineStudio.GetModelByIndex( i );
		if( !mod ) continue;
		count++;
		if( IsGoreModel( mod->name ))
		{
			anyGore = true;
			gEngfuncs.Con_Printf( "gore: %s is in the client's model list\n", mod->name );
		}
	}
	Check( count > 0 && !anyGore, "gore: the client's model list holds no gib model and no blood sprite" );

	ResetCounters();
	CreateDecal( Vector( 0, 0, 0 ), Vector( 0, 0, 1 ), 0.0f, "redblood" );
	CreateDecal( Vector( 0, 0, 0 ), Vector( 0, 0, 1 ), 0.0f, "yellowblood" );
	Check( Refused( Kind::ClientDecal ) == 2, "gore: CreateDecal refuses redblood and yellowblood (counted)" );
	pmtrace_t tr;
	memset( &tr, 0, sizeof( tr ));
	g_StudioRenderer.StudioDecalShoot( &tr, "bodyhurt_red", true );
	g_StudioRenderer.StudioDecalShoot( Vector( 0, 0, 1 ), Vector( 0, 0, 0 ), "redblood", nullptr, 0, nullptr );
	Check( Refused( Kind::ClientDecal ) == 4, "gore: StudioDecalShoot refuses bodyhurt_red and redblood (both overloads, counted)" );
	CreateDecal( Vector( 0, 0, 0 ), Vector( 0, 0, 1 ), 0.0f, "shot" );
	Check( Refused( Kind::ClientDecal ) == 4, "gore: a plain 'shot' decal is not refused (the guard is not a blanket refusal)" );
}

void GoreSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestRule();
	TestStockWouldGib();
	TestIsBloodDecal();
	TestIsGoreModel();
	TestKindName();
	TestLoadedMap();
	gEngfuncs.Con_Printf( "tf_gore_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Gore_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_gore_selftest", GoreSelfTest_f );
}

#endif // TF_DEV_TESTS
