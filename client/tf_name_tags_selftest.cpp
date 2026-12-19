/*
tf_name_tags_selftest.cpp - tf_nametags_selftest console command (Tactical Force P15ca.20)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure rules of the overhead teammate names (game_shared/tf_name_tags.h) and the client store of the TFTags message.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_name_tags.h"
#include "tf_name_tags_client.h"
#include <math.h>
#include <string.h>
#include <limits>
#include <initializer_list>

namespace {

using namespace tf_name_tags;
using tf_game_mode::Mode;

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

int Measure8( const char *s )	// 8 px per code point
{
	int n = 0;
	for( const unsigned char *p = (const unsigned char *)s; *p; p++ ) if(( *p & 0xC0 ) != 0x80 ) n++;
	return n * 8;
}

bool ValidUtf8( const char *s )
{
	const unsigned char *p = (const unsigned char *)s;
	while( *p )
	{
		int extra = *p < 0x80 ? 0 : ( *p & 0xE0 ) == 0xC0 ? 1 : ( *p & 0xF0 ) == 0xE0 ? 2 : ( *p & 0xF8 ) == 0xF0 ? 3 : -1;
		if( extra < 0 ) return false;
		p++;
		while( extra-- ) { if(( *p & 0xC0 ) != 0x80 ) return false; p++; }
	}
	return true;
}

void TestViewerAndSubject( void )
{
	const Mode teams[] = { Mode::BombDefuse, Mode::Elimination, Mode::VipAssassination, Mode::TeamDeathmatch };
	bool spNone = true, mpTeam = true, mpEveryone = true;
	for( Mode m : { Mode::Classic, Mode::BombDefuse, Mode::TeamDeathmatch, Mode::FreeForAll, Mode::Elimination, Mode::VipAssassination } )
		spNone = spNone && ViewerOf( m, false, 1 ) == Viewer::None && ViewerOf( m, false, 0 ) == Viewer::None;
	for( Mode m : teams )
	{
		mpTeam = mpTeam && ViewerOf( m, true, 1 ) == Viewer::Teammates && ViewerOf( m, true, 2 ) == Viewer::Teammates;
		mpEveryone = mpEveryone && ViewerOf( m, true, 0 ) == Viewer::Everyone;
	}
	Check( spNone, "ViewerOf: single-player is None in every mode" );
	Check( ViewerOf( Mode::Classic, true, 1 ) == Viewer::None && ViewerOf( Mode::FreeForAll, true, 2 ) == Viewer::None && ViewerOf( Mode::FreeForAll, true, 0 ) == Viewer::None, "ViewerOf: classic and FFA are None" );
	Check( mpTeam, "ViewerOf: team modes, team 1 / 2 -> Teammates" );
	Check( mpEveryone, "ViewerOf: team modes, no team -> Everyone" );

	Check( !SubjectOf( Viewer::None, 1, 1, 2, 1, true, false ), "SubjectOf: None -> false" );
	Check( !SubjectOf( Viewer::Teammates, 3, 1, 3, 1, true, false ), "SubjectOf: oneself -> false" );
	Check( !SubjectOf( Viewer::Teammates, 1, 1, 2, 1, false, false ), "SubjectOf: dead -> false" );
	Check( !SubjectOf( Viewer::Teammates, 1, 1, 2, 1, true, true ), "SubjectOf: observer -> false" );
	Check( !SubjectOf( Viewer::Everyone, 1, 0, 2, 0, true, false ) && !SubjectOf( Viewer::Teammates, 1, 1, 2, 3, true, false ), "SubjectOf: a subject on no team -> false" );
	Check( SubjectOf( Viewer::Teammates, 1, 1, 2, 1, true, false ) && !SubjectOf( Viewer::Teammates, 1, 1, 2, 2, true, false ), "SubjectOf: Teammates, same team yes, other team no" );
	Check( SubjectOf( Viewer::Everyone, 1, 0, 2, 1, true, false ) && SubjectOf( Viewer::Everyone, 1, 0, 3, 2, true, false ), "SubjectOf: Everyone, team 1 and 2 yes" );
}

void TestPercent( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( HealthPercent( 100, 100 ) == 100 && HealthPercent( 0.4f, 100 ) == 1 && HealthPercent( 57.2f, 100 ) == 58 && HealthPercent( 150, 100 ) == 100, "HealthPercent: 100, 0.4 -> 1, 57.2 -> 58, 150 -> 100" );
	Check( HealthPercent( 50, 0 ) == 50 && HealthPercent( 0, 100 ) == 1 && HealthPercent( nan, 100 ) == 1 && HealthPercent( 50, nan ) == 1, "HealthPercent: max 0 -> base 100, 0 -> 1, NaN -> 1" );
	Check( ArmourPercent( 0, 100 ) == 0 && ArmourPercent( 50, 100 ) == 50 && ArmourPercent( 200, 200 ) == 100 && ArmourPercent( 100, 200 ) == 50, "ArmourPercent: 0, 50, VIP 200/200, 100/200" );
	Check( ArmourPercent( 50, 0 ) == 0 && ArmourPercent( 300, 100 ) == 100 && ArmourPercent( -5, 100 ) == 0 && ArmourPercent( nan, 100 ) == 0, "ArmourPercent: cap 0, over cap, negative, NaN" );
}

List Make( std::initializer_list<Entry> es )
{
	List l = {};
	for( const Entry &e : es ) l.e[l.n++] = e;
	return l;
}

void TestCompareAndWire( void )
{
	const List a = Make( { { 2, 100, 50 }, { 5, 80, 0 } } );
	const List same = Make( { { 2, 100, 50 }, { 5, 80, 0 } } );
	const List reorder = Make( { { 5, 80, 0 }, { 2, 100, 50 } } );
	const List value = Make( { { 2, 99, 50 }, { 5, 80, 0 } } );
	const List armourValue = Make( { { 2, 100, 50 }, { 5, 80, 1 } } );
	const List added = Make( { { 2, 100, 50 }, { 5, 80, 0 }, { 6, 1, 1 } } );
	const List removed = Make( { { 2, 100, 50 } } );
	const List replaced = Make( { { 2, 100, 50 }, { 7, 80, 0 } } );
	const List empty = Make( {} );
	Check( Compare( a, same ) == Change::None && Compare( a, reorder ) == Change::None, "Compare: same and reordered -> None" );
	Check( Compare( a, value ) == Change::Values && Compare( a, armourValue ) == Change::Values, "Compare: a number differs -> Values" );
	Check( Compare( a, added ) == Change::Set && Compare( a, removed ) == Change::Set && Compare( a, replaced ) == Change::Set && Compare( empty, a ) == Change::Set, "Compare: added, removed, replaced -> Set" );
	Check( Compare( empty, empty ) == Change::None, "Compare: empty vs empty -> None" );
	Check( SendDue( Change::Set, 1.0f, 1.0f ) && !SendDue( Change::None, 99.0f, 0.0f ), "SendDue: Set at once, None never" );
	Check( !SendDue( Change::Values, 1.09f, 1.0f ) && SendDue( Change::Values, 1.5f, 1.0f ) && SendDue( Change::Values, 1.25f, 1.125f ), "SendDue: Values only after 0.1 s (exactly 0.125 s later is due)" );

	unsigned char buf[1 + 3 * kMaxSubjects + 4];
	List out;
	bool round = true;
	for( int n : { 0, 1, 31 } )
	{
		List l = {};
		for( int i = 0; i < n; i++ ) { l.e[i].index = (unsigned char)( i + 1 ); l.e[i].health = (unsigned char)( 1 + i % 100 ); l.e[i].armour = (unsigned char)( i % 101 ); }
		l.n = n;
		const int len = Encode( l, buf, sizeof( buf ));
		round = round && len == 1 + 3 * n && Decode( buf, len, out ) && out.n == n && Compare( l, out ) == Change::None;
		for( int i = 0; i < n; i++ ) round = round && out.e[i].health == l.e[i].health && out.e[i].armour == l.e[i].armour;
	}
	Check( round, "Encode / Decode: round trip of 0, 1 and 31 entries" );
	unsigned char small[4];
	const List three = Make( { { 1, 1, 1 }, { 2, 2, 2 }, { 3, 3, 3 } } );
	Check( Encode( three, small, 4 ) == 4 && small[0] == 1 && Encode( three, small, 0 ) == 0, "Encode: n is clamped to what fits, no room -> 0" );

	auto Rejects = [&]( const unsigned char *b, int size ) { out.n = 7; return !Decode( b, size, out ) && out.n == 0; };
	unsigned char m[8] = { 1, 5, 50, 50 };
	Check( Rejects( m, 0 ) && Rejects( nullptr, 4 ), "Decode: rejects size 0 and null" );
	Check( Rejects( m, 3 ), "Decode: rejects a short body" );
	unsigned char big[2] = { 33, 0 };
	unsigned char two[2] = { 2, 0 };
	Check( Rejects( big, 2 ) && Rejects( two, 2 ), "Decode: rejects n > 32 and n larger than the bytes" );
	unsigned char b0[4] = { 1, 0, 50, 50 }, b33[4] = { 1, 33, 50, 50 }, h0[4] = { 1, 5, 0, 50 }, h101[4] = { 1, 5, 101, 50 }, a101[4] = { 1, 5, 50, 101 };
	Check( Rejects( b0, 4 ) && Rejects( b33, 4 ), "Decode: rejects index 0 and 33" );
	Check( Rejects( h0, 4 ) && Rejects( h101, 4 ), "Decode: rejects health 0 and 101" );
	Check( Rejects( a101, 4 ), "Decode: rejects armour 101" );
	Check( Decode( m, 4, out ) && out.n == 1 && out.e[0].index == 5, "Decode: accepts a good message" );
}

Candidate Good( void )
{
	Candidate c = {};
	c.index = 5; c.localIndex = 1; c.watchedIndex = 0;
	c.inPacket = true; c.hasTeamColour = true; c.labelOnScreen = true; c.distance = 500.0f; c.traceClear = true;
	return c;
}

void TestClassify( void )
{
	Candidate c = Good();
	Check( Classify( c ) == Skip::None, "Classify: a visible teammate -> None" );
	c = Good(); c.localIndex = 5; c.watchedIndex = 5; c.inPacket = false;
	Check( Classify( c ) == Skip::Self, "Classify: Self first" );
	c = Good(); c.watchedIndex = 5; c.inPacket = false;
	Check( Classify( c ) == Skip::Watched, "Classify: Watched" );
	c = Good(); c.inPacket = false; c.noDraw = true;
	Check( Classify( c ) == Skip::NotInPacket, "Classify: NotInPacket" );
	c = Good(); c.noDraw = true; c.shadowOnly = true;
	Check( Classify( c ) == Skip::NoDraw, "Classify: NoDraw" );
	c = Good(); c.shadowOnly = true; c.spectator = true;
	Check( Classify( c ) == Skip::ShadowOnly, "Classify: ShadowOnly" );
	c = Good(); c.spectator = true; c.hasTeamColour = false;
	Check( Classify( c ) == Skip::Spectator, "Classify: Spectator" );
	c = Good(); c.hasTeamColour = false; c.behindCamera = true;
	Check( Classify( c ) == Skip::NoTeam, "Classify: NoTeam" );
	c = Good(); c.behindCamera = true; c.labelOnScreen = false;
	Check( Classify( c ) == Skip::BehindCamera, "Classify: BehindCamera" );
	c = Good(); c.labelOnScreen = false; c.distance = 9999.0f;
	Check( Classify( c ) == Skip::OffScreen, "Classify: OffScreen" );
	c = Good(); c.distance = 2048.01f; c.traceClear = false;
	Check( Classify( c ) == Skip::TooFar, "Classify: TooFar (2048.01)" );
	c = Good(); c.distance = 2048.0f;
	Check( Classify( c ) == Skip::None, "Classify: exactly 2048.0 u still shows (inclusive)" );
	c = Good(); c.traceClear = false;
	Check( Classify( c ) == Skip::Blocked, "Classify: Blocked" );
	c = Good(); c.distance = std::numeric_limits<float>::quiet_NaN();
	Check( Classify( c ) == Skip::TooFar, "Classify: a NaN distance is TooFar" );
	bool names = true;
	for( int s = 0; s <= (int)Skip::Blocked; s++ ) names = names && SkipName( (Skip)s )[0] != '?';
	Check( names, "SkipName: every value has a name" );
}

void TestHud( void )
{
	const int team = (int)Mode::TeamDeathmatch;
	Check( HudAllows( true, false, false, false, false, 0.0f, team, 8 ), "HudAllows: team mode multiplayer, all clear -> on" );
	Check( !HudAllows( false, false, false, false, false, 0.0f, team, 8 ), "HudAllows: hud_draw 0 -> off" );
	Check( !HudAllows( true, true, false, false, false, 0.0f, team, 8 ), "HudAllows: HIDEHUD_ALL -> off" );
	Check( !HudAllows( true, false, true, false, false, 0.0f, team, 8 ), "HudAllows: intermission -> off" );
	Check( !HudAllows( true, false, false, true, false, 0.0f, team, 8 ), "HudAllows: killcam -> off" );
	Check( !HudAllows( true, false, false, false, true, 0.0f, team, 8 ), "HudAllows: scope -> off" );
	Check( !HudAllows( true, false, false, false, false, 0.01f, team, 8 ), "HudAllows: flash white 0.01 -> off" );
	Check( !HudAllows( true, false, false, false, false, 0.0f, team, 1 ), "HudAllows: single-player -> off" );
	Check( !HudAllows( true, false, false, false, false, 0.0f, (int)Mode::Classic, 8 ) && !HudAllows( true, false, false, false, false, 0.0f, (int)Mode::FreeForAll, 8 ), "HudAllows: classic and FFA -> off" );
	Check( !HudAllows( true, false, false, false, false, 0.0f, -1, 8 ) && !HudAllows( true, false, false, false, false, 0.0f, 99, 8 ), "HudAllows: an unknown mode -> off" );
	Check( HeadHeight( false ) == 30.0f && HeadHeight( true ) == 12.0f && AnchorHeight( false ) == 44.0f && AnchorHeight( true ) == 26.0f, "heights: head 30 / 12, anchor 44 / 26" );
}

void TestPlace( void )
{
	const Layout l = Place( 800.0f, 450.0f, 80, 14, 1600, 900 );
	Check( l.onScreen && l.nameY < l.healthY && l.healthY < l.armourY && l.armourY < 450, "Place: name above health above armour above the anchor" );
	Check( l.healthY + kHealthBarPx + kGapBarsPx == l.armourY && l.armourY + kArmourBarPx + kGapAnchorPx == 450 && l.nameY + 14 + kGapNamePx == l.healthY, "Place: the gaps" );
	Check( l.nameX == 760 && l.barX == 800 - kBarWidthPx / 2 && l.width == 80, "Place: centred on the anchor" );
	Check( Place( 800.0f, 450.0f, 20, 14, 1600, 900 ).width == kBarWidthPx, "Place: a short name is as wide as the bars" );
	Check( !Place( 10.0f, 450.0f, 80, 14, 1600, 900 ).onScreen && !Place( 1590.0f, 450.0f, 80, 14, 1600, 900 ).onScreen, "Place: near the left / right edge -> off screen" );
	Check( !Place( 800.0f, 10.0f, 80, 14, 1600, 900 ).onScreen && !Place( 800.0f, 899.0f + 20.0f, 80, 14, 1600, 900 ).onScreen, "Place: near the top / below the bottom -> off screen" );
	Check( FilledPx( 0, 48 ) == 0 && FilledPx( 100, 48 ) == 48 && FilledPx( 50, 48 ) == 24 && FilledPx( -5, 48 ) == 0 && FilledPx( 500, 48 ) == 48 && FilledPx( 50, 0 ) == 0, "FilledPx: 0, 100, 50, clamped" );
}

void TestCleanName( void )
{
	char o[128];
	CleanName( "Bob", o, sizeof( o ), 200, Measure8 );
	Check( !strcmp( o, "Bob" ), "CleanName: plain ASCII kept" );
	CleanName( "^1Bob^7", o, sizeof( o ), 200, Measure8 );
	Check( !strcmp( o, "Bob" ), "CleanName: colour codes removed" );
	CleanName( "A\tB\nC\x01", o, sizeof( o ), 200, Measure8 );
	Check( !strcmp( o, "ABC" ), "CleanName: control bytes removed" );
	CleanName( "Al^x", o, sizeof( o ), 200, Measure8 );
	Check( !strcmp( o, "Al^x" ), "CleanName: a caret not followed by a digit stays" );
	CleanName( "0123456789012345678901234567890123456789", o, sizeof( o ), 200, Measure8 );
	Check( strlen( o ) == 25 && !strcmp( o + 22, "..." ) && Measure8( o ) <= 200, "CleanName: 40 characters cut to fit 200 px, ending in ..." );
	// 2-byte (U+00E9) and 3-byte (U+20AC) names cut at every possible point stay valid UTF-8
	bool valid = true;
	for( int w = 24; w <= 160; w += 8 )
	{
		CleanName( "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", o, sizeof( o ), w, Measure8 );
		valid = valid && ValidUtf8( o ) && Measure8( o ) <= w;
		CleanName( "\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC", o, sizeof( o ), w, Measure8 );
		valid = valid && ValidUtf8( o ) && Measure8( o ) <= w;
	}
	Check( valid, "CleanName: a 2-byte and a 3-byte UTF-8 name is never cut inside a code point" );
	CleanName( "\xC3\xA9t\xC3\xA9", o, sizeof( o ), 200, Measure8 );
	Check( !strcmp( o, "\xC3\xA9t\xC3\xA9" ), "CleanName: a short non-ASCII name is kept" );
	CleanName( "", o, sizeof( o ), 200, Measure8 );
	Check( o[0] == 0, "CleanName: empty in -> empty" );
	CleanName( nullptr, o, sizeof( o ), 200, Measure8 );
	Check( o[0] == 0, "CleanName: null in -> empty" );
	CleanName( "^1^2", o, sizeof( o ), 200, Measure8 );
	Check( o[0] == 0, "CleanName: only colour codes -> empty" );
	char tiny[6];
	CleanName( "abcdefghijklmnop", tiny, sizeof( tiny ), 1000, nullptr );
	Check( strlen( tiny ) == 5, "CleanName: no measure keeps the text, cut by the buffer" );
	CleanName( "abcdefghij", tiny, sizeof( tiny ), 40, Measure8 );
	Check( strlen( tiny ) <= 5 && Measure8( tiny ) <= 40, "CleanName: a small buffer stays inside it" );
}

void TestClientStore( void )
{
	using namespace tf_name_tags_client;
	unsigned char two[7] = { 2, 3, 77, 40, 9, 100, 0 };
	Reset();
	MsgTFTags( "TFTags", 7, two );
	int h = 0, a = 0;
	Check( Count() == 2 && HasSubject( 3, h, a ) && h == 77 && a == 40 && HasSubject( 9, h, a ) && h == 100 && a == 0 && !HasSubject( 4, h, a ), "client store: two entries and their values" );
	unsigned char none[1] = { 0 };
	MsgTFTags( "TFTags", 1, none );
	Check( Count() == 0 && !HasSubject( 3, h, a ), "client store: n = 0 clears" );
	MsgTFTags( "TFTags", 7, two );
	Reset();
	Check( Count() == 0 && !HasSubject( 9, h, a ), "client store: Reset clears" );
	MsgTFTags( "TFTags", 7, two );
	unsigned char bad[4] = { 1, 0, 50, 50 };
	MsgTFTags( "TFTags", 4, bad );
	Check( Count() == 0 && !HasSubject( 3, h, a ), "client store: a malformed message clears" );
	Reset();
}

void TestNameTagsSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestViewerAndSubject();
	TestPercent();
	TestCompareAndWire();
	TestClassify();
	TestHud();
	TestPlace();
	TestCleanName();
	TestClientStore();
	gEngfuncs.Con_Printf( "tf_nametags_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_NameTags_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_nametags_selftest", TestNameTagsSelfTest_f );
}

#endif // TF_DEV_TESTS
