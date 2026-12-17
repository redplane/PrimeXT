/*
tf_material_selftest.cpp - tf_material_selftest console command (Tactical Force P15ca.5)
Compiled only when TF_DEV_TESTS is defined. Every sound the loaded material table (scripts/materials.def) and the built-in fallback material name
must exist in the install, and the old pstep_* / concrete4 names must never come back.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "material.h"
#include <string.h>
#include <stdio.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool SoundExists( const char *name )
{
	char path[256];
	int len = 0;
	snprintf( path, sizeof( path ), "sound/%s", name );
	byte *file = gEngfuncs.COM_LoadFile( path, 5, &len );
	if( !file ) return false;
	gEngfuncs.COM_FreeFile( file );
	return true;
}

// checks every sound of one material; returns true when all exist and none is a removed name
bool MaterialOk( const matdef_t *mat, const char *label )
{
	bool ok = true;
	for( int pass = 0; pass < 2; pass++ )
	{
		const char *const *list = pass ? mat->step_sounds : mat->impact_sounds;
		for( int i = 0; i < MAX_MAT_SOUNDS && list[i]; i++ )
		{
			if( strstr( list[i], "materials/pstep_" ) || strstr( list[i], "debris/concrete4" ) || strstr( list[i], "pl_beton" ))
			{
				gEngfuncs.Con_Printf( "  %s: removed name %s\n", label, list[i] );
				ok = false;
			}
			else if( !SoundExists( list[i] ))
			{
				gEngfuncs.Con_Printf( "  %s: missing sound/%s\n", label, list[i] );
				ok = false;
			}
		}
	}
	return ok;
}

void MaterialSelfTest_f( void )
{
	g_passed = g_failed = 0;

	const int count = COM_MatdefCount();
	Check( count > 0, "P15ca.5 the material table is loaded" );
	for( int i = 0; i < count; i++ )
	{
		const matdef_t *mat = COM_MatdefAt( i );
		char name[96];
		snprintf( name, sizeof( name ), "P15ca.5 material '%s': every impact and step sound exists", mat->name );
		Check( MaterialOk( mat, mat->name ), name );
	}
	Check( MaterialOk( COM_CreateDefaultMatdef(), "fallback" ), "P15ca.5 the built-in fallback material: every sound exists" );

	const matdef_t *def = COM_FindMatdef( "default" );
	const matdef_t *wood = COM_FindMatdef( "wood" );
	Check( def && def->step_sounds[0] && !strcmp( def->step_sounds[0], "player/pl_step1.wav" ) && !def->step_sounds[4], "P15ca.5 default material steps: pl_step1-4" );
	Check( wood && wood->step_sounds[0] && !strcmp( wood->step_sounds[0], "player/pl_step1.wav" ) && !wood->step_sounds[4], "P15ca.5 wood material steps: pl_step1-4" );
	Check( def && def->impact_sounds[2] && !def->impact_sounds[3], "P15ca.5 default material impacts: concrete1-3" );

	gEngfuncs.Con_Printf( "tf_material_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Material_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_material_selftest", MaterialSelfTest_f );
}

#endif // TF_DEV_TESTS
