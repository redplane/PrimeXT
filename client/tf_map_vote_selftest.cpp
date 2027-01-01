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
	Check( Encode( Stage::Play, 1.0f, 0, 0, counts, 20, nullptr, nullptr, buf, 192 ) < 0 && Encode( Stage::Play, 1.0f, 0, 0, counts, 3, nullptr, nullptr, nullptr, 192 ) < 0, "wire: too many options and a null buffer are refused (P15dc.2: the Play stage holds nineteen)" );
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
	Check( !ParseStateText( "1 2 3 4 5 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1", back ) && ParseStateText( "1 2 3 4 5 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1", back ) && back.counts.size() == 19 && !ParseStateText( "1 3 3 4 5 1 1 1 1 1 1 1", back ), "state text: more than 19 counts in the Play stage (P15dc.2: 19 are allowed), more than 6 in the Map stage" );
	std::vector<std::string> o = SplitOptions( "Default;de_dust2;;x" );
	Check( o.size() == 4 && o[0] == "Default" && o[2].empty() && o[3] == "x", "split options: items, empty item kept" );
	Check( SplitOptions( "" ).empty() && SplitOptions( nullptr ).empty() && SplitOptions( "a;" ).size() == 2, "split options: empty, null, trailing separator" );
}

// ---- P15ck.9: the Weather stage ----
namespace wch = tf_weather_choice;

std::string TimeWords( const WeatherChoices &c )
{
	std::string s;
	for( size_t i = 0; i < c.times.size(); i++ ) s += ( i ? "," : "" ) + std::string( wch::SettingWord( c.times[i] ));
	return s;
}

std::string KindWords( const WeatherChoices &c )
{
	std::string s;
	for( size_t i = 0; i < c.kinds.size(); i++ ) s += ( i ? "," : "" ) + std::string( wch::SettingWord( c.kinds[i] ));
	return s;
}

void TestWeatherTimeline()
{
	const Timeline t = MakeTimeline( 100.0f, 0.0f, true );
	Check( Near( t.begin, 100.0f ) && Near( t.playEnd, 114.0f ) && Near( t.mapEnd, 126.0f ) && Near( t.weatherEnd, 136.0f ) && Near( t.showEnd, 139.0f ), "weather timeline: 4 + 10 + 12 + 10 + 3 s" );
	Check( StageAt( t, 125.9f ) == Stage::Map && StageAt( t, 126.0f ) == Stage::Weather && StageAt( t, 135.9f ) == Stage::Weather && StageAt( t, 136.0f ) == Stage::Show && StageAt( t, 138.9f ) == Stage::Show && StageAt( t, 139.0f ) == Stage::Finished, "weather timeline: StageAt returns Weather from the map end for 10 s" );
	const Timeline off = MakeTimeline( 100.0f, 0.0f, false ), two = MakeTimeline( 100.0f, 0.0f );
	Check( Near( off.weatherEnd, off.mapEnd ) && Near( off.showEnd, 129.0f ) && Near( two.showEnd, 129.0f ) && Near( two.weatherEnd, two.mapEnd ) && StageAt( off, 126.0f ) == Stage::Show, "weather timeline: no weather stage = the two-argument timeline, Weather is never reached" );
	Timeline c = t;
	CloseStage( c, Stage::Weather, 130.0f );
	Check( Near( c.weatherEnd, 130.0f ) && Near( c.showEnd, 133.0f ) && Near( c.mapEnd, 126.0f ), "weather timeline: closing Weather moves the show up" );
	CloseStage( c, Stage::Weather, 500.0f );
	Check( Near( c.weatherEnd, 130.0f ), "weather timeline: a close is never later" );
	c = t;
	CloseStage( c, Stage::Map, 120.0f );
	Check( Near( c.mapEnd, 120.0f ) && Near( c.weatherEnd, 130.0f ) && Near( c.showEnd, 133.0f ), "weather timeline: closing the map moves Weather and the show up, Weather keeps its 10 s" );
	c = t;
	CloseStage( c, Stage::Play, 104.0f + 3.0f );
	Check( Near( c.playEnd, 107.0f ) && Near( c.mapEnd, 119.0f ) && Near( c.weatherEnd, 129.0f ) && Near( c.showEnd, 132.0f ), "weather timeline: closing play moves every later stage up" );
	Check( Near( EarlyClose( 136.0f, 128.0f, 2, 2 ), 129.0f ) && Near( EarlyClose( 136.0f, 128.0f, 2, 1 ), 136.0f ), "weather timeline: the early close is 1 s after every human has voted" );
	Check( !strcmp( StageName( Stage::Weather ), "weather" ) && (int)Stage::Weather == 6 && (int)Stage::Show == 4 && (int)Stage::Finished == 5, "weather stage: name; the old wire values keep their numbers" );
	Check( Order( Stage::None ) < Order( Stage::Result ) && Order( Stage::Result ) < Order( Stage::Play ) && Order( Stage::Play ) < Order( Stage::Map ) && Order( Stage::Map ) < Order( Stage::Weather )
		&& Order( Stage::Weather ) < Order( Stage::Show ) && Order( Stage::Show ) < Order( Stage::Finished ), "weather stage: Order is chronological although the value 6 is not" );
	Check( KnownStage( 0 ) && KnownStage( 6 ) && KnownStage( 7 ) && !KnownStage( 8 ) && !KnownStage( 77 ) && !KnownStage( -1 ) && MaxOptionsFor( Stage::Weather ) == 11 && MaxOptionsFor( Stage::Map ) == 6 && MaxOptionsFor( Stage::Play ) == 19, "weather stage: known stage bytes and option limits" );
}

void TestWeatherOptions()
{
	wch::Bans none;
	WeatherChoices d = WeatherOptions( GamePlay::Default, none );
	Check( TimeWords( d ) == "random,original,dawn,dusk,night" && KindWords( d ) == "random,clear,rain,snow,fog,storm", "weather options: Default offers every time and kind, Random first, no Off" );
	WeatherChoices tdm = WeatherOptions( GamePlay::TeamDeathmatch, none ), ffa = WeatherOptions( GamePlay::FreeForAll, none );
	Check( TimeWords( tdm ) == TimeWords( d ) && KindWords( ffa ) == KindWords( d ), "weather options: Team Deathmatch and Free For All are as Default" );
	WeatherChoices g = WeatherOptions( GamePlay::Ghost, none ), z = WeatherOptions( GamePlay::Zombie, none );
	Check( TimeWords( g ) == "random,dusk,night" && KindWords( g ) == "random,clear,rain,fog,storm" && TimeWords( z ) == TimeWords( g ) && KindWords( z ) == KindWords( g ), "weather options: Ghost and Zombie offer no Original, Dawn or Snow" );
	wch::Bans snow; snow.snow = true;
	Check( KindWords( WeatherOptions( GamePlay::Default, snow )) == "random,clear,rain,fog,storm" && TimeWords( WeatherOptions( GamePlay::Default, snow )) == TimeWords( d ), "weather options: a map that bans snow does not offer it" );
	wch::Bans rain; rain.rain = true;
	Check( KindWords( WeatherOptions( GamePlay::Default, rain )) == "random,clear,snow,fog", "weather options: a map that bans rain hides Rain and Thunderstorm" );
	wch::Bans storm; storm.storm = true;
	Check( KindWords( WeatherOptions( GamePlay::Default, storm )) == "random,clear,rain,snow,fog", "weather options: a map that bans only the storm hides Thunderstorm" );
	wch::Bans fog; fog.fog = true;
	Check( KindWords( WeatherOptions( GamePlay::Default, fog )) == "random,clear,rain,snow,storm", "weather options: a map that bans fog does not offer it" );
	wch::Bans precip; precip.rain = precip.snow = true;
	Check( KindWords( WeatherOptions( GamePlay::Default, precip )) == "random,clear,fog", "weather options: every precipitation banned -> Random, Clear, Fog" );
	Check( KindWords( WeatherOptions( GamePlay::Ghost, precip )) == "random,clear,fog", "weather options: Ghost with every precipitation banned -> Random, Clear, Fog" );
	wch::Bans all; all.rain = all.snow = all.fog = all.storm = true;
	Check( KindWords( WeatherOptions( GamePlay::Default, all )) == "random,clear", "weather options: everything banned -> Random, Clear" );
	Check( (int)d.times.size() <= kMaxWeatherTimes && (int)d.kinds.size() <= kMaxWeatherKinds && kMaxWeatherOptions == 11, "weather options: the lists fit the wire limits" );
	// the picks of a voter, packed in one byte
	unsigned char b = PackWeatherVote( 5, 6 );
	int tp = -1, kp = -1;
	UnpackWeatherVote( b, tp, kp );
	Check( b == 0x65 && tp == 5 && kp == 6, "weather vote: two picks pack into one byte and back" );
	UnpackWeatherVote( PackWeatherVote( 0, 0 ), tp, kp );
	Check( tp == 0 && kp == 0, "weather vote: no picks" );
	UnpackWeatherVote( PackWeatherVote( 3, 0 ), tp, kp );
	Check( tp == 3 && kp == 0, "weather vote: one row only" );
	UnpackWeatherVote( PackWeatherVote( -4, 99 ), tp, kp );
	Check( tp == 0 && kp == 0, "weather vote: a pick out of range packs as none" );
	UnpackWeatherVote( PackWeatherVote( 15, 15 ), tp, kp );
	Check( tp == 15 && kp == 15, "weather vote: the largest picks round-trip" );
	// the contexts
	std::string map, tl, kl;
	int tc = -1;
	Check( WeatherContext( "de_dust2", 5 ) == "de_dust2|5" && ParseWeatherContext( "de_dust2|5", map, tc ) && map == "de_dust2" && tc == 5 && ParseWeatherContext( "de_x|3", map, tc ) && tc == 3, "weather context: <map>|<time options> round-trips" );
	Check( !ParseWeatherContext( "de_dust2", map, tc ) && !ParseWeatherContext( "de_dust2|", map, tc ) && !ParseWeatherContext( "de_dust2|x", map, tc ) && !ParseWeatherContext( "de_dust2|6", map, tc )
		&& !ParseWeatherContext( "de_dust2|123", map, tc ) && !ParseWeatherContext( "", map, tc ) && tc == 0 && map.empty(), "weather context: junk is refused and clears the outputs" );
	Check( WeatherShowContext( "de_dust2", "Night", "Rain" ) == "de_dust2|Night|Rain" && ParseWeatherShowContext( "de_dust2|Night|Rain", map, tl, kl ) && map == "de_dust2" && tl == "Night" && kl == "Rain", "weather show context: <map>|<time>|<kind> round-trips" );
	Check( !ParseWeatherShowContext( "de_dust2|Night", map, tl, kl ) && !ParseWeatherShowContext( "a|b|c|d", map, tl, kl ) && !ParseWeatherShowContext( "Default", map, tl, kl ) && map.empty(), "weather show context: not exactly two separators is refused" );
}

void TestWeatherTally()
{
	WeatherChoices c = WeatherOptions( GamePlay::Default, wch::Bans());	// times: random original dawn dusk night (0..4); kinds: random clear rain snow fog storm (0..5)
	int tv[4] = { 4, 4, 3, -1 }, kv[4] = { 2, 2, 2, -1 };
	WeatherTally r = TallyWeather( c, tv, kv, 4, 0.0f, 0.0f );
	Check( r.time == wch::HostTime::Night && r.timeVoted && r.whyTime == WeatherWhy::Votes && r.kind == wch::HostKind::Rain && r.kindVoted && r.whyKind == WeatherWhy::Votes, "weather tally: a clear winner in each row (Night, Rain)" );
	int tt[4] = { 2, 3, -1, -1 };
	r = TallyWeather( c, tt, kv, 4, 0.0f, 0.0f );
	Check( r.time == wch::HostTime::Dawn && r.timeVoted && r.whyTime == WeatherWhy::TieRandom, "weather tally: a tie is broken at random among the tied (roll 0 -> the first, Dawn)" );
	r = TallyWeather( c, tt, kv, 4, 0.99f, 0.0f );
	Check( r.time == wch::HostTime::Dusk && r.whyTime == WeatherWhy::TieRandom, "weather tally: roll 0.99 -> the last tied (Dusk)" );
	int tn[4] = { -1, -1, -1, -1 };
	r = TallyWeather( c, tn, tn, 4, 0.5f, 0.5f );
	Check( !r.timeVoted && !r.kindVoted && r.time == wch::HostTime::Random && r.kind == wch::HostKind::Random && r.whyTime == WeatherWhy::NoneRandom && r.whyKind == WeatherWhy::NoneRandom, "weather tally: no votes -> both rows random (none-random)" );
	r = TallyWeather( c, nullptr, nullptr, 0, 0.5f, 0.5f );
	Check( !r.timeVoted && !r.kindVoted && r.whyTime == WeatherWhy::NoneRandom, "weather tally: no voters at all" );
	int tr[3] = { 0, 0, 3 }, kr[3] = { 0, 0, 0 };
	r = TallyWeather( c, tr, kr, 3, 0.0f, 0.0f );
	Check( !r.timeVoted && r.time == wch::HostTime::Random && r.whyTime == WeatherWhy::RandomTile && !r.kindVoted && r.kind == wch::HostKind::Random && r.whyKind == WeatherWhy::RandomTile, "weather tally: the Random tile winning makes the row random (random-tile)" );
	int tonly[2] = { 4, -1 }, konly[2] = { -1, -1 };
	r = TallyWeather( c, tonly, konly, 2, 0.0f, 0.0f );
	Check( r.timeVoted && r.time == wch::HostTime::Night && !r.kindVoted && r.kind == wch::HostKind::Random && r.whyKind == WeatherWhy::NoneRandom, "weather tally: one row voted and the other not -> that row is chosen, the other random" );
	int tbad[2] = { 9, -3 };
	r = TallyWeather( c, tbad, tbad, 2, 0.0f, 0.0f );
	Check( !r.timeVoted && !r.kindVoted && r.whyTime == WeatherWhy::NoneRandom, "weather tally: picks out of range are no votes" );
	int tmix[3] = { 0, 4, 4 };
	r = TallyWeather( c, tmix, kv, 3, 0.0f, 0.0f );
	Check( r.timeVoted && r.time == wch::HostTime::Night && r.whyTime == WeatherWhy::Votes, "weather tally: Night beats one Random vote" );
	WeatherChoices gh = WeatherOptions( GamePlay::Ghost, wch::Bans());	// times random dusk night; kinds random clear rain fog storm
	int gt[2] = { 2, 2 }, gk[2] = { 4, 4 };
	r = TallyWeather( gh, gt, gk, 2, 0.0f, 0.0f );
	Check( r.time == wch::HostTime::Night && r.kind == wch::HostKind::Storm, "weather tally: Ghost rows index their own (shorter) lists" );
	WeatherChoices empty;
	r = TallyWeather( empty, tv, kv, 4, 0.0f, 0.0f );
	Check( !r.timeVoted && !r.kindVoted && r.whyTime == WeatherWhy::NoneRandom, "weather tally: no options -> random" );
	Check( !strcmp( WeatherWhyName( WeatherWhy::Votes ), "votes" ) && !strcmp( WeatherWhyName( WeatherWhy::TieRandom ), "tie-random" ) && !strcmp( WeatherWhyName( WeatherWhy::NoneRandom ), "none-random" )
		&& !strcmp( WeatherWhyName( WeatherWhy::RandomTile ), "random-tile" ) && !strcmp( WeatherWhyName( (WeatherWhy)99 ), "" ), "weather tally: why names" );
	// the handoff text the next map load reads (P15ck.2 ParseVote)
	char buf[48];
	r = TallyWeather( c, tv, kv, 4, 0.0f, 0.0f );
	wch::FormatVote( r.time, r.kind, buf, sizeof( buf ));
	Check( !strcmp( buf, "night rain" ), "weather tally: the handoff text of Night + Rain is 'night rain'" );
	r = TallyWeather( c, tn, tn, 4, 0.0f, 0.0f );
	wch::FormatVote( r.time, r.kind, buf, sizeof( buf ));
	Check( !strcmp( buf, "random random" ), "weather tally: the handoff text of no votes is 'random random'" );
}

void TestWeatherWire()
{
	unsigned char buf[192];
	WeatherChoices c = WeatherOptions( GamePlay::Default, wch::Bans());
	std::vector<std::string> opts;
	for( wch::HostTime t : c.times ) opts.push_back( wch::Label( t ));
	for( wch::HostKind k : c.kinds ) opts.push_back( wch::Label( k ));
	int counts[11];
	for( int i = 0; i < 11; i++ ) counts[i] = i;
	const std::string ctx = WeatherContext( "de_dust2_cz", (int)c.times.size());
	int len = Encode( Stage::Weather, 9.5f, PackWeatherVote( 5, 3 ), 0, counts, 11, &ctx, &opts, buf, sizeof( buf ));
	Stage s; float secs; int my, win; std::vector<int> cnt; bool strs; std::string cx; std::vector<std::string> o;
	Check( len > 0 && len <= 192 && Decode( buf, len, s, secs, my, win, cnt, strs, cx, o ), "weather wire: a Weather stage with 11 options and strings encodes and decodes in 192 bytes" );
	int tp = 0, kp = 0;
	UnpackWeatherVote( (unsigned char)my, tp, kp );
	Check( s == Stage::Weather && Near( secs, 9.5f ) && tp == 5 && kp == 3 && cnt.size() == 11 && cnt[10] == 10 && cx == ctx && o == opts && o[5] == "Random" && o[10] == "Thunderstorm", "weather wire: stage, packed votes, counts, context and labels round-trip" );
	len = Encode( Stage::Weather, 4.0f, 0, 0, counts, 11, nullptr, nullptr, buf, sizeof( buf ));
	Check( len == 16 && Decode( buf, len, s, secs, my, win, cnt, strs, cx, o ) && s == Stage::Weather && !strs && cnt.size() == 11, "weather wire: counts only (the refresh without strings)" );
	Check( Encode( Stage::Map, 1.0f, 0, 0, counts, 11, nullptr, nullptr, buf, sizeof( buf )) < 0 && Encode( Stage::Weather, 1.0f, 0, 0, counts, 12, nullptr, nullptr, buf, sizeof( buf )) < 0, "weather wire: 11 options only for the Weather stage; 12 is refused" );
	unsigned char n12[5 + 12] = { 6, 0, 0, 0, 12 };
	Check( !Decode( n12, sizeof( n12 ), s, secs, my, win, cnt, strs, cx, o ), "weather wire: Decode refuses N = 12" );
	unsigned char n9map[5 + 9] = { 3, 0, 0, 0, 9 };
	Check( !Decode( n9map, sizeof( n9map ), s, secs, my, win, cnt, strs, cx, o ), "weather wire: Decode refuses 9 options in the map stage" );
	unsigned char badStage[5] = { 77, 0, 0, 0, 0 }, s8[5] = { 8, 0, 0, 0, 0 }, s6[5] = { 6, 0, 0, 0, 0 };
	Check( !Decode( badStage, 5, s, secs, my, win, cnt, strs, cx, o ) && !Decode( s8, 5, s, secs, my, win, cnt, strs, cx, o ) && Decode( s6, 5, s, secs, my, win, cnt, strs, cx, o ) && s == Stage::Weather, "weather wire: Decode refuses unknown stage bytes (77, 8) and takes 6" );
	// the Show stage after the weather: the map and the context with the weather
	const std::vector<std::string> one = { "de_dust2_cz" };
	const std::string showCtx = WeatherShowContext( "de_dust2_cz", "Night", "Rain" );
	const int zero[1] = { 0 };
	len = Encode( Stage::Show, 3.0f, 0, 1, zero, 1, &showCtx, &one, buf, sizeof( buf ));
	std::string m2, t2, k2;
	Check( len > 0 && Decode( buf, len, s, secs, my, win, cnt, strs, cx, o ) && s == Stage::Show && win == 1 && o == one && ParseWeatherShowContext( cx, m2, t2, k2 ) && m2 == "de_dust2_cz" && t2 == "Night" && k2 == "Rain", "weather wire: the Show stage carries the map and the weather" );
	// the cvar bridge
	State st = { 9, Stage::Weather, 8.0f, PackWeatherVote( 2, 4 ), 0, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } };
	State back;
	const std::string text = StateText( st );
	Check( ParseStateText( text.c_str(), back ) && back.stage == Stage::Weather && back.counts.size() == 11 && back.myVote == 0x42 && back.counts[10] == 11, "weather state text: 11 counts round-trip in the Weather stage" );
	Check( !ParseStateText( "1 3 3 0 0 1 1 1 1 1 1 1", back ) && !ParseStateText( "1 6 3 0 0 1 1 1 1 1 1 1 1 1 1 1 1", back ) && ParseStateText( "1 6 3 0 0 1 1 1 1 1 1 1 1 1 1 1", back ) && !ParseStateText( "1 8 3 0 0", back ), "weather state text: 7 counts refused in the map stage, 12 in the Weather stage, stage 8 refused" );
}

// ---- P15cn.1: the Team stage ----
void TestTeamTimeline()
{
	const Timeline t = MakeTimeline( 100.0f, 0.0f, false, true );	// 4 + 10 + 12 + 10 (team) + 3
	Check( Near( t.mapEnd, 126.0f ) && Near( t.teamEnd, 136.0f ) && Near( t.weatherEnd, 136.0f ) && Near( t.showEnd, 139.0f ), "team timeline: team only 4 + 10 + 12 + 10 + 3 s (teamEnd 136, showEnd 139)" );
	const Timeline tw = MakeTimeline( 100.0f, 0.0f, true, true );
	Check( Near( tw.teamEnd, 136.0f ) && Near( tw.weatherEnd, 146.0f ) && Near( tw.showEnd, 149.0f ), "team timeline: team + weather (teamEnd 136, weatherEnd 146, showEnd 149)" );
	Check( StageAt( tw, 125.9f ) == Stage::Map && StageAt( tw, 126.0f ) == Stage::Team && StageAt( tw, 135.9f ) == Stage::Team && StageAt( tw, 136.0f ) == Stage::Weather && StageAt( tw, 145.9f ) == Stage::Weather && StageAt( tw, 146.0f ) == Stage::Show && StageAt( tw, 149.0f ) == Stage::Finished, "team timeline: Team in [126, 136), Weather in [136, 146)" );
	Check( StageAt( t, 130.0f ) == Stage::Team && StageAt( t, 136.0f ) == Stage::Show, "team timeline: team only, Show follows the Team window" );
	const Timeline old3 = MakeTimeline( 100.0f, 0.0f, true ), old2 = MakeTimeline( 100.0f, 0.0f );
	Check( Near( old3.teamEnd, old3.mapEnd ) && Near( old2.teamEnd, old2.mapEnd ) && Near( old3.showEnd, 139.0f ) && Near( old2.showEnd, 129.0f ) && StageAt( old3, 126.0f ) == Stage::Weather, "team timeline: the 2- and 3-argument overloads have no Team window" );
	// SkipStage
	Timeline k = tw;
	SkipStage( k, Stage::Team );
	Check( Near( k.teamEnd, k.mapEnd ) && Near( k.weatherEnd, 136.0f ) && Near( k.showEnd, 139.0f ) && StageAt( k, 126.0f ) == Stage::Weather, "skip team: the window is empty, Weather and Show move up 10 s" );
	k = t;
	SkipStage( k, Stage::Team );
	Check( Near( k.showEnd, 129.0f ) && StageAt( k, 126.0f ) == Stage::Show, "skip team: without a weather stage Show follows the Map" );
	SkipStage( k, Stage::Team );
	Check( Near( k.showEnd, 129.0f ), "skip team: an empty window is a no-op" );
	k = tw;
	SkipStage( k, Stage::Weather );
	Check( Near( k.weatherEnd, 136.0f ) && Near( k.teamEnd, 136.0f ) && Near( k.showEnd, 139.0f ), "skip weather: the weather window is empty, Show moves up" );
	k = tw;
	SkipStage( k, Stage::Map );
	SkipStage( k, Stage::Play );
	SkipStage( k, Stage::Show );
	Check( Near( k.mapEnd, tw.mapEnd ) && Near( k.teamEnd, tw.teamEnd ) && Near( k.showEnd, tw.showEnd ), "skip: Map, Play and Show are no-ops" );
	// CloseStage
	k = tw;
	CloseStage( k, Stage::Team, 130.0f );
	Check( Near( k.teamEnd, 130.0f ) && Near( k.weatherEnd, 140.0f ) && Near( k.showEnd, 143.0f ) && Near( k.mapEnd, 126.0f ), "close team: Weather and Show move up, the Weather stage keeps its 10 s" );
	CloseStage( k, Stage::Team, 500.0f );
	Check( Near( k.teamEnd, 130.0f ), "close team: never later" );
	k = tw;
	CloseStage( k, Stage::Map, 120.0f );
	Check( Near( k.mapEnd, 120.0f ) && Near( k.teamEnd, 130.0f ) && Near( k.weatherEnd, 140.0f ) && Near( k.showEnd, 143.0f ), "close map: the Team stage keeps its 10 s and moves up" );
	k = tw;
	CloseStage( k, Stage::Play, 107.0f );
	Check( Near( k.playEnd, 107.0f ) && Near( k.mapEnd, 119.0f ) && Near( k.teamEnd, 129.0f ) && Near( k.weatherEnd, 139.0f ) && Near( k.showEnd, 142.0f ), "close play: Team moves up with every later stage" );
	k = tw;
	CloseStage( k, Stage::Weather, 140.0f );
	Check( Near( k.teamEnd, 136.0f ) && Near( k.weatherEnd, 140.0f ) && Near( k.showEnd, 143.0f ), "close weather: Team is not touched" );
	// the stage values and names
	Check( (int)Stage::Team == 7 && !strcmp( StageName( Stage::Team ), "team" ) && KnownStage( 7 ) && !KnownStage( 8 ) && !KnownStage( -1 ) && MaxOptionsFor( Stage::Team ) == kMaxOptions, "team stage: value 7, name, known; 8 unknown" );
	Check( Order( Stage::None ) < Order( Stage::Result ) && Order( Stage::Result ) < Order( Stage::Play ) && Order( Stage::Play ) < Order( Stage::Map ) && Order( Stage::Map ) < Order( Stage::Team )
		&& Order( Stage::Team ) < Order( Stage::Weather ) && Order( Stage::Weather ) < Order( Stage::Show ) && Order( Stage::Show ) < Order( Stage::Finished ), "team stage: Order is chronological although the value 7 is last" );
	Check( Near( EarlyClose( 136.0f, 128.0f, 2, 2 ), 129.0f ) && kTeamSeconds == 10.0f, "team stage: 10 s, the early close is 1 s after every human has voted" );
}

void TestTeamWire()
{
	unsigned char buf[192];
	const std::vector<std::string> opts = { "Ghosts (Rebel)", "Special Force", "Random" };
	const std::string ctx = TeamContext( "de_dust2_cz", GamePlay::Ghost );
	const int counts[3] = { 2, 0, 1 };
	int len = Encode( Stage::Team, 9.5f, 2, 0, counts, 3, &ctx, &opts, buf, sizeof( buf ));
	Stage s; float secs; int my, win; std::vector<int> cnt; bool strs; std::string cx; std::vector<std::string> o;
	Check( len > 0 && Decode( buf, len, s, secs, my, win, cnt, strs, cx, o ) && s == Stage::Team && Near( secs, 9.5f ) && my == 2 && win == 0 && cnt.size() == 3 && cnt[0] == 2 && cx == "de_dust2_cz|Ghost" && o == opts, "team wire: 3 labels and the context round-trip" );
	unsigned char n7[5 + 7] = { 7, 0, 0, 0, 7 };
	Check( !Decode( n7, sizeof( n7 ), s, secs, my, win, cnt, strs, cx, o ) && Encode( Stage::Team, 1.0f, 0, 0, counts, 7, nullptr, nullptr, buf, sizeof( buf )) < 0, "team wire: 7 options are refused in the Team stage" );
	// the Show context with the player's team
	const std::string show = WithYourTeam( WeatherShowContext( "de_dust2_cz", "Night", "Rain" ), "Ghosts (Rebel)" );
	const std::vector<std::string> one = { "de_dust2_cz" };
	const int zero[1] = { 0 };
	len = Encode( Stage::Show, 3.0f, 0, 1, zero, 1, &show, &one, buf, sizeof( buf ));
	std::string m, t, k, base, label;
	Check( len > 0 && len < 100 && Decode( buf, len, s, secs, my, win, cnt, strs, cx, o ) && cx == show && ( base = SplitYourTeam( cx, label ), label == "Ghosts (Rebel)" ) && ParseWeatherShowContext( base, m, t, k ) && m == "de_dust2_cz" && t == "Night" && k == "Rain", "team wire: the Show context with the team suffix round-trips and splits back to a weather context" );
	State st = { 4, Stage::Team, 7.5f, 3, 0, { 1, 2, 3 } }, back;
	const std::string text = StateText( st );
	Check( text == "4 7 75 3 0 1 2 3" && ParseStateText( text.c_str(), back ) && back.stage == Stage::Team && back.counts.size() == 3 && back.myVote == 3, "team state text: stage 7 with 3 counts round-trips" );
	Check( !ParseStateText( "1 8 3 0 0", back ) && !ParseStateText( "1 7 3 0 0 1 1 1 1 1 1 1", back ) && ParseStateText( "1 7 3 0 0 1 1 1 1 1 1", back ), "team state text: stage 8 refused, 7 counts refused, 6 accepted" );
}

void TestYourTeam()
{
	std::string label = "x", base;
	Check( WithYourTeam( "Default", "" ) == "Default" && WithYourTeam( "Default", nullptr ) == "Default", "your team: an empty or null label leaves the context unchanged" );
	const char *labels[] = { "Rebel", "Ghosts (Rebel)", "Special Force" };
	bool all = true;
	for( const char *l : labels )
	{
		base = SplitYourTeam( WithYourTeam( "de_dust2|Night|Rain", l ), label );
		all = all && base == "de_dust2|Night|Rain" && label == l;
	}
	Check( all, "your team: each known label round-trips" );
	base = SplitYourTeam( "Default^Zombie", label );
	Check( base == "Default^Zombie" && label.empty(), "your team: an unknown label after ^ is not split" );
	base = SplitYourTeam( "de_a^b", label );
	Check( base == "de_a^b" && label.empty(), "your team: a map name with ^ and no team suffix is returned whole" );
	base = SplitYourTeam( WithYourTeam( "de_a^b|Dusk|Fog", "Rebel" ), label );
	Check( base == "de_a^b|Dusk|Fog" && label == "Rebel", "your team: a map name with ^ plus a suffix splits at the last ^" );
	base = SplitYourTeam( "", label );
	Check( base.empty() && label.empty(), "your team: an empty context" );
	std::string map, play;
	Check( TeamContext( "de_dust2", GamePlay::Default ) == "de_dust2|Default" && ParseTeamContext( "cs_italy|Team Deathmatch", map, play ) && map == "cs_italy" && play == "Team Deathmatch", "team context: <map>|<game play> round-trips" );
	Check( !ParseTeamContext( "de_dust2", map, play ) && map.empty() && !ParseTeamContext( "a|b|c", map, play ) && play.empty(), "team context: not exactly one separator is refused and clears the outputs" );
}

void TestScreenStages()
{
	const Stage all[] = { Stage::None, Stage::Result, Stage::Play, Stage::Map, Stage::Team, Stage::Weather, Stage::Show, Stage::Finished };
	const bool vote[] = { false, false, true, true, true, true, false, false };
	const bool screen[] = { false, false, true, true, true, true, true, false };
	bool ok = true;
	for( int i = 0; i < 8; i++ )
		ok = ok && IsVoteStage( all[i] ) == vote[i] && IsScreenStage( all[i] ) == screen[i];
	Check( ok, "stages: IsVoteStage is Play, Map, Team, Weather; IsScreenStage adds Show (all 8 stages)" );
}

// P15cr.5: the Zombie type row of the Play stage
void TestPlayContext()
{
	std::string name; int count = 7;
	Check( PlayContext( "Zombie", 5 ) == "Zombie|5" && ParsePlayContext( "Zombie|5", name, count ) && name == "Zombie" && count == 5, "play context: round trip" );
	Check( ParsePlayContext( "Team Deathmatch|4", name, count ) && name == "Team Deathmatch" && count == 4, "play context: a name with a space" );
	Check( ParsePlayContext( "Default", name, count ) && name == "Default" && count == -1, "play context: the old format (no '|') means every option is a play" );
	Check( !ParsePlayContext( "Zombie|", name, count ) && !ParsePlayContext( "Zombie|x", name, count ) && !ParsePlayContext( "Zombie|6", name, count ) && !ParsePlayContext( "Zombie|123", name, count ) && count == -1, "play context: a missing, bad or too large count is refused" );
	Check( ParsePlayContext( "Ghost|0", name, count ) && count == 0, "play context: zero plays parses" );
	Check( kZombieKinds == 4 && kMaxPlayStageOptions == 19 && MaxOptionsFor( Stage::Play ) == 19 && MaxOptionsFor( Stage::Map ) == kMaxOptions && MaxOptionsFor( Stage::Team ) == kMaxOptions && MaxOptionsFor( Stage::Weather ) == kMaxWeatherOptions, "play stage: 5 plays + 4 kinds (P15cs.1: Nemesis), the other stages keep their limits" );
}

void TestPlayVoterDone()
{
	const int z = 4;
	Check( !PlayVoterDone( z, -1, z ), "play voter: Zombie without a kind has not voted" );
	Check( PlayVoterDone( z, 0, z ) && PlayVoterDone( z, 1, z ) && PlayVoterDone( z, 2, z ), "play voter: Zombie with a kind has voted" );
	Check( PlayVoterDone( z, 3, z ) && !PlayVoterDone( z, 4, z ) && !PlayVoterDone( z, 9, z ), "play voter: the fourth kind (Mix) is a vote, a kind out of range is not" );
	Check( PlayVoterDone( 0, -1, z ) && PlayVoterDone( 3, 2, z ), "play voter: another play has voted with or without a kind" );
	Check( !PlayVoterDone( -1, 1, z ) && !PlayVoterDone( -1, -1, z ), "play voter: no play pick has not voted" );
	Check( PlayVoterDone( 4, -1, -1 ) && !PlayVoterDone( -1, -1, -1 ), "play voter: Zombie not offered, every play pick counts" );
	// EarlyClose with that rule: one human of two done keeps the stage open
	Check( Near( EarlyClose( 20.0f, 5.0f, 2, 1 + ( PlayVoterDone( z, -1, z ) ? 1 : 0 )), 20.0f ) && Near( EarlyClose( 20.0f, 5.0f, 2, 1 + ( PlayVoterDone( z, 0, z ) ? 1 : 0 )), 6.0f ), "play voter: a Zombie voter without a kind keeps the stage open" );
	Check( Near( EarlyClose( 20.0f, 5.0f, 1, PlayVoterDone( z, 1, z ) ? 1 : 0 ), 6.0f ), "play voter: with a kind the stage closes 1 s later" );
}

void TestTallyZombieKind()
{
	const int z = 4;
	int pv[4] = { z, z, z, 1 }, kv[4] = { 1, 1, 3, 0 };
	ZombieKindTally t = TallyZombieKind( pv, kv, 4, z, 0.5f );
	Check( t.voted && t.type == tf_zombie_type::ZombieType::Survivor && t.why == ZombieKindWhy::Votes && t.counts[0] == 0 && t.counts[1] == 2 && t.counts[3] == 1, "zombie kind: 2 Survivor / 1 Mix -> Survivor, a non-Zombie voter ignored" );
	int pv2[2] = { z, z }, kv2[2] = { 1, -1 };
	t = TallyZombieKind( pv2, kv2, 2, z, 0.0f );
	Check( t.voted && t.counts[1] == 1 && t.counts[3] == 1 && t.type == tf_zombie_type::ZombieType::Survivor && t.why == ZombieKindWhy::TieRandom, "zombie kind: a Zombie voter with no kind counts for Mix; the tie is broken by the roll (0.0 -> Survivor)" );
	t = TallyZombieKind( pv2, kv2, 2, z, 0.99f );
	Check( t.type == tf_zombie_type::ZombieType::Mix && t.why == ZombieKindWhy::TieRandom, "zombie kind: the same tie, roll 0.99 -> Mix" );
	int kvAll[4] = { 0, 1, 2, 3 }, pvAll[4] = { z, z, z, z };
	bool seen[4] = { false, false, false, false };
	for( int i = 0; i < 40; i++ )
	{
		t = TallyZombieKind( pvAll, kvAll, 4, z, i / 40.0f );
		if( t.why == ZombieKindWhy::TieRandom && (int)t.type >= 0 && (int)t.type < 4 ) seen[(int)t.type] = true;
	}
	Check( seen[0] && seen[1] && seen[2] && seen[3], "zombie kind: a four-way tie reaches every kind (Classic, Survivor, Nemesis, Mix) over the roll" );
	{
		int pn[3] = { z, z, z }, kn[3] = { 2, 2, -1 };
		t = TallyZombieKind( pn, kn, 3, z, 0.5f );
		Check( t.voted && t.type == tf_zombie_type::ZombieType::Nemesis && t.why == ZombieKindWhy::Votes && t.counts[2] == 2 && t.counts[3] == 1, "zombie kind: 2 Nemesis / 1 no kind (Mix) -> Nemesis (P15cs.5)" );
		int pn2[2] = { z, z }, kn2[2] = { 2, -1 };
		t = TallyZombieKind( pn2, kn2, 2, z, 0.1f );
		const tf_zombie_type::ZombieType lo = t.type;
		t = TallyZombieKind( pn2, kn2, 2, z, 0.9f );
		Check( lo == tf_zombie_type::ZombieType::Nemesis && t.type == tf_zombie_type::ZombieType::Mix && t.why == ZombieKindWhy::TieRandom, "zombie kind: a Nemesis / Mix tie is broken by the roll" );
		Check( PlayKindCount( 5, 9 ) == 4 && PlayKindCount( 5, 8 ) == 3 && PlayKindCount( 5, 7 ) == 2 && PlayKindCount( 5, 6 ) == 1 && PlayKindCount( 5, 5 ) == 0 && PlayKindCount( 5, 10 ) == 0 && PlayKindCount( -1, 4 ) == 0 && PlayKindCount( 0, 4 ) == 4, "PlayKindCount: 1 to 4 kinds accepted, 0 and 5 not (P15cs.5)" );
		Check( PlayLabel( GamePlay::Zombie, true, tf_zombie_type::ZombieType::Nemesis ) == "Zombie (Nemesis)", "play label: Zombie (Nemesis)" );
	}
	int pv3[2] = { 1, 2 }, kv3[2] = { 1, 1 };
	t = TallyZombieKind( pv3, kv3, 2, z, 0.5f );
	Check( !t.voted && t.why == ZombieKindWhy::None && t.counts[0] + t.counts[1] + t.counts[2] + t.counts[3] == 0, "zombie kind: no Zombie voter -> no type" );
	t = TallyZombieKind( pv2, kv2, 2, -1, 0.5f );
	Check( !t.voted, "zombie kind: Zombie not offered -> no type" );
	t = TallyZombieKind( nullptr, nullptr, 2, z, 0.5f );
	Check( !t.voted, "zombie kind: null picks -> no type" );
	t = TallyZombieKind( pv2, nullptr, 2, z, 0.5f );
	Check( t.voted && t.type == tf_zombie_type::ZombieType::Mix && t.why == ZombieKindWhy::Votes && t.counts[3] == 2, "zombie kind: null kind picks -> every Zombie voter counts for Mix" );
	int kvBad[2] = { 7, -5 };
	t = TallyZombieKind( pv2, kvBad, 2, z, 0.5f );
	Check( t.voted && t.counts[3] == 2, "zombie kind: a kind out of range counts for Mix" );
	Check( !strcmp( ZombieKindWhyName( ZombieKindWhy::Votes ), "votes" ) && !strcmp( ZombieKindWhyName( ZombieKindWhy::TieRandom ), "tie-random" ) && !strcmp( ZombieKindWhyName( ZombieKindWhy::None ), "none" ) && !ZombieKindWhyName( (ZombieKindWhy)9 )[0], "zombie kind: why names" );
	Check( PlayLabel( GamePlay::Zombie, true, tf_zombie_type::ZombieType::Survivor ) == "Zombie (Survivor)" && PlayLabel( GamePlay::Zombie, true, tf_zombie_type::ZombieType::Mix ) == "Zombie (Mix)" && PlayLabel( GamePlay::Zombie, true, tf_zombie_type::ZombieType::Classic ) == "Zombie (Classic)", "play label: Zombie with a voted type" );
	Check( PlayLabel( GamePlay::Zombie, false, tf_zombie_type::ZombieType::Survivor ) == "Zombie" && PlayLabel( GamePlay::Ghost, true, tf_zombie_type::ZombieType::Survivor ) == "Ghost" && PlayLabel( GamePlay::Default, false, tf_zombie_type::ZombieType::Classic ) == "Default", "play label: no type voted or another play keeps the play name" );
	Check( PlayLabel( GamePlay::Zombie, true, tf_zombie_type::ZombieType::Count ) == "Zombie", "play label: a bad type keeps the play name" );
	std::string label;
	const std::string wctx = WithPlayLabel( WeatherShowContext( "zm_a", "Dusk", "Rain" ), "Zombie (Mix)" );
	std::string plain = SplitPlayLabel( wctx, label ), map, tl, kl;
	Check( label == "Zombie (Mix)" && ParseWeatherShowContext( plain, map, tl, kl ) && map == "zm_a" && tl == "Dusk" && kl == "Rain", "play label: the weather result context carries it and still parses" );
	Check( SplitPlayLabel( "de_x~foo", label ) == "de_x~foo" && label.empty() && WithPlayLabel( "abc", "" ) == "abc" && SplitPlayLabel( "abc", label ) == "abc", "play label: an unknown suffix stays whole, an empty label adds nothing" );
	// with the team suffix after it (the Show screen strips the team first)
	std::string team;
	const std::string both = WithYourTeam( wctx, "Special Force" );
	Check( SplitPlayLabel( SplitYourTeam( both, team ), label ) == WeatherShowContext( "zm_a", "Dusk", "Rain" ) && team == "Special Force" && label == "Zombie (Mix)", "play label: team suffix and label split in order" );
}

void TestPlayStageEncode()
{
	std::vector<std::string> opts = { "Default", "Team Deathmatch", "Free For All", "Ghost", "Zombie", "Classic", "Survivor", "Nemesis", "Mix" };
	const int counts[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
	const std::string ctx = PlayContext( "Team Deathmatch", 5 );
	unsigned char buf[192];
	const int mine = PackPlayVote( 5, 2, 0 );
	const int len = Encode( Stage::Play, 8.0f, mine, 0, counts, 9, &ctx, &opts, buf, sizeof( buf ));
	Stage s; float secs; int my, win; std::vector<int> c; bool strs; std::string cx; std::vector<std::string> o;
	Check( len > 0 && len <= 192 && Decode( buf, len, s, secs, my, win, c, strs, cx, o ) && s == Stage::Play && o == opts && c.size() == 9 && cx == ctx, "play stage: 5 plays + 4 kinds encode and decode within 192 bytes" );
	int pp, kp, op;
	UnpackPlayVote( (unsigned char)my, pp, kp, op );
	Check( pp == 5 && kp == 2 && op == 0 && opts[pp - 1] == "Zombie" && opts[5 + kp - 1] == "Survivor", "play stage: the packed myVote decodes to (Zombie, Survivor, no order)" );
	opts.push_back( "x" );
	Check( Encode( Stage::Play, 1.0f, 0, 0, counts, 20, nullptr, nullptr, buf, 192 ) < 0, "play stage: twenty options are refused" );
	// the worst case in bytes: the longest names
	std::vector<std::string> worst = { "Default", "Team Deathmatch", "Free For All", "Ghost", "Zombie", "Classic", "Survivor", "Nemesis", "Mix" };
	Check( Encode( Stage::Play, 1.0f, 0, 0, counts, 9, &ctx, &worst, buf, 192 ) < 130, "play stage: the message is well under the 192 byte limit" );
	// the cvar bridge carries the context with its '|'
	const State st = { 3, Stage::Play, 8.0f, mine, 0, { 1, 2, 3, 4, 5, 6, 7, 8, 9 } };
	State back;
	Check( ParseStateText( StateText( st ).c_str(), back ) && back.myVote == mine && back.counts.size() == 9, "play stage: the state text round trips with nine counts" );
	const std::vector<std::string> split = SplitOptions(( ctx + ";Default;Zombie;Classic" ).c_str());
	Check( split.size() == 4 && split[0] == "Team Deathmatch|5", "play stage: the context with '|' survives the options text" );
}

// P15cz.3: the kind rows of the Play stage (Zombie, Team Deathmatch, Free For All)
std::vector<tf_create_server::GamePlay> FivePlays()
{
	using tf_create_server::GamePlay;
	return { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll, GamePlay::Ghost, GamePlay::Zombie };
}

const std::vector<std::string> &FifteenOptions()
{
	static const std::vector<std::string> o = { "Default", "Team Deathmatch", "Free For All", "Ghost", "Zombie", "Classic", "Survivor", "Nemesis", "Mix", "Default", "Gun game", "Random", "Default", "Gun game", "Random" };
	return o;
}

const std::vector<std::string> &NineteenOptions()
{
	static const std::vector<std::string> o = { "Default", "Team Deathmatch", "Free For All", "Ghost", "Zombie", "Classic", "Survivor", "Nemesis", "Mix", "Default", "Gun game", "Random", "Default", "Gun game", "Random", "Sequential", "Random", "Sequential", "Random" };
	return o;
}

// P15dc.2 (D2.3, D2.4): the order rows and the four-part context
void TestOrderRows()
{
	using tf_create_server::GamePlay;
	const PlayRows r = MakePlayRows( FivePlays());
	Check( r.orderN == 2 && r.order[0].playOption == 1 && r.order[0].kindCount == 2 && r.order[0].firstKind == 10 && r.order[1].playOption == 2 && r.order[1].kindCount == 2 && r.order[1].firstKind == 12 && TotalKinds( r ) == 10, "order rows: Team Deathmatch 1:2 at tile 10, Free For All 2:2 at tile 12 (after every kind tile)" );
	const PlayRows noTdm = MakePlayRows( { GamePlay::Default, GamePlay::FreeForAll, GamePlay::Zombie } );
	Check( noTdm.n == 2 && noTdm.orderN == 1 && noTdm.order[0].playOption == 1 && noTdm.order[0].firstKind == 7, "order rows: without Team Deathmatch there is one order row, after Zombie 4 + Free For All 3" );
	const PlayRows noDm = MakePlayRows( { GamePlay::Default, GamePlay::Zombie } );
	Check( noDm.orderN == 0 && MakePlayRows( { GamePlay::Default, GamePlay::Ghost } ).orderN == 0, "order rows: none without a deathmatch play" );
	Check( PlayContext( "Default", r ) == "Default|5|4:4,1:3,2:3|1:2,2:2" && PlayContext( "Default", noDm ) == "Default|2|1:4" && PlayContext( "Default", noTdm ) == "Default|3|2:4,1:3|1:2", "order rows: the four-part context prints only when there are order rows" );
	PlayRows back; std::string name;
	Check( ParsePlayRows( "Default|5|4:4,1:3,2:3|1:2,2:2", 19, NineteenOptions(), name, back ) && name == "Default" && back.n == 3 && back.orderN == 2 && back.order[0].playOption == 1 && back.order[0].firstKind == 10 && back.order[1].firstKind == 12, "order rows: the four-part context round trips" );
	Check( ParsePlayRows( PlayContext( "Team Deathmatch", r ), 19, NineteenOptions(), name, back ) && name == "Team Deathmatch" && back.orderN == 2, "order rows: PlayContext then ParsePlayRows" );
	Check( ParsePlayRows( "Default|5|4:4,1:3,2:3", 15, FifteenOptions(), name, back ) && back.orderN == 0 && back.n == 3, "order rows: a three-part context has no order row" );
	Check( !ParsePlayRows( "Default|5|4:4,1:3,2:3|1:2,2:2", 15, FifteenOptions(), name, back ) && back.orderN == 0 && back.n == 0, "order rows: the order tiles must be in the option count" );
	Check( !ParsePlayRows( "Default|5|4:4,1:3,2:3|0:2", 17, NineteenOptions(), name, back ) && !ParsePlayRows( "Default|5|4:4,1:3,2:3|1:2,1:2", 19, NineteenOptions(), name, back ) && !ParsePlayRows( "Default|5|4:4,1:3,2:3|1:3", 18, NineteenOptions(), name, back )
		&& !ParsePlayRows( "Default|5|4:4,1:3,2:3|", 15, FifteenOptions(), name, back ) && !ParsePlayRows( "Default|5|4:4,1:3,2:3|1:2|1:2", 17, NineteenOptions(), name, back ) && !ParsePlayRows( "Default|5||1:2", 7, NineteenOptions(), name, back ), "order rows: an order row on a play with no kind row, two on one play, three tiles, an empty or a fifth part are refused" );
	Check( OrderRowOfPlay( r, 1 ) == 0 && OrderRowOfPlay( r, 2 ) == 1 && OrderRowOfPlay( r, 4 ) == -1 && OrderRowOfPlay( r, -1 ) == -1 && OrderRowOfPos( r, 10 ) == 0 && OrderRowOfPos( r, 11 ) == 0 && OrderRowOfPos( r, 12 ) == 1 && OrderRowOfPos( r, 13 ) == 1 && OrderRowOfPos( r, 14 ) == -1 && OrderRowOfPos( r, 9 ) == -1 && OrderRowOfPos( r, -1 ) == -1, "order rows: OrderRowOfPlay and OrderRowOfPos" );
	Check( KindInRowOf( r, 1, 5 ) == 1 && KindInRowOf( r, 1, 9 ) == -1 && KindInRowOf( r, 1, -1 ) == -1 && KindInRowOf( r, 0, 5 ) == -1 && KindInRowOf( r, 4, 2 ) == 2, "order rows: KindInRowOf is the index in the play's own row" );
	Check( OrderRowShown( GamePlay::TeamDeathmatch, 1 ) && OrderRowShown( GamePlay::FreeForAll, 2 ) && !OrderRowShown( GamePlay::TeamDeathmatch, 0 ) && !OrderRowShown( GamePlay::TeamDeathmatch, -1 ) && !OrderRowShown( GamePlay::Zombie, 1 ) && !OrderRowShown( GamePlay::Default, 2 ) && !OrderRowShown( GamePlay::Ghost, 1 ), "order rows: shown for Team Deathmatch / Free For All with Gun game or Random only" );
}

void TestPackPlayVote()
{
	int p, k, o;
	bool all = true;
	for( int pp = 0; pp <= 5; pp++ )
		for( int kk = 0; kk <= 4; kk++ )
			for( int oo = 0; oo <= 2; oo++ )
			{
				UnpackPlayVote( PackPlayVote( pp, kk, oo ), p, k, o );
				all = all && p == pp && k == kk && o == oo;
			}
	Check( all, "play vote: every play, kind and order value round trips" );
	UnpackPlayVote( PackPlayVote( 8, 0, 0 ), p, k, o );
	Check( p == 0 && k == 0 && o == 0, "play vote: a play out of range packs as none" );
	UnpackPlayVote( PackPlayVote( 2, 9, 1 ), p, k, o );
	Check( p == 2 && k == 0 && o == 1, "play vote: a kind out of range packs as none" );
	UnpackPlayVote( PackPlayVote( 2, 3, 4 ), p, k, o );
	Check( p == 2 && k == 3 && o == 0, "play vote: an order out of range packs as none" );
	UnpackPlayVote( PackPlayVote( -1, -1, -1 ), p, k, o );
	Check( p == 0 && k == 0 && o == 0 && PackPlayVote( 5, 4, 2 ) == ( 5 | ( 4 << 3 ) | ( 2 << 6 )), "play vote: negative picks pack as none; 5 / 4 / 2 fit" );
}

void TestPlayVoterDoneOrder()
{
	const PlayRows r = MakePlayRows( FivePlays());
	Check( !PlayVoterDone( 1, 5, -1, r ) && PlayVoterDone( 1, 5, 10, r ) && PlayVoterDone( 1, 5, 11, r ) && PlayVoterDone( 1, 6, 11, r ), "order early close: a Team Deathmatch Gun game or Random voter needs an order pick" );
	Check( PlayVoterDone( 1, 4, -1, r ) && PlayVoterDone( 1, 4, 10, r ), "order early close: a Team Deathmatch Default voter needs none (and one would not matter)" );
	Check( !PlayVoterDone( 1, 5, 12, r ) && !PlayVoterDone( 1, 5, 99, r ) && PlayVoterDone( 2, 8, 12, r ) && !PlayVoterDone( 2, 8, 10, r ), "order early close: an order pick of the other row does not count" );
	Check( !PlayVoterDone( 1, -1, 10, r ) && !PlayVoterDone( -1, -1, -1, r ) && !PlayVoterDone( 1, 8, 10, r ), "order early close: a kind pick is still needed, in its own row" );
	Check( PlayVoterDone( 0, -1, -1, r ) && PlayVoterDone( 3, -1, -1, r ) && PlayVoterDone( 4, 1, -1, r ) && !PlayVoterDone( 4, -1, -1, r ), "order early close: a play with no order row works as before (Zombie needs its kind)" );
	const PlayRows none = MakePlayRows( { GamePlay::Default, GamePlay::Zombie } );
	Check( PlayVoterDone( 1, 2, -1, none ) && PlayVoterDone( 0, -1, -1, none ), "order early close: no order row at all" );
}

void TestTallyOrderRow()
{
	const PlayRows r = MakePlayRows( FivePlays());
	int pv[4] = { 1, 1, 1, 1 }, kv[4] = { 5, 6, -1, 4 }, ov[4] = { 10, 10, 11, -1 };	// Gun game + Sequential, Random + Sequential, no kind + Random, Default (ignored)
	OrderTally t = TallyOrderRow( r, 0, pv, kv, ov, 4, 0.5f );
	Check( t.voted && t.why == KindWhy::Votes && t.order == tf_gungame_order::Order::Sequential && t.counts[0] == 2 && t.counts[1] == 1, "order tally: 2 Sequential vs 1 Random, a voter with no kind counts, a Default voter does not" );
	kv[3] = 5;
	t = TallyOrderRow( r, 0, pv, kv, ov, 4, 0.5f );
	Check( t.voted && t.why == KindWhy::TieRandom && t.counts[0] == 2 && t.counts[1] == 2, "order tally: a Gun game voter with no order counts Random" );
	Check( TallyOrderRow( r, 0, pv, kv, ov, 4, 0.0f ).order == tf_gungame_order::Order::Sequential && TallyOrderRow( r, 0, pv, kv, ov, 4, 0.99f ).order == tf_gungame_order::Order::Random, "order tally: the tie is broken by the roll" );
	ov[0] = 12;	// an order pick of the Free For All row counts Random
	t = TallyOrderRow( r, 0, pv, kv, ov, 4, 0.5f );
	Check( t.counts[0] == 1 && t.counts[1] == 3 && t.order == tf_gungame_order::Order::Random, "order tally: a pick outside the row counts Random" );
	t = TallyOrderRow( r, 1, pv, kv, ov, 4, 0.5f );
	Check( !t.voted && t.why == KindWhy::None && t.counts[0] == 0 && t.counts[1] == 0, "order tally: no voter of the play: the host's setting" );
	int dv[2] = { 1, 1 }, dk[2] = { 4, 4 }, dov[2] = { -1, -1 };
	t = TallyOrderRow( r, 0, dv, dk, dov, 2, 0.5f );
	Check( !t.voted, "order tally: only Default voters: no order" );
	Check( !TallyOrderRow( r, 5, pv, kv, ov, 4, 0.5f ).voted && !TallyOrderRow( r, -1, pv, kv, ov, 4, 0.5f ).voted && !TallyOrderRow( r, 0, nullptr, kv, ov, 4, 0.5f ).voted, "order tally: a bad row or null votes" );
	int fv[3] = { 2, 2, 1 }, fk[3] = { 8, 9, 5 }, fo[3] = { 13, 13, 10 };
	t = TallyOrderRow( r, 1, fv, fk, fo, 3, 0.5f );
	Check( t.voted && t.order == tf_gungame_order::Order::Random && t.counts[1] == 2, "order tally: the Free For All row counts its own voters only" );
}

void TestKindOrderLabel()
{
	Check( PlayKindOrderLabel( GamePlay::TeamDeathmatch, 1, 0 ) == "Team Deathmatch (Gun game, Sequential)" && PlayKindOrderLabel( GamePlay::TeamDeathmatch, 1, 1 ) == "Team Deathmatch (Gun game, Random)", "order label: Gun game names the order" );
	Check( PlayKindOrderLabel( GamePlay::FreeForAll, 2, 0 ) == "Free For All (Random, Sequential order)" && PlayKindOrderLabel( GamePlay::FreeForAll, 2, 1 ) == "Free For All (Random, Random order)", "order label: Random says 'order' (the order applies only if Random draws Gun game)" );
	Check( PlayKindOrderLabel( GamePlay::TeamDeathmatch, 1, -1 ) == "Team Deathmatch (Gun game)" && PlayKindOrderLabel( GamePlay::TeamDeathmatch, 0, 0 ) == "Team Deathmatch (Default)" && PlayKindOrderLabel( GamePlay::Zombie, 1, 0 ) == "Zombie (Survivor)" && PlayKindOrderLabel( GamePlay::TeamDeathmatch, 1, 5 ) == "Team Deathmatch (Gun game)" && PlayKindOrderLabel( GamePlay::Ghost, 1, 0 ).empty(), "order label: no order, a Default kind, Zombie and a bad order fall back to the kind label" );
	std::string label;
	Check( SplitPlayLabel( "de_dust2|Dusk|Rain~Team Deathmatch (Gun game, Sequential)", label ) == "de_dust2|Dusk|Rain" && label == "Team Deathmatch (Gun game, Sequential)", "split label: a Gun game label with an order is recognised" );
	Check( SplitPlayLabel( "x~Free For All (Random, Sequential order)", label ) == "x" && label == "Free For All (Random, Sequential order)", "split label: a Random label with an order is recognised" );
	Check( SplitPlayLabel( "x~Free For All (Random, Sequential)", label ) == "x~Free For All (Random, Sequential)" && label.empty() && SplitPlayLabel( "x~Team Deathmatch (Default, Random)", label ) == "x~Team Deathmatch (Default, Random)", "split label: an unknown order label is left alone" );
}

void TestPlayRows()
{
	using tf_create_server::GamePlay;
	const PlayRows r = MakePlayRows( FivePlays());
	Check( r.playCount == 5 && r.n == 3 && r.row[0].playOption == 4 && r.row[0].kindCount == 4 && r.row[0].firstKind == 0 && r.row[1].playOption == 1 && r.row[1].kindCount == 3 && r.row[1].firstKind == 4 && r.row[2].playOption == 2 && r.row[2].kindCount == 3 && r.row[2].firstKind == 7, "play rows: five plays give Zombie 4:4, Team Deathmatch 1:3, Free For All 2:3 at kind positions 0, 4, 7" );
	const PlayRows two = MakePlayRows( { GamePlay::Default, GamePlay::TeamDeathmatch, GamePlay::FreeForAll } );
	Check( two.n == 2 && two.row[0].playOption == 1 && two.row[0].firstKind == 0 && two.row[1].playOption == 2 && two.row[1].firstKind == 3, "play rows: plays without Zombie give two rows starting at kind position 0" );
	const PlayRows none = MakePlayRows( { GamePlay::Default, GamePlay::Ghost } );
	Check( none.n == 0 && none.playCount == 2, "play rows: no play with kinds, no row" );
	Check( PlayContext( "Default", r ) == "Default|5|4:4,1:3,2:3|1:2,2:2" && PlayContext( "Ghost", none ) == "Ghost", "play rows: the context text; no row is the plain name" );
	PlayRows back; std::string name;
	Check( ParsePlayRows( "Default|5|4:4,1:3,2:3", 15, FifteenOptions(), name, back ) && name == "Default" && back.playCount == 5 && back.n == 3 && back.row[1].firstKind == 4 && back.row[2].firstKind == 7, "play rows: the three-part context round trips" );
	std::vector<std::string> nine( FifteenOptions().begin(), FifteenOptions().begin() + 9 );
	Check( ParsePlayRows( "Zombie|5", 9, nine, name, back ) && name == "Zombie" && back.n == 1 && back.row[0].playOption == 4 && back.row[0].kindCount == 4 && back.row[0].firstKind == 0, "play rows: the P15cr.5 two-part context is one Zombie row" );
	Check( ParsePlayRows( "Default", 5, nine, name, back ) && back.n == 0 && back.playCount == -1 && name == "Default", "play rows: a context with no '|' has no row" );
	Check( ParsePlayRows( "Default|5|", 5, nine, name, back ) && back.n == 0 && back.playCount == 5, "play rows: an empty row text has no row" );
	Check( !ParsePlayRows( "Default|5|9:3", 8, nine, name, back ) && back.n == 0, "play rows: a row on a play that does not exist is refused" );
	Check( !ParsePlayRows( "Default|5|1:x", 8, nine, name, back ) && !ParsePlayRows( "Default|5|1:9", 14, nine, name, back ) && !ParsePlayRows( "Default|5|1:0", 5, nine, name, back ) && !ParsePlayRows( "Default|5|1", 5, nine, name, back ), "play rows: a bad or missing kind count is refused" );
	Check( !ParsePlayRows( "Default|5|1:3,1:3", 11, nine, name, back ) && ParsePlayRows( "Default|5|2:3,1:3", 11, nine, name, back ) && back.row[0].playOption == 2 && back.row[1].playOption == 1 && back.row[1].firstKind == 3, "play rows: a play holds one row; the rows keep the order of the text" );
	Check( !ParsePlayRows( "Default|5|1:3", 9, nine, name, back ) && !ParsePlayRows( "Default|5|1:3|x", 8, nine, name, back ), "play rows: the rows must account for every option; a fourth part is refused" );
	Check( RowOfPlay( r, 4 ) == 0 && RowOfPlay( r, 1 ) == 1 && RowOfPlay( r, 2 ) == 2 && RowOfPlay( r, 0 ) == -1 && RowOfPlay( r, -1 ) == -1, "play rows: RowOfPlay" );
	Check( RowOfKind( r, 0 ) == 0 && RowOfKind( r, 3 ) == 0 && RowOfKind( r, 4 ) == 1 && RowOfKind( r, 6 ) == 1 && RowOfKind( r, 7 ) == 2 && RowOfKind( r, 9 ) == 2 && RowOfKind( r, 10 ) == -1 && RowOfKind( r, -1 ) == -1, "play rows: RowOfKind" );
	Check( KindCountFor( GamePlay::Zombie ) == 4 && KindCountFor( GamePlay::TeamDeathmatch ) == 3 && KindCountFor( GamePlay::FreeForAll ) == 3 && KindCountFor( GamePlay::Default ) == 0 && KindCountFor( GamePlay::Ghost ) == 0 && kDeathmatchKinds == 3 && kMaxKindRows == 3, "play rows: kind counts" );
}

void TestPlayVoterDoneRows()
{
	const PlayRows r = MakePlayRows( FivePlays());
	Check( !PlayVoterDone( 1, -1, r ) && !PlayVoterDone( 2, -1, r ) && !PlayVoterDone( 4, -1, r ), "play voter (rows): a Team Deathmatch, Free For All or Zombie voter with no kind has not voted" );
	Check( PlayVoterDone( 1, 4, r ) && PlayVoterDone( 1, 6, r ) && PlayVoterDone( 2, 7, r ) && PlayVoterDone( 2, 9, r ) && PlayVoterDone( 4, 0, r ) && PlayVoterDone( 4, 3, r ), "play voter (rows): a kind in his own row is a vote" );
	Check( !PlayVoterDone( 1, 7, r ) && !PlayVoterDone( 1, 0, r ) && !PlayVoterDone( 2, 4, r ) && !PlayVoterDone( 4, 5, r ) && !PlayVoterDone( 1, 99, r ), "play voter (rows): a kind in another row, or out of range, is not" );
	Check( PlayVoterDone( 0, -1, r ) && PlayVoterDone( 3, 5, r ) && !PlayVoterDone( -1, 5, r ) && !PlayVoterDone( -1, -1, r ), "play voter (rows): a play with no row has voted with or without a kind; no play pick has not" );
}

void TestTallyKindRow()
{
	const PlayRows r = MakePlayRows( FivePlays());
	const PlayRow tdm = r.row[1];
	const int random = (int)tf_deathmatch_type::DeathmatchType::Random;
	int pv[4] = { 1, 1, 1, 4 }, kv[4] = { 5, 5, 6, 1 };
	KindTally t = TallyKindRow( tdm, pv, kv, 4, random, 0.5f );
	Check( t.voted && t.why == KindWhy::Votes && t.kind == 1 && t.counts[0] == 0 && t.counts[1] == 2 && t.counts[2] == 1, "kind tally: 2 Gun game + 1 Random -> Gun game; the Zombie voter is ignored" );
	kv[1] = -1;
	kv[2] = -1;
	t = TallyKindRow( tdm, pv, kv, 4, random, 0.5f );
	Check( t.voted && t.why == KindWhy::Votes && t.kind == 2 && t.counts[1] == 1 && t.counts[2] == 2, "kind tally: a voter with no kind counts for Random" );
	kv[2] = 4;
	t = TallyKindRow( tdm, pv, kv, 4, random, 0.0f );
	Check( t.voted && t.why == KindWhy::TieRandom && t.kind == 0 && t.counts[0] == 1 && t.counts[1] == 1 && t.counts[2] == 1, "kind tally: a three-way tie, roll 0.0 -> Default" );
	t = TallyKindRow( tdm, pv, kv, 4, random, 0.5f );
	Check( t.why == KindWhy::TieRandom && t.kind == 1, "kind tally: the tie at roll 0.5 -> Gun game" );
	t = TallyKindRow( tdm, pv, kv, 4, random, 0.999f );
	Check( t.why == KindWhy::TieRandom && t.kind == 2, "kind tally: the tie at roll 0.999 -> Random" );
	kv[0] = 9;	// a kind pick in the Free For All row is not a Team Deathmatch kind: counts for Random
	t = TallyKindRow( tdm, pv, kv, 4, random, 0.5f );
	Check( t.counts[2] == 2 && t.counts[0] == 1 && t.counts[1] == 0, "kind tally: a kind pick outside the row counts for the no-pick kind" );
	t = TallyKindRow( tdm, pv, kv, 0, random, 0.5f );
	Check( !t.voted && t.why == KindWhy::None, "kind tally: no voter, no kind" );
	t = TallyKindRow( r.row[2], pv, kv, 4, random, 0.5f );
	Check( !t.voted && t.why == KindWhy::None, "kind tally: no voter of the Free For All play" );
	int zp[2] = { 4, 1 }, zk[2] = { 1, 5 };
	const ZombieKindTally zt = TallyZombieKind( zp, zk, 2, 4, 0.5f );
	t = TallyKindRow( tdm, zp, zk, 2, random, 0.5f );
	Check( zt.voted && zt.type == tf_zombie_type::ZombieType::Survivor && t.voted && t.kind == 1, "kind tally: a Zombie voter (Survivor) and a Team Deathmatch voter (Gun game) in one stage tally their own rows" );
	Check( !strcmp( KindWhyName( KindWhy::Votes ), "votes" ) && !strcmp( KindWhyName( KindWhy::TieRandom ), "tie-random" ) && !strcmp( KindWhyName( KindWhy::None ), "none" ), "kind tally: why names" );
}

void TestPlayKindLabel()
{
	using tf_create_server::GamePlay;
	Check( PlayKindLabel( GamePlay::TeamDeathmatch, 0 ) == "Team Deathmatch (Default)" && PlayKindLabel( GamePlay::TeamDeathmatch, 1 ) == "Team Deathmatch (Gun game)" && PlayKindLabel( GamePlay::FreeForAll, 2 ) == "Free For All (Random)", "kind label: Team Deathmatch and Free For All" );
	Check( PlayKindLabel( GamePlay::Zombie, 1 ) == "Zombie (Survivor)" && PlayKindLabel( GamePlay::Zombie, 3 ) == "Zombie (Mix)", "kind label: Zombie keeps its labels" );
	Check( PlayKindLabel( GamePlay::Default, 0 ).empty() && PlayKindLabel( GamePlay::Ghost, 1 ).empty() && PlayKindLabel( GamePlay::TeamDeathmatch, 3 ).empty() && PlayKindLabel( GamePlay::TeamDeathmatch, -1 ).empty(), "kind label: a play with no row and a kind out of range give nothing" );
	Check( !strcmp( PlayKindName( GamePlay::TeamDeathmatch, 1 ), "Gun game" ) && !strcmp( PlayKindName( GamePlay::Zombie, 2 ), "Nemesis" ) && !*PlayKindName( GamePlay::Ghost, 0 ), "kind name: the tile texts" );
	std::string label;
	Check( SplitPlayLabel( "Time~Free For All (Gun game)", label ) == "Time" && label == "Free For All (Gun game)", "split label: a Free For All label is recognised" );
	Check( SplitPlayLabel( "x~Team Deathmatch (Random)", label ) == "x" && label == "Team Deathmatch (Random)", "split label: a Team Deathmatch label is recognised" );
	Check( SplitPlayLabel( "x~Zombie (Survivor)", label ) == "x" && label == "Zombie (Survivor)", "split label: a Zombie label still is" );
	Check( SplitPlayLabel( "x~Team Deathmatch (Nope)", label ) == "x~Team Deathmatch (Nope)" && label.empty(), "split label: an unknown label is left alone" );
}

void TestPlayStageWorstCase19()
{
	using tf_create_server::GamePlay;
	const PlayRows r = MakePlayRows( FivePlays());
	std::vector<std::string> opts = NineteenOptions();
	const std::string ctx = PlayContext( "Team Deathmatch", r );
	int counts[19];
	for( int i = 0; i < 19; i++ )
		counts[i] = i + 1;
	unsigned char buf[kMaxMessageBytes];
	const int len = Encode( Stage::Play, 8.0f, PackPlayVote( 2, 3, 2 ), 0, counts, 19, &ctx, &opts, buf, sizeof( buf ));
	Stage s; float secs; int my, win; std::vector<int> c; bool strs; std::string cx; std::vector<std::string> o;
	Check( kMaxMessageBytes == 256 && len == 225 && Decode( buf, len, s, secs, my, win, c, strs, cx, o ) && s == Stage::Play && o == opts && c.size() == 19 && cx == ctx && c[18] == 19, "play stage: 5 plays + 10 kinds + 4 order tiles encode and decode in 225 bytes (the worst case, 31 to spare of 256)" );
	int pp, kp, op;
	UnpackPlayVote( (unsigned char)my, pp, kp, op );
	Check( pp == 2 && kp == 3 && op == 2, "play stage: the packed myVote carries the play, the kind within its row and the order" );
	std::vector<std::string> many = opts;
	many.push_back( "x" );
	Check( Encode( Stage::Play, 1.0f, 0, 0, counts, 20, &ctx, &many, buf, sizeof( buf )) < 0, "play stage: twenty options are refused" );
	std::string text = "4 2 80 0 0";
	for( int i = 1; i <= 19; i++ )
		text += " " + std::to_string( i );
	State st;
	Check( ParseStateText( text.c_str(), st ) && st.counts.size() == 19 && st.counts[18] == 19, "play stage: the state text parses 19 counts" );
	Check( !ParseStateText(( text + " 20" ).c_str(), st ), "play stage: the state text refuses 20 counts" );
	Check( kMaxStageOptions == 19 && kMaxPlayStageOptions == kMaxPlayOptions + kZombieKinds + 2 * kDeathmatchKinds + kMaxOrderRows * kGunGameOrders, "play stage: kMaxStageOptions is the larger of the Play and the Weather stage" );
}

// P15dc.2 (D2.6): six map names of the longest length with the longest voted label as the context fit the message buffer
void TestMapStageLongLabel()
{
	unsigned char buf[kMaxMessageBytes];
	std::vector<std::string> six;
	for( int i = 0; i < 6; i++ )
		six.push_back( std::string( kMaxNameChars, (char)( 'a' + i )));
	const int sc[6] = { 1, 2, 3, 4, 5, 6 };
	const std::string ctx = PlayKindOrderLabel( GamePlay::TeamDeathmatch, 2, 0 );
	const int len = Encode( Stage::Map, 12.0f, 1, 0, sc, 6, &ctx, &six, buf, sizeof( buf ));
	Stage s; float secs; int my, win; std::vector<int> c; bool strs; std::string cx; std::vector<std::string> o;
	Check( ctx == "Team Deathmatch (Random, Sequential order)" && len > 0 && len <= kMaxMessageBytes && Decode( buf, len, s, secs, my, win, c, strs, cx, o ) && o == six && cx == ctx, "map stage: six names of 23 characters and the longest voted label fit the message buffer" );
}

void TestMapVoteSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestPlayContext();
	TestPlayRows();
	TestPlayVoterDoneRows();
	TestTallyKindRow();
	TestPlayKindLabel();
	TestPlayStageWorstCase19();
	TestMapStageLongLabel();
	TestOrderRows();
	TestPackPlayVote();
	TestPlayVoterDoneOrder();
	TestTallyOrderRow();
	TestKindOrderLabel();
	TestPlayVoterDone();
	TestTallyZombieKind();
	TestPlayStageEncode();
	TestTeamTimeline();
	TestTeamWire();
	TestYourTeam();
	TestScreenStages();
	TestWeatherTimeline();
	TestWeatherOptions();
	TestWeatherTally();
	TestWeatherWire();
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
