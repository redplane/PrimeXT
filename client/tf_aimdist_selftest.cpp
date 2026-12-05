/*
tf_aimdist_selftest.cpp - tf_aimdist_selftest console command (Tactical Force P15ad)
Compiled only when TF_DEV_TESTS is defined (never in the real game). Exercises the pure part of the aim-distance tool (tf_aim_distance.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "weapons/tf_aim_distance.h"
#include <math.h>
#include <string.h>

using namespace tf_aim_distance;
using tf_weapon_registry::WeaponClass;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( double a, double b, double eps ) { return fabs( a - b ) <= eps; }

bool Text( bool hit, float units, const char *want )
{
	char buf[64];
	const int n = FormatReadout( buf, sizeof( buf ), hit, units );
	return !strcmp( buf, want ) && n == (int)strlen( want );
}

void TestUnits( void )
{
	Check( Near( UnitsToMeters( 39.37f ), 1.0, 0.001 ) && Near( UnitsToMeters( 1968.5f ), 50.0, 0.01 ) && UnitsToMeters( 0.0f ) == 0.0f, "P15ad UnitsToMeters: 39.37 -> 1 m, 1968.5 -> 50 m, 0 -> 0" );
}

void TestFormat( void )
{
	Check( Text( true, 1968.5f, "1969 Unit - 50.00 meter" ), "P15ad FormatReadout: 1968.5 -> \"1969 Unit - 50.00 meter\"" );
	Check( Text( true, 48.0f, "48 Unit - 1.22 meter" ), "P15ad FormatReadout: 48 -> \"48 Unit - 1.22 meter\"" );
	Check( Text( true, 0.4f, "0 Unit - 0.01 meter" ), "P15ad FormatReadout: 0.4 -> \"0 Unit - 0.01 meter\"" );
	Check( Text( true, 0.0f, "0 Unit - 0.00 meter" ), "P15ad FormatReadout: 0 -> \"0 Unit - 0.00 meter\"" );
	Check( Text( true, 16384.0f, "16384 Unit - 416.15 meter" ), "P15ad FormatReadout: the trace length 16384 -> \"16384 Unit - 416.15 meter\"" );
	Check( Text( false, 123.0f, "--- Unit - --- meter" ) && Text( true, -5.0f, "--- Unit - --- meter" ) && Text( true, NAN, "--- Unit - --- meter" ) && Text( true, INFINITY, "--- Unit - --- meter" ),
		"P15ad FormatReadout: no hit, a negative, NaN or infinite distance -> \"--- Unit - --- meter\"" );
	char small[8];
	memset( small, 'x', sizeof( small ));
	const int n = FormatReadout( small, sizeof( small ), true, 1968.5f );
	Check( n == 7 && small[7] == '\0' && !strcmp( small, "1969 Un" ), "P15ad FormatReadout: a small buffer is truncated and terminated, never overrun" );
	char one[1] = { 'x' };
	Check( FormatReadout( one, 1, true, 5.0f ) == 0 && one[0] == '\0' && FormatReadout( nullptr, 10, true, 5.0f ) == 0 && FormatReadout( one, 0, true, 5.0f ) == 0, "P15ad FormatReadout: a 1 byte, null or empty buffer is safe" );
}

void TestMode( void )
{
	Check( ModeFromCvar( 0.0f ) == Mode::Off && ModeFromCvar( -1.0f ) == Mode::Off && ModeFromCvar( NAN ) == Mode::Off, "P15ad ModeFromCvar: 0, -1 and NaN -> Off" );
	Check( ModeFromCvar( 1.0f ) == Mode::Eye && ModeFromCvar( 0.5f ) == Mode::Eye && ModeFromCvar( 3.0f ) == Mode::Eye, "P15ad ModeFromCvar: 1, 0.5 and 3 -> Eye" );
	Check( ModeFromCvar( 2.0f ) == Mode::Barrel, "P15ad ModeFromCvar: 2 -> Barrel" );
}

void TestSource( void )
{
	Check( SourceFor( WeaponClass::Rifle, true, true, 0 ) == Source::Muzzle && SourceFor( WeaponClass::Pistol, true, true, 2 ) == Source::Muzzle, "P15ad SourceFor: a rifle / pistol with a fresh capture -> Muzzle" );
	Check( SourceFor( WeaponClass::Rifle, true, true, 3 ) == Source::Hand && SourceFor( WeaponClass::Rifle, true, true, -1 ) == Source::Hand, "P15ad SourceFor: a stale or unknown age -> Hand" );
	Check( SourceFor( WeaponClass::Rifle, true, false, 0 ) == Source::Hand, "P15ad SourceFor: no capture -> Hand" );
	Check( SourceFor( WeaponClass::Grenade, true, true, 0 ) == Source::Hand && SourceFor( WeaponClass::Equipment, true, true, 0 ) == Source::Hand, "P15ad SourceFor: a grenade (M61) and the C4 with a capture -> Hand" );
	Check( SourceFor( WeaponClass::Rifle, false, true, 0 ) == Source::Hand, "P15ad SourceFor: no weapon -> Hand" );
	Check( !strcmp( SourceName( Source::Muzzle ), "muzzle" ) && !strcmp( SourceName( Source::Hand ), "hand" ), "P15ad SourceName" );
}

void TestHandAndText( void )
{
	const V3 p = HandPoint( { 10, 20, 30 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } );
	Check( Near( p.x, 26, 1e-4 ) && Near( p.y, 14, 1e-4 ) && Near( p.z, 24, 1e-4 ), "P15ad HandPoint: eye + 16 forward + 6 right - 6 up (view frame)" );
	Check( TextTopOffset( 0 ) == 24 && TextTopOffset( 10 ) == 24 && TextTopOffset( 16 ) == 24 && TextTopOffset( 17 ) == 25 && TextTopOffset( 40 ) == 48 && TextTopOffset( -5 ) == 24, "P15ad TextTopOffset: max( 24, extent + 8 ), a negative extent counts as 0" );
}

void AimDistSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestUnits();
	TestFormat();
	TestMode();
	TestSource();
	TestHandAndText();
	gEngfuncs.Con_Printf( "tf_aimdist_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_AimDistance_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_aimdist_selftest", AimDistSelfTest_f );
}

#endif // TF_DEV_TESTS
