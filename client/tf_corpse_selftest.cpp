/*
tf_corpse_selftest.cpp - tf_corpse_selftest console command (Tactical Force P15o phase B)
Compiled only when TF_DEV_TESTS is defined. Exercises the pure thin-ledge corpse support functions of game_shared/npc/tf_npc_corpse.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "npc/tf_npc_corpse.h"
#include <math.h>

using namespace tf_npc;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

void Fill( float *f, float z ) { for( int i = 0; i < kCorpseSamples; i++ ) f[i] = z; }

void TestCorpseSupport( void )
{
	float f[kCorpseSamples];
	Fill( f, 100.0f );
	Check( CorpseSupported( f, 5, 100.0f ) && CorpseSupportCount( f, 5, 100.0f ) == 5, "corpse: 5 supported samples -> supported" );
	Fill( f, -9999.0f ); f[2] = 100.0f;
	Check( !CorpseSupported( f, 5, 100.0f ) && CorpseSupportCount( f, 5, 100.0f ) == 1, "corpse: the centre only (a thin pole) -> not supported" );
	Fill( f, 100.0f ); f[0] = f[1] = -9999.0f;
	Check( !CorpseSupported( f, 5, 100.0f ) && CorpseSupportCount( f, 5, 100.0f ) == 3, "corpse: both ends over air (3 of 5) -> not supported" );
	Fill( f, 100.0f ); f[0] = -9999.0f;
	Check( !CorpseSupported( f, 5, 100.0f ) && CorpseSupportCount( f, 5, 100.0f ) == 4, "corpse: one end over air (4 of 5: draped over an edge) -> not supported" );
	Fill( f, 100.0f ); f[3] = f[4] = -9999.0f;
	Check( !CorpseSupported( f, 5, 100.0f ), "corpse: a strip along the body (both cross samples over air) -> not supported" );
	Fill( f, 100.0f ); f[2] = -9999.0f;
	Check( !CorpseSupported( f, 5, 100.0f ), "corpse: the centre unsupported -> not supported" );
	Check( CorpseSampleSupported( 80.0f, 100.0f ) && !CorpseSampleSupported( 79.9f, 100.0f ), "corpse: the tolerance edge is 20 u below the rest height" );
	Check( CorpseSampleSupported( 150.0f, 100.0f ), "corpse: a floor higher than the rest height is supported (resting on it)" );
	Check( !CorpseSampleSupported( NAN, 100.0f ) && !CorpseSampleSupported( 100.0f, NAN ), "corpse: NaN samples are unsupported" );
	Fill( f, 100.0f ); f[1] = NAN;
	Check( CorpseSupportCount( f, 5, 100.0f ) == 4 && !CorpseSupported( f, 5, 100.0f ), "corpse: a NaN sample is not counted, so the body is not supported" );
	Fill( f, 100.0f );
	Check( !CorpseSupported( f, 6, 100.0f ) && !CorpseSupported( nullptr, 5, 100.0f ) && CorpseSupportCount( nullptr, 5, 100.0f ) == 0 && CorpseSupportCount( f, 0, 100.0f ) == 0, "corpse: wrong n and null -> false / 0" );
	float st[kCorpseSamples] = { 92.0f, 108.0f, 100.0f, 100.0f, 100.0f };		// a stair, 8 u steps
	Check( CorpseSupported( st, 5, 100.0f ), "corpse: a body along a stair (8 u steps) is supported" );
	float steep[kCorpseSamples] = { 81.0f, 119.0f, 100.0f, 100.0f, 100.0f };	// a steep ramp: 19 u lower at one end (inside the tolerance)
	Check( CorpseSupported( steep, 5, 100.0f ), "corpse: a steep ramp (the low end 19 u down) is supported" );
	float cliff[kCorpseSamples] = { 79.0f, 121.0f, 100.0f, 100.0f, 100.0f };	// 21 u lower: past the tolerance
	Check( !CorpseSupported( cliff, 5, 100.0f ), "corpse: a body whose end is 21 u over a drop is not supported" );
	float crate[kCorpseSamples] = { 100.0f, 100.0f, 100.0f, 100.0f, 100.0f };	// a 48 u crate top under the centre: the shifted boxes still overlap it
	Check( CorpseSupported( crate, 5, 100.0f ), "corpse: the top of a 48 u crate is supported (the head and feet may overhang)" );
	float off[2];
	CorpseLineOffset( 0, off[0], off[1] );
	Check( Near( off[0], -16.0f ) && Near( off[1], 0.0f ), "corpse: line sample 0 is 16 u behind the centre" );
	CorpseLineOffset( 4, off[0], off[1] );
	Check( Near( off[0], 0.0f ) && Near( off[1], 12.0f ), "corpse: line sample 4 is 12 u across" );
	CorpseLineOffset( 9, off[0], off[1] );
	Check( off[0] == 0.0f && off[1] == 0.0f, "corpse: an out-of-range line sample offsets 0" );
	CorpseSampleOffset( 0, off[0], off[1] );
	Check( Near( off[0], -32.0f ) && Near( off[1], 0.0f ), "corpse: sample 0 is 32 u behind the centre" );
	CorpseSampleOffset( 4, off[0], off[1] );
	Check( Near( off[0], 0.0f ) && Near( off[1], 24.0f ), "corpse: sample 4 is 24 u across" );
	CorpseSampleOffset( 9, off[0], off[1] );
	Check( off[0] == 0.0f && off[1] == 0.0f, "corpse: an out-of-range sample offsets 0" );
}

void TestCorpseSlideDir( void )
{
	float f[kCorpseSamples], dx, dy;
	Fill( f, 100.0f ); f[1] = -9999.0f;		// the +axis end over air, yaw 0 -> +x
	Check( CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ) && Near( dx, 1.0f ) && Near( dy, 0.0f ), "slide: +axis end over air, yaw 0 -> +x" );
	Check( CorpseSlideDir( f, 5, 100.0f, 90.0f, dx, dy ) && Near( dx, 0.0f, 0.001f ) && Near( dy, 1.0f ), "slide: the same at yaw 90 -> +y" );
	Check( CorpseSlideDir( f, 5, 100.0f, 180.0f, dx, dy ) && Near( dx, -1.0f ) && Near( dy, 0.0f, 0.001f ), "slide: the same at yaw 180 -> -x" );
	Fill( f, 100.0f ); f[0] = -9999.0f;
	Check( CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ) && Near( dx, -1.0f ), "slide: -axis end over air -> -x" );
	Fill( f, 100.0f ); f[4] = -9999.0f;		// the +across side
	Check( CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ) && Near( dx, 0.0f ) && Near( dy, 1.0f ), "slide: +across over air, yaw 0 -> +y" );
	Fill( f, 100.0f ); f[1] = f[4] = -9999.0f;
	Check( CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ) && dx > 0.0f && dy > 0.0f && Near( sqrtf( dx * dx + dy * dy ), 1.0f ), "slide: a diagonal overhang gives a unit diagonal" );
	Fill( f, 100.0f );
	Check( !CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ) && dx == 0.0f && dy == 0.0f, "slide: supported -> no direction" );
	Fill( f, -9999.0f ); f[2] = 100.0f;
	Check( CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ) && Near( sqrtf( dx * dx + dy * dy ), 1.0f ), "slide: the overhangs cancel out -> toward the lowest sample, a unit vector" );
	Fill( f, 100.0f ); f[2] = -9999.0f;
	Check( !CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ), "slide: only the centre unsupported -> no direction" );
	Fill( f, 100.0f ); f[0] = -50.0f; f[1] = -900.0f;
	Check( CorpseSlideDir( f, 5, 100.0f, 0.0f, dx, dy ) && dx > 0.5f, "slide: the end that is lower wins when the overhangs cancel" );
	Check( !CorpseSlideDir( nullptr, 5, 100.0f, 0.0f, dx, dy ) && !CorpseSlideDir( f, 7, 100.0f, 0.0f, dx, dy ) && !CorpseSlideDir( f, 5, 100.0f, NAN, dx, dy ), "slide: null, wrong n and NaN yaw -> false" );
}

void TestCorpseSlideStep( void )
{
	Check( Near( CorpseSlideStep( 0.0f, 0.1f ), 8.0f ) && CorpseSlideStep( 100.0f, 0.1f ) > CorpseSlideStep( 0.0f, 0.1f ), "slide step: grows with the speed and kCorpseFallAccel" );
	Check( CorpseSlideStep( 10.0f, 0.0f ) == 0.0f && CorpseSlideStep( 10.0f, -1.0f ) == 0.0f && CorpseSlideStep( NAN, 0.1f ) == 0.0f && CorpseSlideStep( 10.0f, NAN ) == 0.0f, "slide step: dt <= 0 and NaN -> 0" );
	Check( kCorpseMinSupported == 5 && kCorpseSamples == 5 && kCorpseMaxSlideTries == 8, "constants: 5 of 5, 8 tries" );
}

void CorpseSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestCorpseSupport();
	TestCorpseSlideDir();
	TestCorpseSlideStep();
	gEngfuncs.Con_Printf( "tf_corpse_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Corpse_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_corpse_selftest", CorpseSelfTest_f );
}

#endif // TF_DEV_TESTS
