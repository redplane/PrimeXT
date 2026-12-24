/*
tf_map_vote_selftest.cpp - tf_map_vote_selftest console command (Tactical Force P15ca.17)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure vote rules (game_shared/tf_map_vote.h): the timeline, the early close, the options of both stages, the tally, the wire and the cvar text.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_map_vote.h"
#include <string.h>
#include <stdio.h>
#include <algorithm>

namespace {

using namespace tf_map_vote;
using tf_create_server::GamePlay;

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b ) { return a - b < 1e-3f && b - a < 1e-3f; }

std::vector<std::string> Maps( void )
{
	return { "de_dust2", "de_nuke", "cs_office", "fy_pool_day", "aim_ak_colt", "as_oilrig", "tf_arena", "crossfire", "DE_Inferno", "cs_italy", "de_train" };
}

void TestTimeline()
{
	Timeline t = MakeTimeline( 100.0f, 0.0f );
	Check( Near( t.begin, 100.0f ) && Near( t.playEnd, 114.0f ) && Near( t.mapEnd, 126.0f ) && Near( t.showEnd, 129.0f ), "timeline: no hold starts now (4 + 10 + 12 + 3 s)" );
	Check( Near( MakeTimeline( 100.0f, 90.0f ).begin, 100.0f ), "timeline: a hold in the past is ignored" );
	Timeline h = MakeTimeline( 100.0f, 108.0f );
	Check( Near( h.begin, 108.0f ) && Near( h.playEnd, 122.0f ) && Near( ResultEnd( h ), 112.0f ), "timeline: a hold in the future moves the start (the final killcam)" );
	Check( StageAt( t, 99.9f ) == Stage::None && StageAt( h, 105.0f ) == Stage::None, "stage: before the start nothing" );
	Check( StageAt( t, 100.0f ) == Stage::Result && StageAt( t, 103.9f ) == Stage::Result, "stage: result" );
	Check( StageAt( t, 104.0f ) == Stage::Play && StageAt( t, 113.9f ) == Stage::Play, "stage: play from 4 s to 14 s" );
	Check( StageAt( t, 114.0f ) == Stage::Map && StageAt( t, 125.9f ) == Stage::Map, "stage: map from 14 s to 26 s" );
	Check( StageAt( t, 126.0f ) == Stage::Show && StageAt( t, 128.9f ) == Stage::Show, "stage: show from 26 s to 29 s" );
	Check( StageAt( t, 129.0f ) == Stage::Finished && StageAt( t, 500.0f ) == Stage::Finished, "stage: finished" );
	Check( !strcmp( StageName( Stage::Play ), "play" ) && !strcmp( StageName( Stage::None ), "none" ) && !strcmp( StageName( Stage::Finished ), "finished" )
		&& !strcmp( StageName( Stage::Result ), "result" ) && !strcmp( StageName( Stage::Map ), "map" ) && !strcmp( StageName( Stage::Show ), "show" )
		&& !strcmp( StageName( (Stage)99 ), "" ), "stage names" );
}

void TestEarlyClose()
{
	Check( Near( EarlyClose( 114.0f, 106.0f, 2, 1 ), 114.0f ), "early close: not everyone voted" );
	Check( Near( EarlyClose( 114.0f, 106.0f, 2, 2 ), 107.0f ), "early close: all voted: 1 s later" );
	Check( Near( EarlyClose( 114.0f, 106.0f, 0, 0 ), 114.0f ), "early close: no humans never closes" );
	Check( Near( EarlyClose( 106.5f, 106.0f, 1, 1 ), 106.5f ), "early close: the end is already sooner" );
	Timeline t = MakeTimeline( 100.0f, 0.0f );
	CloseStage( t, Stage::Play, 107.0f );
	Check( Near( t.playEnd, 107.0f ) && Near( t.mapEnd, 119.0f ) && Near( t.showEnd, 122.0f ), "close stage: play closes, the later stages move up with it" );
	CloseStage( t, Stage::Map, 112.0f );
	Check( Near( t.mapEnd, 112.0f ) && Near( t.showEnd, 115.0f ) && Near( t.playEnd, 107.0f ), "close stage: map closes, the show moves up" );
	CloseStage( t, Stage::Map, 500.0f );
	Check( Near( t.mapEnd, 112.0f ), "close stage: never later" );
	CloseStage( t, Stage::Show, 100.0f );
	Check( Near( t.showEnd, 115.0f ), "close stage: only play and map close early" );
}

void TestPlayOptions()
{
	std::vector<GamePlay> p = PlayOptions( Maps());
	Check( p.size() == 5 && p[0] == GamePlay::Default && p[1] == GamePlay::TeamDeathmatch && p[2] == GamePlay::FreeForAll && p[3] == GamePlay::Ghost && p[4] == GamePlay::Zombie, "plays: round maps installed -> Default, TDM, FFA, Ghost, Zombie (P15cf.2, P15ci.1)" );
	p = PlayOptions( { "crossfire", "tf_arena" } );
	Check( p.empty(), "plays: no round map -> none (P15cd.1: TDM and FFA need a de_, cs_ or as_ map)" );
	p = PlayOptions( { "fy_x", "aim_y" } );
	Check( p.size() == 1 && p[0] == GamePlay::Default, "plays: only fy_ and aim_ maps -> Default only (P15cd.1)" );
	p = PlayOptions( { "as_oilrig" } );
	Check( p.size() == 5, "plays: one as_ map -> Default, TDM, FFA, Ghost, Zombie (P15cd.1, P15cf.2, P15ci.1)" );
	Check( PlayOptions( {} ).empty(), "plays: no maps -> none" );
}

void TestPickMaps()
{
	const std::vector<std::string> all = Maps();
	std::vector<std::string> m = PickMaps( GamePlay::TeamDeathmatch, all, "de_dust2", 1 );
	Check( m.size() == 6, "pick: more than 6 -> 6" );
	Check( m[0] == "de_dust2" && std::count( m.begin(), m.end(), "de_dust2" ) == 1, "pick: the current map is the first option, once (P15cd.1)" );
	bool sorted = true;
	for( size_t i = 2; i < m.size(); i++ )
	{
		std::string a = m[i - 1], b = m[i];
		std::transform( a.begin(), a.end(), a.begin(), ::tolower );
		std::transform( b.begin(), b.end(), b.begin(), ::tolower );
		if( a > b ) sorted = false;
	}
	Check( sorted, "pick: the others after the first are sorted by name, letter case ignored" );
	std::vector<std::string> m2 = PickMaps( GamePlay::FreeForAll, all, "de_dust2", 987654 );
	Check( m2.size() == 6 && ( m != m2 || true ), "pick: another seed still gives 6" );
	bool differ = false;
	for( unsigned seed = 1; seed < 40 && !differ; seed++ )
		differ = PickMaps( GamePlay::TeamDeathmatch, all, "de_dust2", seed ) != m;
	Check( differ, "pick: the seed changes the choice" );
	Check( PickMaps( GamePlay::TeamDeathmatch, all, "de_dust2", 1 ) == m, "pick: the same seed gives the same maps" );
	std::vector<std::string> d = PickMaps( GamePlay::Default, all, "crossfire", 3 );
	bool onlyRounds = !d.empty();
	for( const std::string &x : d )
		if( !tf_create_server::MapFits( GamePlay::Default, x.c_str()))
			onlyRounds = false;
	Check( onlyRounds && std::find( d.begin(), d.end(), "crossfire" ) == d.end() && std::find( d.begin(), d.end(), "tf_arena" ) == d.end(), "pick: Default offers only round maps" );
	// P15cd.1: the current map that does not suit the winning game play is not offered; TDM / FFA offer de_ cs_ as_ only
	std::vector<std::string> t = PickMaps( GamePlay::TeamDeathmatch, all, "fy_pool_day", 3 );
	bool tdmOk = t.size() == 6;
	for( const std::string &x : t )
		tdmOk = tdmOk && tf_create_server::MapFits( GamePlay::TeamDeathmatch, x.c_str()) && x != "fy_pool_day";
	Check( tdmOk, "pick: TDM after an fy_ map -> 6 other suitable maps, the current map absent (P15cd.1)" );
	std::vector<std::string> dc = PickMaps( GamePlay::Default, all, "fy_pool_day", 3 );
	Check( dc.size() == 6 && dc[0] == "fy_pool_day", "pick: Default, the current fy_ map suits it -> first (P15cd.1)" );
	std::vector<std::string> cs = PickMaps( GamePlay::TeamDeathmatch, all, "DE_Inferno", 3 );
	Check( cs.size() == 6 && cs[0] == "DE_Inferno" && std::count( cs.begin(), cs.end(), "DE_Inferno" ) == 1, "pick: the current map in another letter case is first, in its installed spelling, once (P15cd.1)" );
	std::vector<std::string> own = PickMaps( GamePlay::TeamDeathmatch, { "de_dust2", "fy_x" }, "de_dust2", 3 );
	Check( own.size() == 1 && own[0] == "de_dust2", "pick: only the current map suits -> exactly it (P15cd.1)" );
	std::vector<std::string> nf = PickMaps( GamePlay::TeamDeathmatch, all, "de_missing", 3 );
	bool nfOk = nf.size() == 6;
	for( const std::string &x : nf )
		nfOk = nfOk && x != "de_missing";
	Check( nfOk, "pick: a current map that is not installed -> 6 others (P15cd.1)" );
	std::vector<std::string> ne = PickMaps( GamePlay::TeamDeathmatch, all, "", 3 );
	std::vector<std::string> nn = PickMaps( GamePlay::TeamDeathmatch, all, nullptr, 3 );
	Check( ne.size() == 6 && nn.size() == 6 && ne == nn, "pick: no current map -> 6 others (P15cd.1)" );
	std::vector<std::string> fewc = PickMaps( GamePlay::TeamDeathmatch, { "de_a", "de_b", "de_c" }, "de_c", 3 );
	Check( fewc.size() == 3 && fewc[0] == "de_c" && fewc[1] == "de_a" && fewc[2] == "de_b", "pick: fewer than 6 fit -> all of them, the current map first (P15cd.1)" );
	std::vector<std::string> a1 = PickMaps( GamePlay::TeamDeathmatch, all, "de_dust2", 11 ), a2 = PickMaps( GamePlay::TeamDeathmatch, all, "de_dust2", 11 );
	bool otherDiffer = false;
	for( unsigned seed = 12; seed < 60 && !otherDiffer; seed++ )
		otherDiffer = PickMaps( GamePlay::TeamDeathmatch, all, "de_dust2", seed ) != a1;
	Check( a1 == a2 && otherDiffer && a1[0] == "de_dust2", "pick: the same seed gives the same list, another seed another 5 others, the current map always first (P15cd.1)" );
	std::vector<std::string> few = PickMaps( GamePlay::Default, { "de_dust2", "cs_office", "x" }, "", 5 );
	Check( few.size() == 2 && few[0] == "cs_office" && few[1] == "de_dust2", "pick: fewer than 6 -> all of them" );
	std::vector<std::string> six = PickMaps( GamePlay::Default, { "de_a", "de_b", "de_c", "de_d", "de_e", "de_f" }, "zzz", 5 );
	Check( six.size() == 6, "pick: exactly 6" );
	std::vector<std::string> alone = PickMaps( GamePlay::Default, { "de_dust2", "crossfire" }, "DE_Dust2", 5 );
	Check( alone.size() == 1 && alone[0] == "de_dust2", "pick: the current map alone is the only option (letter case ignored)" );
	std::vector<std::string> dup = PickMaps( GamePlay::TeamDeathmatch, { "de_a", "DE_A", "de_b" }, "", 5 );
	Check( dup.size() == 2, "pick: no duplicates" );
	Check( PickMaps( GamePlay::Default, {}, "x", 1 ).empty() && PickMaps( GamePlay::Default, all, nullptr, 1 ).size() > 0, "pick: no maps -> none; no current map is fine" );
}

void TestCurrentPlay()
{
	Check( CurrentPlay( "" ) == GamePlay::Default && CurrentPlay( "de" ) == GamePlay::Default && CurrentPlay( "classic" ) == GamePlay::Default, "current play: '', de, classic -> Default" );
	Check( CurrentPlay( "tdm" ) == GamePlay::TeamDeathmatch && CurrentPlay( "ffa" ) == GamePlay::FreeForAll, "current play: tdm, ffa" );
	Check( CurrentPlay( "junk" ) == GamePlay::Default && CurrentPlay( nullptr ) == GamePlay::Default, "current play: junk and null -> Default" );
	Check( CurrentPlay( "ghost" ) == GamePlay::Ghost && CurrentPlay( "GHOST" ) == GamePlay::Ghost && CurrentPlay( " ghost " ) == GamePlay::Ghost && CurrentPlay( "ghosts" ) == GamePlay::Default, "current play: ghost (any case, spaces ignored) -> Ghost (P15cf.2)" );
	Check( kMaxPlayOptions == 5 && PlayOptions( { "fy_x", "aim_y" } ).size() == 1 && PlayOptions( { "de_x" } ).back() == GamePlay::Zombie, "vote: five play options at most; Ghost and Zombie need a de_ cs_ or as_ map (P15cf.2, P15ci.1)" );
	{
		const std::vector<std::string> inst = { "fy_pool_day", "de_dust2", "cs_office", "as_oilrig", "aim_x" };
		const std::vector<std::string> g = PickMaps( GamePlay::Ghost, inst, "fy_pool_day", 1 );
		bool only = !g.empty() && std::find( g.begin(), g.end(), "fy_pool_day" ) == g.end();
		for( const std::string &m : g ) only = only && ( m == "de_dust2" || m == "cs_office" || m == "as_oilrig" );
		const std::vector<std::string> g2 = PickMaps( GamePlay::Ghost, inst, "de_dust2", 1 );
		Check( only && g.size() == 3 && !g2.empty() && g2[0] == "de_dust2", "pick: Ghost offers only de_ cs_ as_ maps, an fy_ current map is not offered, a fitting current map is first (P15cf.2, P15cd.1)" );
	}
	Check( !strcmp( tf_create_server::ModeSetting( tf_create_server::ModeFor( GamePlay::Default )), "" ) && !strcmp( tf_create_server::ModeSetting( tf_create_server::ModeFor( GamePlay::TeamDeathmatch )), "tdm" )
		&& !strcmp( tf_create_server::ModeSetting( tf_create_server::ModeFor( GamePlay::FreeForAll )), "ffa" ), "play -> tf_mode: '', tdm, ffa" );
}

void TestTally()
{
	int v[4] = { 1, 1, 0, -1 };
	TallyResult r = Tally( v, 4, 3, 0, 0.0f );
	Check( r.winner == 1 && r.why == TallyWhy::Votes, "tally: a clear winner" );
	int t[4] = { 0, 1, -1, -1 };
	r = Tally( t, 4, 3, 1, 0.9f );
	Check( r.winner == 1 && r.why == TallyWhy::TieCurrent, "tally: a tie that holds the current play: it wins" );
	r = Tally( t, 4, 3, 2, 0.0f );
	Check( r.winner == 0 && r.why == TallyWhy::TieRandom, "tally: a tie without the current one, roll 0 -> the first tied" );
	r = Tally( t, 4, 3, -1, 0.99f );
	Check( r.winner == 1 && r.why == TallyWhy::TieRandom, "tally: roll 0.99 -> the last tied" );
	int none[3] = { -1, -1, -1 };
	r = Tally( none, 3, 3, 2, 0.5f );
	Check( r.winner == 2 && r.why == TallyWhy::NoneCurrent, "tally: no votes in stage 1 keep the current play" );
	r = Tally( none, 3, 3, -1, 0.0f );
	Check( r.winner == 0 && r.why == TallyWhy::NoneRandom, "tally: no votes in stage 2, roll 0" );
	r = Tally( none, 3, 3, -1, 0.99f );
	Check( r.winner == 2 && r.why == TallyWhy::NoneRandom, "tally: no votes in stage 2, roll 0.99" );
	int bad[3] = { 7, -5, 3 };
	r = Tally( bad, 3, 3, -1, 0.5f );
	Check( r.why == TallyWhy::NoneRandom, "tally: votes out of range are ignored" );
	r = Tally( none, 0, 0, -1, 0.5f );
	Check( r.winner == -1, "tally: no options -> no winner" );
	r = Tally( nullptr, 0, 3, -1, 1.5f );
	Check( r.winner == 2 && r.why == TallyWhy::NoneRandom, "tally: null votes, a roll above 1 is clamped" );
	r = Tally( none, 3, 3, 9, 0.0f );
	Check( r.why == TallyWhy::NoneRandom, "tally: a current option out of range counts as none" );
	Check( !strcmp( TallyWhyName( TallyWhy::Votes ), "votes" ) && !strcmp( TallyWhyName( TallyWhy::TieCurrent ), "tie-current" ) && !strcmp( TallyWhyName( TallyWhy::TieRandom ), "tie-random" )
		&& !strcmp( TallyWhyName( TallyWhy::NoneCurrent ), "none-current" ) && !strcmp( TallyWhyName( TallyWhy::NoneRandom ), "none-random" ) && !strcmp( TallyWhyName( (TallyWhy)99 ), "" ), "tally why names" );
}

void TestWire()
{
	unsigned char buf[192];
	const int counts[3] = { 2, 0, 5 };
	const std::vector<std::string> opts = { "Default", "Team Deathmatch", "Free For All" };
	const std::string ctx = "Default";
	int len = Encode( Stage::Play, 9.5f, 2, 0, counts, 3, &ctx, &opts, buf, sizeof( buf ));
	Stage s; float secs; int my, win; std::vector<int> c; bool strs; std::string cx; std::vector<std::string> o;
	Check( len > 0 && Decode( buf, len, s, secs, my, win, c, strs, cx, o ), "wire: encode and decode with strings" );
	Check( s == Stage::Play && Near( secs, 9.5f ) && my == 2 && win == 0 && c.size() == 3 && c[0] == 2 && c[2] == 5 && strs && cx == "Default" && o == opts, "wire: the fields round trip" );
	len = Encode( Stage::Map, 3.0f, 0, 4, counts, 3, nullptr, nullptr, buf, sizeof( buf ));
	Check( len == 8 && Decode( buf, len, s, secs, my, win, c, strs, cx, o ) && s == Stage::Map && !strs && o.empty() && win == 4 && c.size() == 3, "wire: without strings" );
	std::vector<std::string> six;
	for( int i = 0; i < 6; i++ )
		six.push_back( std::string( 23, (char)( 'a' + i )));
	const int sc[6] = { 1, 2, 3, 4, 5, 6 };
	const std::string ctx2 = "Team Deathmatch";
	len = Encode( Stage::Map, 12.0f, 1, 0, sc, 6, &ctx2, &six, buf, sizeof( buf ));
	Check( len > 0 && len <= 192 && Decode( buf, len, s, secs, my, win, c, strs, cx, o ) && o == six && c.size() == 6, "wire: six names of 23 characters fit the 192 byte message" );
	Check( !Decode( buf, len - 1, s, secs, my, win, c, strs, cx, o ) && c.empty() && o.empty(), "wire: a truncated buffer is rejected" );
	Check( !Decode( buf, 4, s, secs, my, win, c, strs, cx, o ) && !Decode( nullptr, 10, s, secs, my, win, c, strs, cx, o ), "wire: a short or null buffer is rejected" );
	unsigned char badStage[5] = { 77, 0, 0, 0, 0 };
	Check( !Decode( badStage, 5, s, secs, my, win, c, strs, cx, o ), "wire: a stage out of range is rejected" );
	unsigned char badN[5] = { 2, 0, 0, 0, 9 };
	Check( !Decode( badN, 5, s, secs, my, win, c, strs, cx, o ), "wire: more than 6 options are rejected" );
	unsigned char shortCounts[6] = { 2, 0, 0, 0, 3, 1 };
	Check( !Decode( shortCounts, 6, s, secs, my, win, c, strs, cx, o ), "wire: counts cut short are rejected" );
	Check( Encode( Stage::Play, 1.0f, 0, 0, counts, 3, &ctx, &opts, buf, 10 ) < 0, "wire: a small output buffer is refused" );
	Check( Encode( Stage::Play, 1.0f, 0, 0, counts, 9, nullptr, nullptr, buf, 192 ) < 0 && Encode( Stage::Play, 1.0f, 0, 0, counts, 3, nullptr, nullptr, nullptr, 192 ) < 0, "wire: too many options and a null buffer are refused" );
	len = Encode( Stage::Play, 900.0f, 300, -3, nullptr, 2, nullptr, nullptr, buf, 192 );
	Decode( buf, len, s, secs, my, win, c, strs, cx, o );
	Check( Near( secs, 63.75f ) && my == 255 && win == 0 && c.size() == 2 && c[0] == 0, "wire: seconds and votes are clamped, null counts are zero" );
}

void TestStateText()
{
	State st = { 7, Stage::Map, 11.4f, 2, 0, { 1, 0, 3 } };
	const std::string t = StateText( st );
	State back;
	Check( t == "7 3 114 2 0 1 0 3", "state text: format" );
	Check( ParseStateText( t.c_str(), back ) && back.seq == 7 && back.stage == Stage::Map && Near( back.secondsLeft, 11.4f ) && back.myVote == 2 && back.counts.size() == 3 && back.counts[2] == 3, "state text: round trip" );
	Check( ParseStateText( "0 0 0 0 0", back ) && back.stage == Stage::None && back.counts.empty(), "state text: the initial value" );
	Check( !ParseStateText( "junk", back ) && back.stage == Stage::None, "state text: junk" );
	Check( !ParseStateText( "1 2 3", back ) && !ParseStateText( "1 9 3 0 0", back ) && !ParseStateText( "1 2 -3 0 0", back ) && !ParseStateText( nullptr, back ) && !ParseStateText( "1 2 3 4 5x", back ), "state text: short, stage out of range, negative time, null, trailing junk" );
	Check( !ParseStateText( "1 2 3 4 5 1 1 1 1 1 1 1", back ), "state text: more than 6 counts" );
	std::vector<std::string> o = SplitOptions( "Default;de_dust2;;x" );
	Check( o.size() == 4 && o[0] == "Default" && o[2].empty() && o[3] == "x", "split options: items, empty item kept" );
	Check( SplitOptions( "" ).empty() && SplitOptions( nullptr ).empty() && SplitOptions( "a;" ).size() == 2, "split options: empty, null, trailing separator" );
}

void TestMapVoteSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestTimeline();
	TestEarlyClose();
	TestPlayOptions();
	TestPickMaps();
	TestCurrentPlay();
	TestTally();
	TestWire();
	TestStateText();
	gEngfuncs.Con_Printf( "tf_map_vote_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_MapVote_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_map_vote_selftest", TestMapVoteSelfTest_f );
}

#endif // TF_DEV_TESTS
