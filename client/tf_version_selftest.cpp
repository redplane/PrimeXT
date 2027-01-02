/*
tf_version_selftest.cpp - tf_version_selftest console command (Tactical Force P15ax.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises game_shared/tf_version.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_version.h"
#include "tf_version_client.h"
#include <string.h>

using namespace tf_version;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Same( Version a, int ma, int mi, int pa ) { return a.major == ma && a.minor == mi && a.patch == pa; }
Verdict V( const char *text ) { return Check( text, BuildRange() ); }

void TestConstants( void )
{
	const Range r = BuildRange();
	Check( Same( kVersion, 1, 2, 0 ), "constants: kVersion is 1.2.0 (P15dg.2)" );
	Check( Same( kMinClient, 1, 2, 0 ), "constants: kMinClient is 1.2.0 (P15dg.2: a client built before the one-percentage accuracy is refused)" );
	Check( Same( r.min, 1, 2, 0 ) && Same( r.below, 2, 0, 0 ), "constants: BuildRange is [1.2.0, 2.0.0)" );
	Check( Compare( kMinClient, kVersion ) <= 0, "constants: the minimum is not above the build's own version" );
	Check( Check( kVersion, r ) == Verdict::Accepted, "constants: a build accepts itself" );
	Check( Same( TF_Version_ClientClaim(), 1, 2, 0 ), "constants: the client claims its own version when the override is empty" );
}

void TestCheckToday( void )
{
	Check( V( "1.2.0" ) == Verdict::Accepted && V( "1.2.1" ) == Verdict::Accepted && V( "1.5.0" ) == Verdict::Accepted && V( "1.99.99" ) == Verdict::Accepted,
		"Check: 1.2.0, 1.2.1, 1.5.0, 1.99.99 are accepted" );
	Check( V( "1.0.0" ) == Verdict::TooOld && V( "1.1.0" ) == Verdict::TooOld && V( "1.1.99" ) == Verdict::TooOld, "Check: 1.0.0 and 1.1.0 (a client built before P15dg.2) are too old" );
	Check( V( "0.9.9" ) == Verdict::TooOld, "Check: 0.9.9 is too old" );
	Check( V( "2.0.0" ) == Verdict::TooNew && V( "3.1.0" ) == Verdict::TooNew, "Check: 2.0.0 and 3.1.0 are too new" );
}

void TestCompare( void )
{
	Check( Compare( { 1, 10, 0 }, { 1, 9, 0 } ) > 0 && Compare( { 1, 9, 0 }, { 1, 10, 0 } ) < 0, "Compare: 1.10.0 is newer than 1.9.0 (numbers, not text)" );
	Check( Compare( { 1, 0, 10 }, { 1, 0, 9 } ) > 0 && Compare( { 1, 0, 9 }, { 1, 0, 10 } ) < 0, "Compare: 1.0.10 is newer than 1.0.9" );
	Check( Compare( { 2, 0, 0 }, { 1, 99, 99 } ) > 0 && Compare( { 1, 99, 99 }, { 2, 0, 0 } ) < 0, "Compare: major dominates" );
	Check( Compare( { 1, 2, 3 }, { 1, 2, 3 } ) == 0, "Compare: equal versions give 0" );
}

void TestMalformed( void )
{
	static const char *const bad[] = { "", "1.0", "1.0.0.0", "1.0.0-beta", "v1.0.0", "a.b.c", "-1.0.0", "+1.0.0", "1..0", " 1.0.0", "1.0.0 ", "70000.0.0", "65536.0.0", "1.0.x", ".1.0", "1.0." };
	bool all = V( nullptr ) == Verdict::Malformed;
	Version v = { 7, 7, 7 };
	all = all && !Parse( nullptr, v ) && Same( v, 7, 7, 7 );
	for( const char *s : bad )
	{
		const bool ok = V( s ) == Verdict::Malformed && !Parse( s, v ) && Same( v, 7, 7, 7 );
		if( !ok ) gEngfuncs.Con_Printf( "  malformed case not refused: \"%s\"\n", s );
		all = all && ok;
	}
	Check( all, "Parse / Check: nullptr and 16 malformed texts are Malformed, Parse false, output untouched" );
	Check( Parse( "65535.65535.65535", v ) && Same( v, 65535, 65535, 65535 ), "Parse: 65535 is the largest field" );
}

void TestParse( void )
{
	Version v = { 0, 0, 0 };
	Check( Parse( "01.0.0", v ) && Same( v, 1, 0, 0 ), "Parse: 01.0.0 reads 1.0.0" );
	Check( Parse( "0.0.0", v ) && Same( v, 0, 0, 0 ), "Parse: 0.0.0 is valid" );
	Check( Parse( "12.34.56", v ) && Same( v, 12, 34, 56 ), "Parse: 12.34.56 fields" );
}

void TestFormat( void )
{
	char buf[32];
	Version v = { 0, 0, 0 };
	Check( Format( { 1, 0, 0 }, buf, sizeof( buf )) == 5 && !strcmp( buf, "1.0.0" ), "Format: 1.0.0" );
	Check( Format( { 12, 34, 56 }, buf, sizeof( buf )) == 8 && Parse( buf, v ) && Same( v, 12, 34, 56 ), "Format: 12.34.56 round trips through Parse" );
	char small[3];
	Check( Format( { 1, 0, 0 }, small, sizeof( small )) == 0, "Format: a 3-byte buffer returns 0" );
	char five[5];
	Check( Format( { 1, 0, 0 }, five, sizeof( five )) == 0, "Format: 5 bytes has no room for the terminating zero" );
	char six[6];
	Check( Format( { 1, 0, 0 }, six, sizeof( six )) == 5 && !strcmp( six, "1.0.0" ), "Format: 6 bytes fits" );
	Check( Format( { 1, 0, 0 }, nullptr, 10 ) == 0 && Format( { 1, 0, 0 }, buf, 0 ) == 0, "Format: nullptr buffer and size 0 return 0" );
}

void TestRange( void )
{
	Check( Same( UpperBound( { 1, 4, 2 } ), 2, 0, 0 ), "UpperBound: 1.4.2 -> 2.0.0" );
	const Range r = { { 1, 5, 0 }, UpperBound( { 2, 1, 0 } ) };
	Check( Check( "1.5.0", r ) == Verdict::Accepted && Check( "2.9.9", r ) == Verdict::Accepted, "range 1.5.0 / 2.1.0: accepts 1.5.0 and 2.9.9" );
	Check( Check( "1.4.9", r ) == Verdict::TooOld && Check( "3.0.0", r ) == Verdict::TooNew, "range 1.5.0 / 2.1.0: 1.4.9 too old, 3.0.0 too new" );
	Check( Check( Version{ 1, 5, 0 }, r ) == Check( "1.5.0", r ) && Check( Version{ 3, 0, 0 }, r ) == Check( "3.0.0", r ), "Check: the Version overload agrees with the text overload" );
}

void TestTexts( void )
{
	Check( !strcmp( Label(), "Tactical Force 1.2.0" ) && Label() == Label(), "Label: Tactical Force 1.2.0, built once" );
	Check( !strcmp( VerdictName( Verdict::Accepted ), "accepted" ) && !strcmp( VerdictName( Verdict::TooOld ), "too-old" )
		&& !strcmp( VerdictName( Verdict::TooNew ), "too-new" ) && !strcmp( VerdictName( Verdict::Malformed ), "malformed" ), "VerdictName: the four names" );
	Check( !strcmp( VerdictName( (Verdict)99 ), "" ), "VerdictName: out of range is empty" );
	char line[160];
	Check( InfoLine( "client", "test", line, sizeof( line )) > 0 && !strcmp( line, "TFVERSION client 1.2.0 accepts 1.2.0 to below 2.0.0 kind=test" ), "InfoLine: the log line" );
	char tiny[10];
	Check( InfoLine( "client", "test", tiny, sizeof( tiny )) == 0 && tiny[0] == '\0' && InfoLine( "c", "t", nullptr, 5 ) == 0, "InfoLine: too small a buffer returns 0 and an empty string" );
}

void TestVersionSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestConstants();
	TestCheckToday();
	TestCompare();
	TestMalformed();
	TestParse();
	TestFormat();
	TestRange();
	TestTexts();
	gEngfuncs.Con_Printf( "tf_version_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Version_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_version_selftest", TestVersionSelfTest_f );
}

#endif // TF_DEV_TESTS
