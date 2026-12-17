/*
tf_kill_mark_selftest.cpp - tf_killmark_selftest console command (Tactical Force P15ca.6)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS, FAIL or SKIP per case and a summary line.
Exercises the pure kill mark rules (game_shared/tf_kill_mark.h): the streak, the precedence, the names and paths, the fade and the placement; and, when the dev assets are
installed, that every image is a 512 x 256 32-bit uncompressed TGA.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_kill_mark.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <limits>

namespace {

using namespace tf_kill_mark;

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 1e-3f ) { return fabsf( a - b ) <= eps; }

KillFacts Plain( float now, int victim = 5 )
{
	KillFacts k = {};
	k.now = now;
	k.victimIndex = victim;
	return k;
}

void TestStreak()
{
	PlayerState s;
	bool seq = true;
	for( int i = 0; i < 8; i++ )
		seq = seq && OnKill( s, Plain( 10.0f + i )) == (Mark)( (int)Mark::Kill1 + i );
	Check( seq, "kill mark: kills 1 to 8 inside the window show kill_1 .. kill_8" );
	Check( s.level == 7, "kill mark: the level after the eighth kill is 7" );
	Check( OnKill( s, Plain( 18.0f )) == Mark::Kill1 && s.level == 0, "kill mark: the ninth kill shows kill_1 again and restarts the streak at level 0" );
	Check( OnKill( s, Plain( 19.0f )) == Mark::Kill2, "kill mark: the tenth kill shows kill_2" );

	PlayerState g;
	OnKill( g, Plain( 100.0f ));
	Check( OnKill( g, Plain( 107.99f )) == Mark::Kill2, "kill mark: a kill 7.99 s after the previous one continues the streak" );
	PlayerState h;
	OnKill( h, Plain( 100.0f ));
	Check( OnKill( h, Plain( 108.0f )) == Mark::Kill1 && h.level == 0, "kill mark: a kill exactly 8.0 s after the previous one restarts the streak" );
	PlayerState w;
	OnKill( w, Plain( 100.0f ));
	OnKill( w, Plain( 101.0f ));
	Check( OnKill( w, Plain( 120.0f )) == Mark::Kill1, "kill mark: a long gap restarts the streak" );
	PlayerState back;
	OnKill( back, Plain( 100.0f ));
	Check( OnKill( back, Plain( 50.0f )) == Mark::Kill1, "kill mark: a clock that jumped back restarts the streak" );
	PlayerState fresh;
	Check( OnKill( fresh, Plain( 0.0f )) == Mark::Kill1, "kill mark: the very first kill at time 0 shows kill_1" );
}

void TestResets()
{
	PlayerState s;
	OnKill( s, Plain( 1.0f ));
	OnKill( s, Plain( 2.0f ));
	OnSpawn( s );
	Check( s.level == -1, "kill mark: a spawn ends the streak" );
	Check( OnKill( s, Plain( 3.0f )) == Mark::Kill1, "kill mark: the first kill after a spawn shows kill_1" );
	s.lastKilledBy = 9;
	OnSpawn( s );
	Check( s.lastKilledBy == 9, "kill mark: a spawn keeps who killed him last" );
	OnKill( s, Plain( 4.0f ));
	OnKilledBy( s, 3 );
	Check( s.level == -1 && s.lastKilledBy == 3, "kill mark: his own death ends the streak and remembers the killer" );
	OnKilledBy( s, 0 );
	Check( s.lastKilledBy == 0, "kill mark: a death by the world forgets the killer" );
	OnKilledBy( s, -4 );
	Check( s.lastKilledBy == 0, "kill mark: a negative killer index is none" );

	PlayerState z;
	OnKill( z, Plain( 1.0f ));
	KillFacts sui = Plain( 2.0f );
	sui.suicide = true;
	Check( OnKill( z, sui ) == Mark::None && z.level == -1, "kill mark: a suicide shows nothing and ends the streak" );
	PlayerState t;
	OnKill( t, Plain( 1.0f ));
	KillFacts tk = Plain( 2.0f );
	tk.teamKill = true;
	tk.headshot = true;
	tk.firstKill = true;
	Check( OnKill( t, tk ) == Mark::None && t.level == 0 && Near( t.lastKillTime, 1.0f ), "kill mark: a team kill shows nothing and leaves the streak and the clock alone" );
	Check( OnKill( t, Plain( 3.0f )) == Mark::Kill2, "kill mark: the kill after a team kill continues the streak" );
}

void TestPrecedence()
{
	KillFacts all = Plain( 10.0f );
	all.headshot = all.knife = all.grenade = all.firstKill = all.lastKill = true;
	PlayerState s;
	s.lastKilledBy = 5;
	Check( OnKill( s, all ) == Mark::FirstKill, "kill mark: first kill beats last kill, revenge, headshot, knife and grenade" );
	all.firstKill = false;
	PlayerState s2;
	s2.lastKilledBy = 5;
	Check( OnKill( s2, all ) == Mark::LastKill, "kill mark: last kill beats revenge, headshot, knife and grenade" );
	all.lastKill = false;
	PlayerState s3;
	s3.lastKilledBy = 5;
	Check( OnKill( s3, all ) == Mark::Revenge, "kill mark: revenge beats headshot, knife and grenade" );
	PlayerState s4;
	Check( OnKill( s4, all ) == Mark::Headshot, "kill mark: headshot beats knife and grenade" );
	all.headshot = false;
	PlayerState s5;
	Check( OnKill( s5, all ) == Mark::Knife, "kill mark: knife beats grenade" );
	all.knife = false;
	PlayerState s6;
	Check( OnKill( s6, all ) == Mark::Grenade, "kill mark: grenade at the first kill of a streak" );

	KillFacts kn = Plain( 10.0f );
	kn.knife = true;
	PlayerState a;
	OnKill( a, Plain( 8.0f ));
	OnKill( a, Plain( 9.0f ));
	Check( OnKill( a, kn ) == Mark::Kill3, "kill mark: a knife kill as the third of a streak shows kill_3" );
	KillFacts gr = Plain( 11.0f );
	gr.grenade = true;
	Check( OnKill( a, gr ) == Mark::Kill4, "kill mark: a grenade kill as the fourth of a streak shows kill_4" );
	KillFacts hs = Plain( 12.0f );
	hs.headshot = true;
	PlayerState b;
	for( int i = 0; i < 5; i++ )
		OnKill( b, Plain( 1.0f + i ));
	Check( OnKill( b, hs ) == Mark::Headshot && b.level == 5, "kill mark: a headshot as the sixth kill shows headshot and the streak still counts (level 5)" );
	Check( OnKill( b, Plain( 13.0f )) == Mark::Kill7, "kill mark: the kill after the headshot is kill_7" );

	PlayerState ninth;
	for( int i = 0; i < 8; i++ )
		OnKill( ninth, Plain( 1.0f + i ));
	KillFacts nk = Plain( 9.0f );
	nk.knife = true;
	Check( OnKill( ninth, nk ) == Mark::Knife, "kill mark: the ninth kill starts a new streak, so a knife kill shows knife_kill" );
}

void TestRevenge()
{
	PlayerState s;
	s.lastKilledBy = 7;
	Check( OnKill( s, Plain( 1.0f, 6 )) == Mark::Kill1 && s.lastKilledBy == 7, "kill mark: killing someone else is no revenge and keeps the memory" );
	Check( OnKill( s, Plain( 2.0f, 7 )) == Mark::Revenge, "kill mark: killing the player who killed him last shows revenge" );
	Check( s.lastKilledBy == 0, "kill mark: revenge is taken once" );
	Check( OnKill( s, Plain( 3.0f, 7 )) == Mark::Kill3, "kill mark: the second kill of the same player is no revenge" );
	PlayerState n;
	n.lastKilledBy = 0;
	Check( OnKill( n, Plain( 1.0f, 0 )) == Mark::Kill1, "kill mark: an NPC victim (index 0) is never revenge, even with no memory" );
	PlayerState m;
	m.lastKilledBy = 4;
	KillFacts k = Plain( 1.0f, 4 );
	k.firstKill = true;
	Check( OnKill( m, k ) == Mark::FirstKill && m.lastKilledBy == 0, "kill mark: a first kill that is also a revenge shows first_kill and the revenge is used up" );
}

void TestNamesAndPaths()
{
	Check( (int)Mark::None == 0 && (int)Mark::Kill1 == 1 && (int)Mark::Kill8 == 8 && (int)Mark::Headshot == 9 && (int)Mark::BombDefused == 16 && (int)Mark::Count == 17, "kill mark: wire values 0 to 16" );
	bool paths = true, names = true, back = true;
	for( int i = 1; i < (int)Mark::Count; i++ )
	{
		const char *p = ImagePath( (Mark)i );
		const char *n = Name( (Mark)i );
		char want[96];
		snprintf( want, sizeof( want ), "gfx/icons/killmarks/%s.tga", n );
		paths = paths && !strcmp( p, want ) && strlen( p ) < 64;
		names = names && n[0] && strcmp( n, "none" );
		back = back && FromName( n ) == (Mark)i;
	}
	Check( paths, "kill mark: every image path is gfx/icons/killmarks/<name>.tga, shorter than 64 characters" );
	Check( names, "kill mark: every mark has a name" );
	Check( back, "kill mark: FromName inverts Name" );
	Check( !strcmp( Name( Mark::Kill1 ), "kill_1" ) && !strcmp( Name( Mark::Knife ), "knife_kill" ) && !strcmp( Name( Mark::Grenade ), "grenade_kill" )
		&& !strcmp( Name( Mark::BombPlanted ), "set_c4" ) && !strcmp( Name( Mark::BombDefused ), "defused_c4" ), "kill mark: the names of the plugin's files" );
	Check( ImagePath( Mark::None )[0] == 0 && ImagePath( (Mark)17 )[0] == 0 && ImagePath( (Mark)200 )[0] == 0, "kill mark: no path for none and out of range" );
	Check( !strcmp( Name( Mark::None ), "none" ) && !strcmp( Name( (Mark)17 ), "none" ) && !strcmp( Name( (Mark)255 ), "none" ), "kill mark: the name of none and of out of range is none" );
	Check( FromName( "KILL_3" ) == Mark::Kill3 && FromName( "Headshot" ) == Mark::Headshot, "kill mark: FromName ignores the case" );
	Check( FromName( nullptr ) == Mark::None && FromName( "" ) == Mark::None && FromName( "kill_9" ) == Mark::None && FromName( "kill_" ) == Mark::None && FromName( "kill_11" ) == Mark::None, "kill mark: FromName of an unknown name is none" );
	Check( !IsValid( 0 ) && IsValid( 1 ) && IsValid( 16 ) && !IsValid( 17 ) && !IsValid( -1 ) && !IsValid( 255 ), "kill mark: valid wire values are 1 to 16" );
}

void TestAlpha()
{
	Check( kHoldSeconds == 2.5f && kFadeSeconds == 2.5f && kStreakWindow == 8.0f, "kill mark: 2.5 s opaque, 2.5 s fade, 8 s streak window (the plugin's)" );
	Check( Alpha( 0.0f ) == 1.0f && Alpha( 2.49f ) == 1.0f && Alpha( 2.5f ) == 1.0f, "kill mark: opaque from 0 to 2.5 s" );
	Check( Near( Alpha( 3.75f ), 0.5f ), "kill mark: half faded at 3.75 s" );
	Check( Near( Alpha( 3.0f ), 0.8f ) && Near( Alpha( 4.5f ), 0.2f ), "kill mark: the fade is linear" );
	Check( Alpha( 5.0f ) == 0.0f && Alpha( 6.0f ) == 0.0f && Alpha( 1000.0f ) == 0.0f, "kill mark: gone at 5.0 s and later" );
	Check( Alpha( -1.0f ) == 0.0f && Alpha( -0.001f ) == 0.0f, "kill mark: a negative time (a clock jump) shows nothing" );
	Check( Alpha( std::numeric_limits<float>::quiet_NaN()) == 0.0f, "kill mark: NaN shows nothing" );
}

void TestPlacement()
{
	const Rect a = Place( 1920, 1080 );
	Check( a.w == 512 && a.h == 256 && a.x == 960 - 180, "kill mark: 1920x1080 is the 512 x 256 canvas 1:1, the anchor column on the centre" );
	Check( a.y == 756 - 128, "kill mark: the canvas centre is at 70 % of the height" );
	const int sizes[][2] = { { 1600, 900 }, { 1280, 1024 }, { 1024, 768 }, { 640, 480 }, { 2560, 1440 }, { 1920, 1080 } };
	bool inside = true, ratio = true, clear = true;
	for( const auto &s : sizes )
	{
		const Rect r = Place( s[0], s[1] );
		inside = inside && r.x >= 0 && r.y >= 0 && r.x + r.w <= s[0] && r.y + r.h <= s[1];
		ratio = ratio && r.w == r.h * 2;
		clear = clear && r.y >= s[1] / 2 && r.y + r.h <= s[1] - s[1] / 20;	// below the middle (the crosshair, the mission image) and above the very bottom
		gEngfuncs.Con_Printf( "  %dx%d -> x=%d y=%d w=%d h=%d\n", s[0], s[1], r.x, r.y, r.w, r.h );
	}
	Check( inside, "kill mark: inside the screen at 6 sizes" );
	Check( ratio, "kill mark: 2:1 integer size at 6 sizes" );
	Check( clear, "kill mark: in the lower half and clear of the bottom edge at 6 sizes" );
	const Rect z = Place( 0, 0 );
	Check( z.w >= 2 && z.h >= 1, "kill mark: a zero screen does not divide or go negative" );
}

// the installed images (dev assets, never committed): 512 x 256, 32 bit, uncompressed (type 2)
void TestInstalledImages()
{
	int found = 0, good = 0;
	for( int i = 1; i < (int)Mark::Count; i++ )
	{
		const char *path = ImagePath( (Mark)i );
		int len = 0;
		byte *f = gEngfuncs.COM_LoadFile( path, 5, &len );
		if( !f )
			continue;
		found++;
		const bool ok = len > 18 && f[2] == 2 && ( f[12] | ( f[13] << 8 )) == kCanvasW && ( f[14] | ( f[15] << 8 )) == kCanvasH && f[16] == 32;
		if( ok )
			good++;
		else
			gEngfuncs.Con_Printf( "  %s is not a 512 x 256 32-bit uncompressed TGA\n", path );
		gEngfuncs.COM_FreeFile( f );
	}
	if( !found )
	{
		gEngfuncs.Con_Printf( "SKIP kill mark images: gfx/icons/killmarks is not installed (scripts\\import-dev-assets.bat)\n" );
		return;
	}
	Check( found == (int)Mark::Count - 1, "kill mark images: all 16 are installed (all or nothing)" );
	Check( good == found, "kill mark images: every installed image is a 512 x 256 32-bit uncompressed TGA" );
}

void TestKillMarkSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestStreak();
	TestResets();
	TestPrecedence();
	TestRevenge();
	TestNamesAndPaths();
	TestAlpha();
	TestPlacement();
	TestInstalledImages();
	gEngfuncs.Con_Printf( "tf_killmark_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_KillMark_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_killmark_selftest", TestKillMarkSelfTest_f );
}

#endif // TF_DEV_TESTS
