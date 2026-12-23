/*
tf_player_marks_selftest.cpp - tf_playermarks_selftest console command (Tactical Force P15cg.1)
Compiled only when TF_DEV_TESTS is defined. Prints PASS or FAIL per case and a summary line.
Exercises the pure rules of the player marks and the DEAD tag (game_shared/tf_player_marks.h), the mark layout and art (hud_panels) and the client store of TFMarks.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_player_marks.h"
#include "tf_score_panel.h"
#include "tf_round_rules.h"
#include "hud_panels.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

namespace {

using namespace tf_player_marks;
using tf_game_mode::Mode;

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void Add( List &l, int index, int team, bool alive )
{
	Entry &e = l.e[l.n++];
	e.index = (unsigned char)index; e.team = (unsigned char)team; e.alive = alive;
}

bool Order( const Places &p, int team, const char *expect )
{
	unsigned char o[kMaxSubjects];
	const int n = PlaceOrder( p, team, o, kMaxSubjects );
	char got[160] = "";
	for( int i = 0; i < n; i++ ) { char b[8]; snprintf( b, sizeof( b ), "%s%d", i ? "," : "", o[i] ); strcat( got, b ); }
	return !strcmp( got, expect );
}

void TestApplies( void )
{
	const Mode teams[] = { Mode::BombDefuse, Mode::TeamDeathmatch, Mode::Elimination, Mode::VipAssassination };
	bool mp = true, sp = true;
	for( Mode m : teams ) { mp = mp && Applies( m, true ); sp = sp && !Applies( m, false ); }
	Check( mp, "Applies: the four team modes in multiplayer" );
	Check( sp, "Applies: none of them in single-player" );
	Check( !Applies( Mode::FreeForAll, true ) && !Applies( Mode::Classic, true ) && !Applies( Mode::Classic, false ), "Applies: free-for-all and classic never" );
	using tf_score_panel::PanelFor;
	const int tdm = (int)Mode::TeamDeathmatch, bomb = (int)Mode::BombDefuse;
	const int freeze = (int)tf_round_rules::Phase::Freeze, live = (int)tf_round_rules::Phase::Live;
	Check( Shown( (int)tf_score_panel::Panel::Teams ) && !Shown( (int)tf_score_panel::Panel::None ) && !Shown( (int)tf_score_panel::Panel::FreeForAll ), "Shown: only the team frames" );
	Check( !Shown( (int)PanelFor( tdm, freeze, true, false )) && Shown( (int)PanelFor( tdm, live, true, false )), "Shown: team deathmatch Freeze no, Live yes" );
	Check( Shown( (int)PanelFor( bomb, freeze, true, false )), "Shown: bomb defuse Freeze yes" );
	Check( !Shown( (int)PanelFor( bomb, (int)tf_round_rules::Phase::Idle, true, false )), "Shown: an idle round no" );
	Check( !Shown( (int)PanelFor( bomb, live, false, false )), "Shown: single-player no" );
}

void TestSubjects( void )
{
	Check( SubjectOf( 1, true ) && SubjectOf( 2, true ), "SubjectOf: both teams" );
	Check( !SubjectOf( 0, true ) && !SubjectOf( 3, true ) && !SubjectOf( 1, false ), "SubjectOf: team 0, team 3, not connected" );
	Check( AliveOf( true, false, 0 ), "AliveOf: alive" );
	Check( !AliveOf( false, false, 0 ) && !AliveOf( true, true, 0 ) && !AliveOf( true, false, 2 ), "AliveOf: dead, spectating, iuser1" );
}

void TestWire( void )
{
	unsigned char buf[80];
	List a; a.n = 0;
	Check( Encode( a, buf, sizeof( buf )) == 1 && buf[0] == 0, "Encode: empty list is one byte" );
	List d;
	Check( Decode( buf, 1, d ) && d.n == 0, "Decode: empty round trip" );
	Add( a, 5, 2, true );
	List b;
	Check( Decode( buf, Encode( a, buf, sizeof( buf )), b ) && b.n == 1 && b.e[0].index == 5 && b.e[0].team == 2 && b.e[0].alive, "Decode: one entry SF alive" );
	List c; c.n = 0;
	for( int i = 1; i <= 32; i++ ) Add( c, 33 - i, i % 2 ? 1 : 2, i % 3 == 0 );
	List r;
	const int len = Encode( c, buf, sizeof( buf ));
	bool same = Decode( buf, len, r ) && len == 65 && Same( c, r );
	Check( same, "Encode / Decode: 32 entries keep the order, teams and alive bits" );
	Check( Encode( c, buf, 0 ) == 0, "Encode: outSize 0 writes nothing" );
	Check( Encode( c, buf, 7 ) == 7 && buf[0] == 3, "Encode: a small buffer clamps n" );
	Check( !Decode( buf, 0, r ) && r.n == 0, "Decode: empty buffer false" );
	buf[0] = 2; buf[1] = 1; buf[2] = 1;
	Check( !Decode( buf, 3, r ) && r.n == 0, "Decode: short body false" );
	buf[0] = 33;
	Check( !Decode( buf, 80, r ), "Decode: n 33 false" );
	unsigned char t0[3] = { 1, 4, 0 }, t3[3] = { 1, 4, 3 }, i0[3] = { 1, 0, 1 }, i33[3] = { 1, 33, 1 }, dup[5] = { 2, 4, 1, 4, 2 };
	Check( !Decode( t0, 3, r ) && !Decode( t3, 3, r ), "Decode: team 0 and 3 false" );
	Check( !Decode( i0, 3, r ) && !Decode( i33, 3, r ), "Decode: index 0 and 33 false" );
	Check( !Decode( dup, 5, r ) && r.n == 0, "Decode: an index twice false" );
	unsigned char both[5] = { 2, 4, 5, 9, 2 };
	Check( Decode( both, 5, r ) && r.e[0].team == 1 && r.e[0].alive && r.e[1].team == 2 && !r.e[1].alive, "Decode: both teams and the alive bit" );
}

void TestSame( void )
{
	List a, b; a.n = b.n = 0;
	Add( a, 1, 1, true ); Add( a, 2, 2, true );
	Add( b, 1, 1, true ); Add( b, 2, 2, true );
	Check( Same( a, b ), "Same: identical" );
	List c; c.n = 0; Add( c, 2, 2, true ); Add( c, 1, 1, true );
	Check( !Same( a, c ), "Same: another order is not the same (a place change is sent)" );
	b.e[1].alive = false;
	Check( !Same( a, b ), "Same: one alive flag" );
	b.e[1].alive = true; b.e[1].team = 1;
	Check( !Same( a, b ), "Same: one team" );
	b.e[1].team = 2; b.n = 1;
	Check( !Same( a, b ), "Same: one entry removed" );
}

void TestPlaces( void )
{
	Places p;
	ResetPlaces( p );
	UpdatePlace( p, 3, 2, true ); UpdatePlace( p, 1, 2, true ); UpdatePlace( p, 7, 2, true );
	Check( Order( p, 2, "3,1,7" ), "Places: join order, not slot order" );
	for( int i = 0; i < 5; i++ ) { UpdatePlace( p, 3, 2, true ); UpdatePlace( p, 1, 2, true ); UpdatePlace( p, 7, 2, true ); }
	Check( Order( p, 2, "3,1,7" ), "Places: death / spawn / round restart (same team every frame) keep the order" );
	UpdatePlace( p, 1, 0, false );
	Check( Order( p, 2, "3,7" ), "Places: a leave closes the gap" );
	UpdatePlace( p, 5, 1, true ); UpdatePlace( p, 6, 1, true );
	UpdatePlace( p, 3, 1, true );
	Check( Order( p, 1, "5,6,3" ) && Order( p, 2, "7" ), "Places: a team change goes outermost of the new team" );
	UpdatePlace( p, 7, 0, true ); UpdatePlace( p, 8, 2, true ); UpdatePlace( p, 7, 2, true );
	Check( Order( p, 2, "8,7" ), "Places: spectator and back is outermost again" );
	UpdatePlace( p, 5, 0, false ); UpdatePlace( p, 5, 1, true );
	Check( Order( p, 1, "6,3,5" ), "Places: a reconnect in the same slot is outermost" );
	ResetPlaces( p );
	Check( Order( p, 1, "" ) && Order( p, 2, "" ) && p.next == 0, "Places: ResetPlaces" );
	for( int i = 1; i <= 32; i++ ) UpdatePlace( p, i, i % 2 ? 1 : 2, true );
	unsigned char o1[32], o2[32];
	Check( PlaceOrder( p, 1, o1, 32 ) + PlaceOrder( p, 2, o2, 32 ) == 32, "Places: 32 players, every index once" );
	UpdatePlace( p, 0, 1, true ); UpdatePlace( p, 33, 1, true );
	Check( PlaceOrder( p, 1, o1, 32 ) == 16, "Places: an index out of range is ignored" );
	Check( PlaceOrder( p, 1, o1, 4 ) == 4, "PlaceOrder: max limits the count" );
}

void TestSplitRows( void )
{
	List l; l.n = 0;
	Add( l, 4, 1, true ); Add( l, 2, 2, false ); Add( l, 9, 1, false ); Add( l, 3, 2, true ); Add( l, 6, 2, true );
	Side sf, reb;
	Split( l, sf, reb );
	Check( sf.n == 3 && sf.alive == 2 && sf.e[0].index == 2 && sf.e[1].index == 3 && sf.e[2].index == 6 && reb.n == 2 && reb.alive == 1 && reb.e[0].index == 4 && reb.e[1].index == 9, "Split: keeps the list order per team, counts and alive counts" );
	List e; e.n = 0;
	Split( e, sf, reb );
	Check( sf.n == 0 && reb.n == 0 && sf.alive == 0, "Split: an empty list" );
	Check( Rows( 0 ) == 0 && Rows( 1 ) == 1 && Rows( 8 ) == 1 && Rows( 9 ) == 2 && Rows( 16 ) == 2 && Rows( 32 ) == 4, "Rows" );
}

bool Overlap( const hud_style::Rect &a, const hud_style::Rect &b )
{
	return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

void TestLayout( void )
{
	using namespace hud_panels;
	const int sizes[][2] = { { 640, 480 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 } };
	const int counts[][2] = { { 0, 0 }, { 1, 1 }, { 5, 5 }, { 8, 9 }, { 16, 16 }, { 32, 0 } };
	bool squares = true, inner = true, outward = true, noOverlap = true, firstRow = true, perRow = true, pitchOk = true, mirror = true, onScreen = true, emptyOk = true;
	for( const auto &sz : sizes )
		for( const auto &c : counts )
		{
			Metrics m; memset( &m, 0, sizeof( m )); m.screenW = sz[0]; m.screenH = sz[1]; m.hudScale = 1.0f;
			const MarksLayout L = LayoutMarks( m, c[0], c[1] );
			const ClockLayout a = ScoreAnchor( m );
			const TdmLayout t = LayoutTdm( m, a, 0 );
			if( c[0] == 0 && c[1] == 0 && ( L.bounds.w != 0 || L.bounds.h != 0 )) emptyOk = false;
			for( int k = 0; k < c[0]; k++ )
			{
				const hud_style::Rect &r = L.sf[k];
				if( r.w != r.h || r.w != L.side ) squares = false;
				if( k == 0 && r.x + r.w != t.sf.x + t.sf.w ) inner = false;
				if( k > 0 && k % kPerRow != 0 && !( r.x + r.w + L.gap == L.sf[k - 1].x && r.y == L.sf[k - 1].y )) outward = false;
				if( k % kPerRow == 0 && k > 0 && !( r.x == L.sf[0].x && r.y == L.sf[0].y + ( k / kPerRow ) * ( L.side + L.gap ))) pitchOk = false;
				if( r.y != t.sf.y + t.sf.h + RowPad( m.screenH ) + ( k / kPerRow ) * ( L.side + L.gap )) firstRow = false;
				if( Overlap( r, a.box ) || Overlap( r, t.sf ) ) noOverlap = false;
				for( int j = 0; j < k; j++ ) if( Overlap( r, L.sf[j] )) noOverlap = false;
				if( r.x < 0 || r.y < 0 || r.x + r.w > m.screenW || r.y + r.h > m.screenH ) onScreen = false;
				if( k % kPerRow >= kPerRow ) perRow = false;
				if( ( k / kPerRow ) >= Rows( c[0] )) perRow = false;
			}
			for( int k = 0; k < c[1]; k++ )
			{
				const hud_style::Rect &r = L.rebel[k];
				if( k == 0 && r.x != t.rebel.x ) inner = false;
				if( k > 0 && k % kPerRow != 0 && !( r.x == L.rebel[k - 1].x + L.side + L.gap && r.y == L.rebel[k - 1].y )) outward = false;
				if( Overlap( r, a.box ) || Overlap( r, t.rebel ) ) noOverlap = false;
				for( int j = 0; j < k; j++ ) if( Overlap( r, L.rebel[j] )) noOverlap = false;
				if( r.x < 0 || r.y < 0 || r.x + r.w > m.screenW || r.y + r.h > m.screenH ) onScreen = false;
				if( k < c[0] && abs(( r.x * 2 + r.w ) + ( L.sf[k].x * 2 + L.sf[k].w ) - 2 * ( a.box.x * 2 + a.box.w )) > 2 ) mirror = false;	// about the middle frame's centre, within 1 px
			}
		}
	Check( squares, "LayoutMarks: every mark is a square of the layout side" );
	Check( inner, "LayoutMarks: place 0 is on the frame's inner edge, both teams" );
	Check( outward, "LayoutMarks: place k + 1 is outward of place k in the same row" );
	Check( pitchOk, "LayoutMarks: a new row starts at place 0's x, one pitch down" );
	Check( noOverlap, "LayoutMarks: no mark overlaps the middle frame, its own frame or another mark" );
	Check( firstRow, "LayoutMarks: the first row is the score bottom + RowPad" );
	Check( perRow, "LayoutMarks: at most 8 per row" );
	Check( mirror, "LayoutMarks: SF and REB are mirror images about the middle frame within 1 px" );
	Check( onScreen, "LayoutMarks: every mark is inside the screen" );
	Check( emptyOk, "LayoutMarks: empty bounds for no marks" );
	Metrics m; memset( &m, 0, sizeof( m )); m.screenW = 1600; m.screenH = 900; m.hudScale = 1.0f;
	const MarksLayout L = LayoutMarks( m, 5, 5 );
	Check( L.gap >= 2 && L.side == (int)floorf( kMarkSideOfFrame * (float)LayoutTdm( m, ScoreAnchor( m ), 0 ).sf.h + 0.5f ) && kMarkSideOfFrame == 0.125f && kMarkGapOfSide == 0.35f, "LayoutMarks: side = 12.5 % of the frame height (25 % of the first 0.50, human 2026-12-24), gap at least 2" );
	const MarksLayout L2 = LayoutMarks( m, 12, 12 );
	Check( L2.bounds.h == 2 * L2.side + L2.gap && L2.bounds.h > L.bounds.h, "LayoutMarks: two rows are one pitch taller" );
}

void TestNeighbours( void )
{
	using namespace hud_panels;
	Metrics m; memset( &m, 0, sizeof( m )); m.screenW = 1600; m.screenH = 900; m.hudScale = 1.0f;
	MarksLayout none; memset( &none, 0, sizeof( none ));
	const Rect r = MatchHudBounds( m, none ), s = ScoreHudBounds( m );
	Check( r.x == s.x && r.y == s.y && r.w == s.w && r.h == s.h, "MatchHudBounds: no marks equals the score bounds" );
	Check( ScoreboardTopFor( m, r ) == ScoreboardTop( m, true ), "ScoreboardTopFor: no marks equals ScoreboardTop( true )" );
	const MarksLayout two = LayoutMarks( m, 12, 12 );
	const Rect q = MatchHudBounds( m, two );
	Check( q.y == s.y && q.y + q.h == two.sf[8].y + two.side && ScoreboardTopFor( m, q ) == q.y + q.h + Margin( m.screenH ), "ScoreboardTopFor: below the second row + Margin" );
	Check( ScoreboardTopFor( m, Rect{ 0, 0, 0, 0 } ) == kScoreboardTop, "ScoreboardTopFor: an empty rect gives 15" );
}

void TestCoverage( void )
{
	using namespace hud_panels;
	const int S = 20;
	bool inRange = true;
	for( int y = -1; y <= S; y++ ) for( int x = -1; x <= S; x++ )
	{
		const int a = MarkCoverage( x, y, S, MarkShape::Square ), b = MarkCoverage( x, y, S, MarkShape::Cross );
		if( a < 0 || a > 255 || b < 0 || b > 255 ) inRange = false;
	}
	Check( inRange, "MarkCoverage: every value 0..255" );
	Check( MarkCoverage( 10, 10, S, MarkShape::Square ) == 255 && MarkCoverage( 2, 2, S, MarkShape::Square ) == 255 && MarkCoverage( S - 3, S - 3, S, MarkShape::Square ) == 255 &&
		MarkCoverage( 2, S - 3, S, MarkShape::Square ) == 255 && MarkCoverage( S - 3, 2, S, MarkShape::Square ) == 255, "MarkCoverage: Square full at the centre and 2 px inside each corner" );
	Check( MarkCoverage( -1, 5, S, MarkShape::Square ) == 0 && MarkCoverage( S, 5, S, MarkShape::Square ) == 0 && MarkCoverage( 5, -1, S, MarkShape::Square ) == 0 && MarkCoverage( 5, S, S, MarkShape::Square ) == 0, "MarkCoverage: Square zero outside" );
	const int e = MarkCoverage( 0, 5, S, MarkShape::Square );
	Check( e > 0 && e < 255, "MarkCoverage: Square edge pixel between" );
	Check( MarkCoverage( 7, 7, S, MarkShape::Cross ) > 200 && MarkCoverage( 12, 7, S, MarkShape::Cross ) > 200 && MarkCoverage( 7, 12, S, MarkShape::Cross ) > 200, "MarkCoverage: Cross ink on both diagonals" );
	Check( MarkCoverage( 10, 0, S, MarkShape::Cross ) == 0 && MarkCoverage( 0, 10, S, MarkShape::Cross ) == 0 && MarkCoverage( 0, 0, S, MarkShape::Cross ) == 0 && MarkCoverage( S - 1, S - 1, S, MarkShape::Cross ) == 0 && MarkCoverage( 10, 4, S, MarkShape::Cross ) == 0, "MarkCoverage: Cross none at the mid-edges, corners and between the arms" );
	{
		Metrics m; memset( &m, 0, sizeof( m )); m.screenW = 1600; m.screenH = 900; m.hudScale = 1.0f;
		const int s = LayoutMarks( m, 1, 1 ).side;	// the real size at 1600 x 900: the X must show on its diagonals
		bool x = s >= 4;
		for( int i = 0; i < s; i++ ) x = x && MarkCoverage( i, i, s, MarkShape::Cross ) > 200 && MarkCoverage( s - 1 - i, i, s, MarkShape::Cross ) > 200;
		Check( x, "MarkCoverage: the X is solid on both diagonals at the real (small) size" );
	}
	Check( MarkCoverage( 3, 3, 0, MarkShape::Square ) == 0 && MarkCoverage( 3, 3, -4, MarkShape::Cross ) == 0, "MarkCoverage: side <= 0 gives 0" );
}

void TestDeadTag( void )
{
	List l; l.n = 0;
	Add( l, 3, 2, false ); Add( l, 5, 1, true );
	Check( ShowsDeadTag( l, 3 ) && !ShowsDeadTag( l, 5 ) && !ShowsDeadTag( l, 9 ), "ShowsDeadTag: listed dead true, listed alive false, not listed false" );
	List e; e.n = 0;
	Check( !ShowsDeadTag( e, 3 ), "ShowsDeadTag: an empty list (FFA / classic / SP) false" );
	Tag t[2];
	Check( RowTags( true, true, t ) == 2 && t[0] == Tag::Dead && t[1] == Tag::Vip, "RowTags: dead VIP is Dead then Vip" );
	Check( RowTags( false, true, t ) == 1 && t[0] == Tag::Dead, "RowTags: dead only" );
	Check( RowTags( true, false, t ) == 1 && t[0] == Tag::Vip, "RowTags: VIP only" );
	Check( RowTags( false, false, t ) == 0, "RowTags: none" );
}

void TestStore( void )
{
	unsigned char good[5] = { 2, 4, 5, 9, 2 };
	gHUD.m_PlayerMarks.MsgFunc_TFMarks( "TFMarks", 5, good );
	const List &l = gHUD.m_PlayerMarks.Marks();
	Check( l.n == 2 && l.e[0].index == 4 && l.e[0].team == 1 && l.e[0].alive && l.e[1].index == 9 && l.e[1].team == 2 && !l.e[1].alive, "client store: a good body sets the list" );
	unsigned char bad[3] = { 1, 4, 0 };
	gHUD.m_PlayerMarks.MsgFunc_TFMarks( "TFMarks", 3, bad );
	Check( gHUD.m_PlayerMarks.Marks().n == 0, "client store: a bad body clears it" );
	gHUD.m_PlayerMarks.MsgFunc_TFMarks( "TFMarks", 5, good );
	gHUD.m_PlayerMarks.VidInit();
	Check( gHUD.m_PlayerMarks.Marks().n == 0, "client store: VidInit clears it" );
}

void TestPlayerMarksSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestApplies();
	TestSubjects();
	TestWire();
	TestSame();
	TestPlaces();
	TestSplitRows();
	TestLayout();
	TestNeighbours();
	TestCoverage();
	TestDeadTag();
	TestStore();
	gEngfuncs.Con_Printf( "tf_playermarks_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_PlayerMarks_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_playermarks_selftest", TestPlayerMarksSelfTest_f );
}

#endif // TF_DEV_TESTS
