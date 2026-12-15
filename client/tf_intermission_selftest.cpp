/*
tf_intermission_selftest.cpp - tf_intermission_selftest and tf_dev_intermission_dump (Tactical Force P15be.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_intermission_view.h"
#include <vector>

using namespace tf_intermission_view;

extern void TF_IntermissionDump( void );	// r_view.cpp

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

unsigned g_lcg = 12345u;
unsigned NextDraw( void )
{
	g_lcg = g_lcg * 1664525u + 1013904223u;
	return g_lcg >> 4;
}

std::vector<SpotCandidate> MakeList( const std::vector<bool> &present )
{
	std::vector<SpotCandidate> v( present.size());
	for( size_t i = 0; i < v.size(); i++ )
	{
		v[i].entIndex = 100 + (int)i;
		v[i].present = present[i];
		v[i].origin[0] = (float)i; v[i].origin[1] = 0; v[i].origin[2] = 0;
		v[i].angles[0] = 0; v[i].angles[1] = 0; v[i].angles[2] = 0;
	}
	return v;
}

void TestChooseNone( void )
{
	const unsigned draws[] = { 0u, 1u, 12345u, 0xFFFFFFFFu };
	std::vector<SpotCandidate> none = MakeList( { false, false, false, false } );
	bool ok = true;
	for( unsigned d : draws )
		ok = ok && ChooseSpot( nullptr, 4, d ) == -1 && ChooseSpot( none.data(), 0, d ) == -1 && ChooseSpot( none.data(), -3, d ) == -1 && ChooseSpot( none.data(), 4, d ) == -1;
	Check( ok, "ChooseSpot none: nullptr, count 0, count -3, no present entry -> -1" );
}

void TestChooseOne( void )
{
	std::vector<SpotCandidate> one = MakeList( { true } );
	bool ok = ChooseSpot( one.data(), 1, 0u ) == 0 && ChooseSpot( one.data(), 1, 0xFFFFFFFFu ) == 0;
	for( int i = 0; i < 1000; i++ )
		ok = ok && ChooseSpot( one.data(), 1, NextDraw()) == 0;
	Check( ok, "ChooseSpot one: 1 present entry -> 0 for 1000 draws including 0 and 0xFFFFFFFF" );
}

void TestChooseSeveral( void )
{
	std::vector<SpotCandidate> five = MakeList( { true, true, true, true, true } );
	int hits[5] = { 0, 0, 0, 0, 0 };
	bool inRange = true;
	for( int i = 0; i < 10000; i++ )
	{
		int c = ChooseSpot( five.data(), 5, NextDraw());
		if( c < 0 || c >= 5 ) { inRange = false; continue; }
		hits[c]++;
	}
	bool spread = true;
	for( int i = 0; i < 5; i++ )
		spread = spread && hits[i] >= 1500 && hits[i] <= 2500;
	Check( inRange, "ChooseSpot several: 5 present, 10000 draws always in [0, 5)" );
	Check( spread, "ChooseSpot several: every index reached, each between 15 % and 25 % of the draws" );
}

void TestChooseGaps( void )
{
	std::vector<SpotCandidate> gaps = MakeList( { false, true, false, true, false } );
	bool only = true, got1 = false, got3 = false;
	for( int i = 0; i < 2000; i++ )
	{
		int c = ChooseSpot( gaps.data(), 5, NextDraw());
		if( c == 1 ) got1 = true;
		else if( c == 3 ) got3 = true;
		else only = false;
	}
	Check( only && got1 && got3, "ChooseSpot gaps: {F,T,F,T,F} -> only 1 or 3, both reached, never an absent one" );
}

void TestChooseMany( void )
{
	std::vector<SpotCandidate> many = MakeList( std::vector<bool>( 40, true ));
	std::vector<int> hits( 40, 0 );
	bool inRange = true;
	for( int i = 0; i < 20000; i++ )
	{
		int c = ChooseSpot( many.data(), 40, NextDraw());
		if( c < 0 || c >= 40 ) { inRange = false; continue; }
		hits[c]++;
	}
	bool all = true;
	for( int h : hits ) all = all && h > 0;
	Check( inRange && all, "ChooseSpot more than 16: 40 present -> always in [0, 40), every index reached over 20000 draws" );
}

void TestResolveAndNames( void )
{
	Check( Resolve( 2, true ) == Source::Spot && Resolve( 2, false ) == Source::Spot && Resolve( -1, true ) == Source::PlayerView && Resolve( -1, false ) == Source::PreviousFrame,
		"Resolve: (2,true) Spot, (2,false) Spot, (-1,true) PlayerView, (-1,false) PreviousFrame" );
	Check( !strcmp( SourceName( Source::Spot ), "spot" ) && !strcmp( SourceName( Source::PlayerView ), "player-view" ) && !strcmp( SourceName( Source::PreviousFrame ), "previous-frame" )
		&& !strcmp( SourceName( (Source)7 ), "?" ), "SourceName: three names and (Source)7 -> ?" );
}

void TestLatch( void )
{
	Latch l;
	bool ok = !l.Begin( false ) && !l.Has();
	ok = ok && l.Begin( true ) && !l.Begin( true );
	ok = ok && !l.Begin( false ) && l.Begin( true );
	Check( ok && l.Serial() == 2, "Latch begin: new latch false; true on the first intermission frame; false again; a new intermission true; Serial 2" );

	Latch r;
	bool ok2 = r.Begin( true ) && !r.Begin( true );
	r.Reset();
	ok2 = ok2 && r.Begin( true ) && r.Serial() == 2;
	Check( ok2, "Latch reset: inside an intermission Reset() then Begin(true) is true again; Serial not reset" );

	Latch s;
	float o[3] = { 1, 2, 3 }, a[3] = { 4, 5, 6 };
	s.Begin( true );
	s.Store( Source::Spot, 77, o, a );
	o[0] = 99; a[2] = 99;
	bool ok3 = s.Has() && s.Kind() == Source::Spot && s.EntIndex() == 77 && s.Origin()[0] == 1 && s.Origin()[2] == 3 && s.Angles()[0] == 4 && s.Angles()[2] == 6;
	s.Begin( false );
	ok3 = ok3 && !s.Has();
	Check( ok3, "Latch store: copies the values; Begin(false) clears Has()" );
}

void TestPlayerEye( void )
{
	const float sim[3] = { 1, 2, 3 }, vh[3] = { 0, 0, 28 }, org[3] = { 10, 20, 30 };
	float out[3] = { -1, -1, -1 };
	bool ok = PlayerEye( true, sim, vh, false, nullptr, 17.25f, out ) == EyeSource::Predicted && out[0] == 1 && out[1] == 2 && out[2] == 31;
	out[0] = out[1] = out[2] = -1;
	ok = ok && PlayerEye( true, sim, vh, true, org, 17.25f, out ) == EyeSource::Predicted && out[0] == 1 && out[2] == 31;
	Check( ok, "PlayerEye predicted: simorg + viewheight, whatever the packet arguments" );

	out[0] = out[1] = out[2] = -1;
	Check( PlayerEye( false, sim, vh, true, org, 17.25f, out ) == EyeSource::Packet && out[0] == 10 && out[1] == 20 && out[2] == 47.25f, "PlayerEye packet: packet origin + stand eye height" );

	out[0] = out[1] = out[2] = 555;
	bool none = PlayerEye( false, sim, vh, false, org, 17.25f, out ) == EyeSource::None && out[0] == 555 && out[1] == 555 && out[2] == 555;
	none = none && PlayerEye( false, nullptr, nullptr, false, nullptr, 17.25f, out ) == EyeSource::None && PlayerEye( true, nullptr, nullptr, false, nullptr, 17.25f, out ) == EyeSource::None;
	none = none && out[0] == 555 && out[2] == 555;
	Check( none, "PlayerEye none: not predicted and no packet -> None, out untouched; all nulls -> None" );

	out[0] = out[1] = out[2] = -1;
	Check( PlayerEye( true, nullptr, vh, true, org, 17.25f, out ) == EyeSource::Packet && out[2] == 47.25f && PlayerEye( true, sim, vh, true, nullptr, 1.0f, out ) == EyeSource::Predicted
		&& PlayerEye( false, sim, vh, true, org, 1.0f, nullptr ) == EyeSource::None, "PlayerEye: predicted with a null simorg falls to the packet; null out -> None" );

	Check( !strcmp( EyeSourceName( EyeSource::None ), "-" ) && !strcmp( EyeSourceName( EyeSource::Predicted ), "predicted" ) && !strcmp( EyeSourceName( EyeSource::Packet ), "packet" )
		&& !strcmp( EyeSourceName( (EyeSource)9 ), "?" ), "EyeSourceName: -, predicted, packet; unknown -> ?" );

	Latch l;
	l.Reset();
	Check( l.Begin( true ) && l.Serial() == 1, "Joiner sequence: a new Latch, Reset(), Begin(true) on the first drawn frame chooses" );
}

void TestAgain( void )
{
	std::vector<SpotCandidate> four = MakeList( { true, true, true, true } );
	Latch l;
	bool stable = true;
	bool seen[4] = { false, false, false, false };
	for( int n = 0; n < 50; n++ )
	{
		l.Begin( false );
		bool begin = l.Begin( true );
		if( !begin ) { stable = false; break; }
		int c = ChooseSpot( four.data(), 4, NextDraw());
		if( c < 0 ) { stable = false; break; }
		seen[c] = true;
		l.Store( Source::Spot, four[c].entIndex, four[c].origin, four[c].angles );
		for( int f = 0; f < 20; f++ )
			if( l.Begin( true ) || l.EntIndex() != four[c].entIndex ) stable = false;
	}
	int distinct = 0;
	for( bool b : seen ) if( b ) distinct++;
	Check( stable && distinct >= 2, "New intermission chooses again: 50 intermissions over 4 spots reach >= 2 spots; each keeps its spot for 20 more frames" );
}

void TestIntermissionSelfTest_f( void )
{
	g_passed = g_failed = 0;
	g_lcg = 12345u;
	TestChooseNone();
	TestChooseOne();
	TestChooseSeveral();
	TestChooseGaps();
	TestChooseMany();
	TestResolveAndNames();
	TestLatch();
	TestPlayerEye();
	TestAgain();
	gEngfuncs.Con_Printf( "tf_intermission_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void Dump_f( void )
{
	TF_IntermissionDump();
}
}

void TF_Intermission_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_intermission_selftest", TestIntermissionSelfTest_f );
	gEngfuncs.pfnAddCommand( "tf_dev_intermission_dump", Dump_f );
}

#endif // TF_DEV_TESTS
