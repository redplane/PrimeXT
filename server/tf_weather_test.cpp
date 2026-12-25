/*
tf_weather_test.cpp - Tactical Force P15ck.2: the weather test commands (test build only)
  tf_test_weather:           the self-test of the pure weather rules (chances, Dark family, fairness, host choices, vote text, per-map bans, single-player, wire, the shipped data file)
  tf_dev_weather <time> <kind> [none|light|dense]: applies a plan now (time original|dawn|dusk|night|random; kind random|clear|rain|snow|fog|storm), re-sends TFWeather to every player
  tf_dev_weather_seed <n|now>: the next map load uses this seed; "now" re-picks the plan of this map with a fresh seed
  tf_dev_weather_sky <slot|map>: shows one sky slot (tf_dusk1 or dusk1) or the map's own sky now (P15ck.3; the plan is kept)
  tf_dev_thunder [seed] / tf_dev_thunder_seed <n>: sends one lightning strike now (P15ck.7; refused without an active storm plan)
  tf_dev_weather_info:       prints the current plan, the family, the map's row of the data file and the map's own sky and fog
  tf_dev_fogcull 1:          logs "TFFOGCULL host=<n> ent=<n> dist=<d> cull=<0|1> cap=<u>" for every player or NPC the fog cull judges (P15ck.6; bot side: "TFBOTFOG" and tf_test_bot_vision)
Every command refuses in single-player ("TFWEATHER refuse cmd=<cmd> why=singleplayer"). Prints "TFWEATHERTEST ok|FAIL <what>" lines and a summary.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "tf_weather_server.h"
#include "tf_weather_maps.h"
#include "tf_weather_rules.h"
#include "tf_weather_skies.h"
#include "tf_weather_fog.h"
#include "tf_occlusion.h"
#include <cmath>
#include <vector>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <string>

namespace
{
using namespace tf_weather_rules;
namespace wc = tf_weather_choice;

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "TFWEATHERTEST ok %s\n", name ); }
	else { g_failed++; ALERT( at_console, "TFWEATHERTEST FAIL %s\n", name ); }
}

Plan PickSeed( Family f, unsigned short seed, wc::HostTime t = wc::HostTime::Random, wc::HostKind k = wc::HostKind::Random, Bans b = Bans(), bool fair = true )
{
	PickInput in;
	in.family = f;
	in.seed = seed;
	in.time = t;
	in.kind = k;
	in.bans = b;
	in.applyFairness = fair;
	return Pick( in );
}

bool Near( double got, int want ) { return fabs( got - want ) <= 2.0; }

void TestChances( void )
{
	const Chances &o = ChancesFor( Family::Open ), &d = ChancesFor( Family::Dark );
	const int ot[4] = { 40, 20, 20, 20 }, op[3] = { 70, 18, 12 }, of[3] = { 80, 15, 5 };
	const int dt[4] = { 0, 0, 50, 50 }, dp[3] = { 55, 45, 0 }, df[3] = { 60, 30, 10 };
	bool same = o.storm == 30 && d.storm == 35;
	for( int i = 0; i < 4; i++ ) same = same && o.time[i] == ot[i] && d.time[i] == dt[i];
	for( int i = 0; i < 3; i++ ) same = same && o.precip[i] == op[i] && d.precip[i] == dp[i] && o.fog[i] == of[i] && d.fog[i] == df[i];
	Check( same, "chance table: Open and Dark rows are the human's numbers" );

	for( int pass = 0; pass < 2; pass++ )
	{
		const Family fam = pass ? Family::Dark : Family::Open;
		const Chances &c = pass ? d : o;
		const char *fn = FamilyName( fam );
		int t[4] = {}, p[3] = {}, f[3] = {}, rainy = 0, storms = 0;
		for( int seed = 1; seed <= 10000; seed++ )
		{
			const Plan pl = PickSeed( fam, (unsigned short)seed, wc::HostTime::Random, wc::HostKind::Random, Bans(), false );
			t[(int)pl.time]++;
			p[(int)pl.precip]++;
			f[(int)pl.fog]++;
			if( pl.precip == Precip::Rain ) { rainy++; storms += pl.storm ? 1 : 0; }
		}
		bool ok = true;
		for( int i = 0; i < 4; i++ ) ok = ok && Near( t[i] / 100.0, c.time[i] );
		Check( ok, ( std::string( fn ) + ": time of day within 2 points of the table over 10000 seeds" ).c_str() );
		ok = true;
		for( int i = 0; i < 3; i++ ) ok = ok && Near( p[i] / 100.0, c.precip[i] );
		Check( ok, ( std::string( fn ) + ": precipitation within 2 points of the table" ).c_str() );
		ok = true;
		for( int i = 0; i < 3; i++ ) ok = ok && Near( f[i] / 100.0, c.fog[i] );
		Check( ok, ( std::string( fn ) + ": fog within 2 points of the table" ).c_str() );
		Check( rainy > 0 && Near( storms * 100.0 / rainy, c.storm ), ( std::string( fn ) + ": thunderstorm share of the rainy plans within 2 points" ).c_str() );

		// the fairness limits move a few plans: Snow + Original -> Dawn, Night + Dense -> Light (independent draws, so the shift is computable)
		int t2[4] = {}, f2[3] = {};
		for( int seed = 1; seed <= 10000; seed++ )
		{
			const Plan pl = PickSeed( fam, (unsigned short)seed );
			t2[(int)pl.time]++;
			f2[(int)pl.fog]++;
		}
		const double snow = c.precip[2] / 100.0, night = c.time[3] / 100.0;
		ok = Near( t2[0] / 100.0, (int)floor( c.time[0] * ( 1.0 - snow ) + 0.5 )) && Near( t2[1] / 100.0, (int)floor( c.time[1] + c.time[0] * snow + 0.5 ));
		Check( ok, ( std::string( fn ) + ": after the fairness limits Original and Dawn follow the table shifted by Snow + Original" ).c_str() );
		ok = Near( f2[2] / 100.0, (int)floor( c.fog[2] * ( 1.0 - night ) + 0.5 )) && Near( f2[1] / 100.0, (int)floor( c.fog[1] + c.fog[2] * night + 0.5 ));
		Check( ok, ( std::string( fn ) + ": after the fairness limits Light and Dense follow the table shifted by Night + Dense" ).c_str() );
	}
}

void TestDark( void )
{
	bool never = true, refusedAll = true, snowNever = true;
	for( int seed = 1; seed <= 10000; seed++ )
	{
		const Plan p = PickSeed( Family::Dark, (unsigned short)seed );
		never = never && p.time != TimeOfDay::Original && p.time != TimeOfDay::Dawn && p.precip != Precip::Snow && p.family == Family::Dark;
	}
	Check( never, "Dark: never Original, Dawn or snow (10000 seeds)" );
	for( int seed = 1; seed <= 500; seed++ )
	{
		const Plan s = PickSeed( Family::Dark, (unsigned short)seed, wc::HostTime::Random, wc::HostKind::Snow );
		const Plan o = PickSeed( Family::Dark, (unsigned short)seed, wc::HostTime::Original );
		const Plan w = PickSeed( Family::Dark, (unsigned short)seed, wc::HostTime::Dawn );
		refusedAll = refusedAll && ( s.corrections & kRefusedFamily ) && ( o.corrections & kRefusedFamily ) && ( w.corrections & kRefusedFamily )
			&& ( o.time == TimeOfDay::Dusk || o.time == TimeOfDay::Night ) && ( w.time == TimeOfDay::Dusk || w.time == TimeOfDay::Night );
		snowNever = snowNever && s.precip != Precip::Snow && s.why == Why::Forced;
	}
	Check( refusedAll, "Dark: forced snow, Original and Dawn are refused (RefusedFamily) and re-drawn" );
	Check( snowNever && PickSeed( Family::Dark, 7, wc::HostTime::Night ).time == TimeOfDay::Night
		&& !( PickSeed( Family::Dark, 7, wc::HostTime::Night ).corrections & kRefusedFamily ), "Dark: a forced snow is never snow; a forced Night is kept without a refusal" );
	Check( PickSeed( Family::Open, 9, wc::HostTime::Original ).time == TimeOfDay::Original && PickSeed( Family::Open, 9, wc::HostTime::Dawn ).time == TimeOfDay::Dawn,
		"Open: Original and Dawn are used when forced" );
}

void TestFairness( void )
{
	unsigned short seed = 0;
	for( int s = 1; s <= 10000 && !seed; s++ )
	{
		const Plan raw = PickSeed( Family::Dark, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Random, Bans(), false );
		if( raw.time == TimeOfDay::Night && raw.fog == Fog::Dense )
			seed = (unsigned short)s;
	}
	Check( seed != 0, "fairness: a seed with Night + Dense exists" );
	const Plan fixed = PickSeed( Family::Dark, seed );
	Check( fixed.time == TimeOfDay::Night && fixed.fog == Fog::Light && ( fixed.corrections & kNightDenseToLight ), "fairness: Night + Dense fog becomes Light fog (bit set)" );
	const Plan forcedNight = PickSeed( Family::Open, seed, wc::HostTime::Night );
	Check( !( forcedNight.fog == Fog::Dense ), "fairness: a forced Night never has Dense fog" );

	const Plan snow = PickSeed( Family::Open, 5, wc::HostTime::Original, wc::HostKind::Snow );
	Check( snow.precip == Precip::Snow && snow.time == TimeOfDay::Dawn && ( snow.corrections & kSnowOriginalToDawn ), "fairness: Snow + Original becomes Dawn (bit set)" );
	const Plan storm = PickSeed( Family::Open, 5, wc::HostTime::Random, wc::HostKind::Storm );
	Check( storm.storm && storm.precip == Precip::Rain, "fairness: a thunderstorm always has rain" );

	bool inv = true;
	for( int s = 1; s <= 2000; s++ )
		for( int k = 0; k < (int)wc::HostKind::Count; k++ )
			for( int t = 0; t < (int)wc::HostTime::Count; t++ )
				for( int f = 0; f < 2; f++ )
				{
					const Plan p = PickSeed( f ? Family::Dark : Family::Open, (unsigned short)s, (wc::HostTime)t, (wc::HostKind)k );
					if( !Active( p ))
						continue;
					inv = inv && ( !p.storm || p.precip == Precip::Rain ) && !( p.time == TimeOfDay::Night && p.fog == Fog::Dense )
						&& !( p.precip == Precip::Snow && p.time == TimeOfDay::Original );
				}
	Check( inv, "fairness: no plan, random, forced or voted, breaks a limit (2000 seeds x every choice x both families)" );
}

void TestHostChoices( void )
{
	bool clear = true, rain = true, snow = true, fog = true, storm = true;
	for( int s = 1; s <= 500; s++ )
	{
		const Plan c = PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Clear );
		clear = clear && c.precip == Precip::None && c.fog == Fog::None && !c.storm;
		const Plan r = PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Rain );
		rain = rain && r.precip == Precip::Rain && !r.storm;
		const Plan sn = PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Snow );
		snow = snow && sn.precip == Precip::Snow && !sn.storm;
		const Plan f = PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Fog );
		fog = fog && f.precip == Precip::None && !f.storm && f.fog != Fog::None;
		const Plan st = PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Storm );
		storm = storm && st.precip == Precip::Rain && st.storm;
	}
	Check( clear, "host: Clear = no precipitation, no fog, no storm" );
	Check( rain, "host: Rain = rain without a storm" );
	Check( snow, "host: Snow = snow without a storm (Open)" );
	Check( fog, "host: Fog = no precipitation, fog present" );
	Check( storm, "host: Thunderstorm = rain + storm" );

	const Plan off = PickSeed( Family::Open, 3, wc::HostTime::Night, wc::HostKind::Off );
	Check( off.family == Family::Off && !Active( off ) && off.why == Why::Off && off.time == TimeOfDay::Original && off.precip == Precip::None && off.fog == Fog::None && !off.storm,
		"host: Off = family Off, no plan" );
	const Plan offFam = PickSeed( Family::Off, 3 );
	Check( offFam.family == Family::Off && !Active( offFam ) && offFam.why == Why::Off, "rules: family Off gives no plan" );
	Check( PickSeed( Family::Open, 3 ).why == Why::Random && PickSeed( Family::Open, 3, wc::HostTime::Dusk ).why == Why::Forced
		&& PickSeed( Family::Open, 3, wc::HostTime::Random, wc::HostKind::Rain ).why == Why::Forced, "host: why is random without a setting, forced with one" );

	wc::HostKind k = wc::HostKind::Snow;
	wc::HostTime t = wc::HostTime::Night;
	Check( !wc::FromSetting( "blizzard", k ) && k == wc::HostKind::Random, "host: an unknown kind word is unknown and Random" );
	Check( !wc::FromSetting( "midnight", t ) && t == wc::HostTime::Random, "host: an unknown time word is unknown and Random" );
	Check( wc::FromSetting( "  StOrM ", k ) && k == wc::HostKind::Storm && wc::FromSetting( "NIGHT", t ) && t == wc::HostTime::Night, "host: words ignore spaces and letter case" );
	Check( wc::FromSetting( "", k ) && k == wc::HostKind::Random && wc::FromSetting( nullptr, t ) && t == wc::HostTime::Random, "host: an empty or missing word is Random" );
	bool words = true;
	for( int i = 0; i < (int)wc::HostKind::Count; i++ )
	{
		wc::HostKind r;
		words = words && wc::FromSetting( wc::SettingWord( (wc::HostKind)i ), r ) && (int)r == i && *wc::Label( (wc::HostKind)i );
	}
	for( int i = 0; i < (int)wc::HostTime::Count; i++ )
	{
		wc::HostTime r;
		words = words && wc::FromSetting( wc::SettingWord( (wc::HostTime)i ), r ) && (int)r == i && *wc::Label( (wc::HostTime)i );
	}
	Check( words && !strcmp( wc::Label( wc::HostKind::Storm ), "Thunderstorm" ), "host: every word round-trips; the storm label is Thunderstorm" );
	Check( !wc::OfferedInDark( wc::HostKind::Snow ) && !wc::OfferedInDark( wc::HostTime::Original ) && !wc::OfferedInDark( wc::HostTime::Dawn )
		&& wc::OfferedInDark( wc::HostKind::Storm ) && wc::OfferedInDark( wc::HostTime::Night ), "host: Dark offers neither Snow, Original nor Dawn" );
}

void TestVoted( void )
{
	wc::HostTime t;
	wc::HostKind k;
	wc::ParseVote( "night rain", t, k );
	Check( t == wc::HostTime::Night && k == wc::HostKind::Rain, "vote: both rows" );
	wc::ParseVote( "random storm", t, k );
	Check( t == wc::HostTime::Random && k == wc::HostKind::Storm, "vote: the time row random" );
	wc::ParseVote( "dusk random", t, k );
	Check( t == wc::HostTime::Dusk && k == wc::HostKind::Random, "vote: the kind row random" );
	wc::ParseVote( "banana split", t, k );
	Check( t == wc::HostTime::Random && k == wc::HostKind::Random, "vote: junk is random" );
	wc::ParseVote( "", t, k );
	Check( t == wc::HostTime::Random && k == wc::HostKind::Random, "vote: empty is random" );
	wc::ParseVote( nullptr, t, k );
	Check( t == wc::HostTime::Random && k == wc::HostKind::Random, "vote: null is random" );
	wc::ParseVote( "  dawn   snow  extra", t, k );
	Check( t == wc::HostTime::Dawn && k == wc::HostKind::Snow, "vote: extra spaces and words" );
	char buf[32];
	wc::FormatVote( wc::HostTime::Night, wc::HostKind::Storm, buf, sizeof( buf ));
	Check( !strcmp( buf, "night storm" ), "vote: FormatVote" );
	wc::FormatVote( wc::HostTime::Random, wc::HostKind::Random, buf, sizeof( buf ));
	wc::ParseVote( buf, t, k );
	Check( !strcmp( buf, "random random" ) && t == wc::HostTime::Random && k == wc::HostKind::Random, "vote: random random round-trips" );
	PickInput in;
	in.family = Family::Open;
	in.seed = 11;
	in.time = wc::HostTime::Night;
	in.timeVoted = true;
	Check( Pick( in ).why == Why::Voted, "vote: a voted row gives why = Voted" );
	in.time = wc::HostTime::Random;
	in.kind = wc::HostKind::Rain;
	in.kindVoted = true;
	Check( Pick( in ).why == Why::Voted, "vote: a voted kind gives why = Voted" );
	in.kind = wc::HostKind::Random;
	Check( Pick( in ).why == Why::Random, "vote: a voted flag on a random row is not a vote" );
	// the fairness limits apply to a voted plan
	in.family = Family::Open;
	in.time = wc::HostTime::Original;
	in.kind = wc::HostKind::Snow;
	in.timeVoted = in.kindVoted = true;
	const Plan p = Pick( in );
	Check( p.why == Why::Voted && p.time == TimeOfDay::Dawn && p.precip == Precip::Snow, "vote: a voted Snow + Original becomes Dawn" );
	Check(( p.corrections & kSnowOriginalToDawn ) != 0, "vote: the Snow + Original correction is reported (fix=snow-original-to-dawn)" );
	// P15ck.9: a voted kind the map bans is re-drawn and reported; the vote's Night stays
	in.time = wc::HostTime::Night;
	in.kind = wc::HostKind::Snow;
	in.bans.snow = true;
	bool redrawn = true;
	for( unsigned short seed = 1; seed < 200 && redrawn; seed++ )
	{
		in.seed = seed;
		const Plan b = Pick( in );
		redrawn = ( b.corrections & kBanned ) != 0 && b.precip != Precip::Snow && b.time == TimeOfDay::Night;
	}
	Check( redrawn, "vote: a voted Snow on a map that bans snow is re-drawn (fix=banned), Night kept (200 seeds)" );
}

const char *kGoodJson = "{ \"version\": 1, \"maps\": [ "
	"{ \"match\": [\"de_dust*\", \"De_Aztec\"], \"ban\": [\"snow\"], \"urban\": false, \"note\": \"desert\" },"
	"{ \"match\": [\"de_dust2\"], \"ban\": [\"rain\", \"unknownword\"], \"urban\": true },"
	"{ \"match\": [\"cs_city\"], \"ban\": [\"fog\", \"storm\"] } ] }";

void TestMapsFile( void )
{
	tf_weather_maps::File f;
	std::string err;
	Check( tf_weather_maps::Parse( kGoodJson, strlen( kGoodJson ), f, err ) && f.rows.size() == 3, "maps: good JSON parses" );
	Bans b = tf_weather_maps::Lookup( f, "de_dust" );
	Check( b.snow && !b.rain && !b.fog && !b.storm && !b.urban, "maps: a prefix row matches de_dust" );
	b = tf_weather_maps::Lookup( f, "DE_DUST2_CZ" );
	Check( b.snow && !b.rain && !b.urban, "maps: prefix match ignores letter case and matches the _cz name" );
	b = tf_weather_maps::Lookup( f, "de_dust2" );
	Check( b.snow && b.rain && b.storm && b.urban, "maps: several rows are united; rain bans the storm; urban is true if any row says so" );
	b = tf_weather_maps::Lookup( f, "de_aztec" );
	Check( b.snow && !b.rain, "maps: an exact row (stored in mixed case) matches" );
	b = tf_weather_maps::Lookup( f, "de_aztec_cz" );
	Check( !b.snow, "maps: an exact row does not match a longer name" );
	b = tf_weather_maps::Lookup( f, "cs_city" );
	Check( b.fog && b.storm && !b.rain && !b.snow, "maps: fog and storm bans" );
	b = tf_weather_maps::Lookup( f, "cs_havana" );
	Check( !b.rain && !b.snow && !b.fog && !b.storm && !b.urban, "maps: a map missing from the file has no ban" );
	b = tf_weather_maps::Lookup( f, "" );
	Check( !b.snow, "maps: an empty name matches nothing" );
	b = tf_weather_maps::Lookup( f, nullptr );
	Check( !b.snow, "maps: a null name matches nothing" );
	b = tf_weather_maps::Lookup( f, "de_dus" );
	Check( !b.snow, "maps: a prefix longer than the name does not match" );

	tf_weather_maps::File g;
	Check( !tf_weather_maps::Parse( "", strlen( "" ), g, err ) && err == "empty" && g.rows.empty(), "maps: an empty file is refused" );
	Check( !tf_weather_maps::Parse( "{ not json", strlen( "{ not json" ), g, err ) && !err.empty(), "maps: broken JSON is refused with a reason" );
	Check( !tf_weather_maps::Parse( "[1]", strlen( "[1]" ), g, err ), "maps: a non-object is refused" );
	Check( !tf_weather_maps::Parse( "{\"version\":2,\"maps\":[]}", strlen( "{\"version\":2,\"maps\":[]}" ), g, err ), "maps: a wrong version is refused" );
	Check( !tf_weather_maps::Parse( "{\"maps\":[]}", strlen( "{\"maps\":[]}" ), g, err ), "maps: a missing version is refused" );
	Check( !tf_weather_maps::Parse( "{\"version\":1}", strlen( "{\"version\":1}" ), g, err ), "maps: a missing maps array is refused" );
	Check( !tf_weather_maps::Parse( "{\"version\":1,\"maps\":[{\"ban\":[\"snow\"]}]}", strlen( "{\"version\":1,\"maps\":[{\"ban\":[\"snow\"]}]}" ), g, err ), "maps: a row without match is refused" );
	Check( !tf_weather_maps::Parse( "{\"version\":1,\"maps\":[{\"match\":[3]}]}", strlen( "{\"version\":1,\"maps\":[{\"match\":[3]}]}" ), g, err ), "maps: a non-string match is refused" );
	Check( tf_weather_maps::Parse( "{\"version\":1,\"maps\":[]}", strlen( "{\"version\":1,\"maps\":[]}" ), g, err ) && g.rows.empty(), "maps: an empty list is fine (no bans)" );

	// a map whose file bans every precipitation still gets a time of day and fog; a forced banned kind is re-drawn
	Bans all;
	all.rain = all.snow = all.storm = true;
	bool precipNone = true, fogSeen = false, timeSeen[4] = {};
	for( int s = 1; s <= 2000; s++ )
	{
		const Plan p = PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Random, all );
		precipNone = precipNone && p.precip == Precip::None && !p.storm && Active( p );
		fogSeen = fogSeen || p.fog != Fog::None;
		timeSeen[(int)p.time] = true;
	}
	Check( precipNone && fogSeen && timeSeen[0] && timeSeen[1] && timeSeen[2] && timeSeen[3], "bans: rain and snow banned still gives every time of day and fog" );
	Bans snowBan;
	snowBan.snow = true;
	bool noSnow = true, banned = true;
	for( int s = 1; s <= 2000; s++ )
	{
		noSnow = noSnow && PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Random, snowBan ).precip != Precip::Snow;
		const Plan p = PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Snow, snowBan );
		banned = banned && ( p.corrections & kBanned ) && p.precip != Precip::Snow;
	}
	Check( noSnow, "bans: a random plan never picks a banned snow" );
	Check( banned, "bans: a forced banned snow is re-drawn (Banned)" );
	Bans rainBan;
	rainBan.rain = rainBan.storm = true;
	Check( ( PickSeed( Family::Open, 4, wc::HostTime::Random, wc::HostKind::Rain, rainBan ).corrections & kBanned ) && ( PickSeed( Family::Open, 4, wc::HostTime::Random, wc::HostKind::Storm, rainBan ).corrections & kBanned ),
		"bans: a banned rain also bans a forced storm" );
	Bans stormBan;
	stormBan.storm = true;
	bool noStorm = true;
	for( int s = 1; s <= 2000; s++ )
		noStorm = noStorm && !PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Random, stormBan ).storm;
	Check( noStorm && ( PickSeed( Family::Open, 4, wc::HostTime::Random, wc::HostKind::Storm, stormBan ).corrections & kBanned ), "bans: a banned storm is never picked, forced or random; rain stays possible" );
	Bans fogBan;
	fogBan.fog = true;
	bool noFog = true;
	for( int s = 1; s <= 2000; s++ )
		noFog = noFog && PickSeed( Family::Open, (unsigned short)s, wc::HostTime::Random, wc::HostKind::Random, fogBan ).fog == Fog::None;
	const Plan fb = PickSeed( Family::Open, 4, wc::HostTime::Random, wc::HostKind::Fog, fogBan );
	Check( noFog && ( fb.corrections & kBanned ) && fb.fog == Fog::None, "bans: banned fog is never picked; a forced banned Fog is re-drawn" );
	Check( ( PickSeed( Family::Open, 4, wc::HostTime::Random, wc::HostKind::Rain, rainBan ).why == Why::Forced ), "bans: the plan still says forced" );
	Check( CorrectionsText( kBanned | kNightDenseToLight ) == "banned,night-dense-to-light" && CorrectionsText( 0 ).empty(), "bans: CorrectionsText" );
}

void TestSingleplayer( void )
{
	const Plan p = PickSeed( Family::Sp, 123, wc::HostTime::Night, wc::HostKind::Storm );
	Check( !Active( p ) && p.family == Family::Sp && p.why == Why::Sp && p.time == TimeOfDay::Original && p.precip == Precip::None && p.fog == Fog::None && !p.storm,
		"singleplayer: family Sp gives no plan, whatever the settings" );
	unsigned char b[kWireBytes];
	Encode( p, 0, b );
	Check( !( b[4] & kFlagActive ), "singleplayer: the wire marks the plan inactive" );
	if( !tf_weather_server::Multiplayer() )
		Check( tf_weather_server::CurrentPlan().family == Family::Sp && !tf_weather_server::Active(), "singleplayer: this map has no plan and nothing is sent" );
	else
		Check( tf_weather_server::ModeFamily() != Family::Sp, "multiplayer: this map's game play family is Open or Dark" );
}

void TestWire( void )
{
	bool ok = true;
	for( int t = 0; t < 4; t++ )
		for( int pr = 0; pr < 3; pr++ )
			for( int f = 0; f < 3; f++ )
				for( int fam = 0; fam < 4; fam++ )
					for( int st = 0; st < 2; st++ )
					{
						Plan p;
						p.time = (TimeOfDay)t;
						p.precip = (Precip)pr;
						p.fog = (Fog)f;
						p.family = (Family)fam;
						p.storm = st != 0;
						p.seed = (unsigned short)( 0x1234 + t * 7 + pr );
						p.windX = (signed char)( -100 + t * 10 );
						p.windY = (signed char)( 100 - f * 30 );
						unsigned char b[kWireBytes], flags = 99;
						Encode( p, kFlagSkyDarkened, b );
						Plan q;
						ok = ok && Decode( b, kWireBytes, q, flags ) && q.time == p.time && q.precip == p.precip && q.fog == p.fog && q.storm == p.storm && q.seed == p.seed
							&& q.windX == p.windX && q.windY == p.windY && q.family == p.family
							&& ( flags & kFlagSkyDarkened ) && ( ( flags & kFlagStorm ) != 0 ) == p.storm && ( ( flags & kFlagActive ) != 0 ) == Active( p );
					}
	Check( ok, "wire: Encode / Decode round-trips every time, precipitation, fog, family and storm value" );
	Check( kWireBytes == 10, "wire: 10 bytes" );
	Plan p = PickSeed( Family::Open, 4242 ), q;
	unsigned char b[kWireBytes], flags;
	Encode( p, 0, b );
	Check( Decode( b, kWireBytes, q, flags ) && q.seed == 4242 && !( flags & kFlagSkyDarkened ), "wire: a picked plan round-trips, the sky flag is clear" );
	Check( !Decode( b, kWireBytes - 1, q, flags ) && !Decode( b, kWireBytes + 1, q, flags ) && !Decode( nullptr, kWireBytes, q, flags ), "wire: a wrong length or null is refused" );
	unsigned char bad[kWireBytes];
	memcpy( bad, b, sizeof( bad ));
	bad[0] = 0;
	Check( !Decode( bad, kWireBytes, q, flags ), "wire: version 0 is refused" );
	memcpy( bad, b, sizeof( bad ));
	bad[0] = 2;
	Check( !Decode( bad, kWireBytes, q, flags ), "wire: another version is refused" );
	bool rejects = true;
	for( int i = 1; i <= 3; i++ )
	{
		memcpy( bad, b, sizeof( bad ));
		bad[i] = 9;
		rejects = rejects && !Decode( bad, kWireBytes, q, flags );
	}
	memcpy( bad, b, sizeof( bad ));
	bad[9] = 4;
	rejects = rejects && !Decode( bad, kWireBytes, q, flags );
	memcpy( bad, b, sizeof( bad ));
	bad[4] = 0x80;
	rejects = rejects && !Decode( bad, kWireBytes, q, flags );
	Check( rejects, "wire: an out-of-range time, precipitation, fog, family or flag is refused" );
}

void TestShippedFile( void )
{
	int length = 0;
	char *data = (char *)LOAD_FILE( (char *)"data/weather/maps.json", &length );
	Check( data && length > 0, "shipped: data/weather/maps.json is installed" );
	if( !data )
		return;
	tf_weather_maps::File f;
	std::string err;
	const bool ok = tf_weather_maps::Parse( data, (size_t)length, f, err );
	FREE_FILE( data );
	Check( ok, "shipped: the file parses" );
	if( !ok )
	{
		ALERT( at_console, "TFWEATHERTEST error %s\n", err.c_str() );
		return;
	}
	Check( tf_weather_maps::Lookup( f, "de_dust2" ).snow && tf_weather_maps::Lookup( f, "de_dust2_cz" ).snow && tf_weather_maps::Lookup( f, "de_dust" ).snow
		&& tf_weather_maps::Lookup( f, "de_dust_cz" ).snow, "shipped: snow is banned on every de_dust* map" );
	Check( !tf_weather_maps::Lookup( f, "de_inferno" ).snow && !tf_weather_maps::Lookup( f, "de_inferno" ).rain, "shipped: de_inferno has no ban" );
	Check( tf_weather_maps::Lookup( f, "cs_assault" ).urban && !tf_weather_maps::Lookup( f, "de_dust2" ).urban, "shipped: urban maps are marked" );
}

// ---- P15ck.3: the sky slots

Plan SkyPlan( TimeOfDay t, Precip pr, Fog f, bool storm )
{
	Plan p;
	p.family = Family::Open;
	p.why = Why::Forced;
	p.time = t;
	p.precip = pr;
	p.fog = f;
	p.storm = storm;
	return p;
}

std::string Names( const std::vector<int> &v )
{
	std::string out;
	for( size_t i = 0; i < v.size(); i++ )
		out += std::string( i ? "," : "" ) + ( tf_weather_skies::SlotAt( v[i] ).name + 3 );
	return out;
}

void TestSkyPools( void )
{
	namespace sk = tf_weather_skies;
	Check( sk::SlotCount() == 14 && sk::FindSlot( "tf_dusk4" ) == 5 && sk::FindSlot( "TF_Snow3" ) == 13 && sk::FindSlot( "tf_desert" ) == -1 && sk::FindSlot( nullptr ) == -1, "skies: 14 slots, FindSlot ignores letter case and refuses unknown names" );
	bool sizes = true;
	for( int i = 0; i < sk::SlotCount(); i++ )
		sizes = sizes && ( sk::SlotAt( i ).faceSize == 256 || sk::SlotAt( i ).faceSize == 1024 ) && !strncmp( sk::SlotAt( i ).name, "tf_", 3 );
	Check( sizes && sk::SlotAt( sk::FindSlot( "tf_dusk4" )).faceSize == 1024 && sk::SlotAt( sk::FindSlot( "tf_overcast1" )).faceSize == 1024 && sk::SlotAt( sk::FindSlot( "tf_snow3" )).faceSize == 1024
		&& sk::SlotAt( sk::FindSlot( "tf_night3" )).urbanOnly && sk::SlotAt( sk::FindSlot( "tf_storm1" )).darkenByTime && sk::SlotAt( sk::FindSlot( "tf_overcast1" )).darkenByTime
		&& !sk::SlotAt( sk::FindSlot( "tf_night1" )).darkenByTime, "skies: face sizes, the 1024 px slots, urban-only night3, darkened storm1 and overcast1" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Original, Precip::None, Fog::None, false ), false )).empty(), "skies: clear Original keeps the map's own sky (empty pool)" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Dawn, Precip::None, Fog::None, false ), false )) == "dawn1,dawn2", "skies: clear Dawn -> dawn1, dawn2" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Dusk, Precip::None, Fog::Light, false ), false )) == "storm1,overcast1", "skies: fog at Dusk -> storm1, overcast1" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Dusk, Precip::None, Fog::None, false ), false )) == "dusk1,dusk2,dusk3,dusk4", "skies: clear Dusk -> dusk1 to dusk4" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Night, Precip::None, Fog::None, false ), false )) == "night1,night2", "skies: clear Night -> night1, night2 (night3 is urban only)" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Night, Precip::None, Fog::None, false ), true )) == "night1,night2,night3", "skies: clear Night on an urban map adds night3" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Dusk, Precip::None, Fog::None, false ), true )) == "dusk1,dusk2,dusk3,dusk4", "skies: urban changes no other pool" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Original, Precip::Rain, Fog::None, false ), false )) == "overcast1" && Names( sk::PoolFor( SkyPlan( TimeOfDay::Dawn, Precip::Rain, Fog::Dense, false ), false )) == "overcast1", "skies: rain or fog at Original or Dawn -> overcast1" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Dusk, Precip::Rain, Fog::None, false ), false )) == "storm1,overcast1" && Names( sk::PoolFor( SkyPlan( TimeOfDay::Night, Precip::Rain, Fog::None, false ), false )) == "storm1,overcast1", "skies: rain at Dusk or Night -> storm1, overcast1" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Night, Precip::Rain, Fog::None, true ), true )) == "storm1" && Names( sk::PoolFor( SkyPlan( TimeOfDay::Original, Precip::Rain, Fog::None, true ), false )) == "storm1", "skies: a thunderstorm always -> storm1 (urban or not)" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Dawn, Precip::Snow, Fog::None, false ), false )) == "snow2" && Names( sk::PoolFor( SkyPlan( TimeOfDay::Dusk, Precip::Snow, Fog::None, false ), false )) == "snow1,snow3"
		&& Names( sk::PoolFor( SkyPlan( TimeOfDay::Night, Precip::Snow, Fog::Light, false ), false )) == "snow1", "skies: snow Dawn -> snow2, Dusk -> snow1, snow3, Night -> snow1 (snow with fog is still snow)" );
	Check( Names( sk::PoolFor( SkyPlan( TimeOfDay::Original, Precip::Snow, Fog::None, false ), false )) == "snow2", "skies: the never-picked Snow + Original is safe (snow2)" );
	Plan off;
	Check( sk::PoolFor( off, true ).empty() && sk::PoolFor( PickSeed( Family::Sp, 5 ), true ).empty(), "skies: an inactive plan (Off, single-player) has no pool" );
	// every plan the rules can make has a pool of valid slots, and an urban-only slot never leaks into a non-urban pool
	bool valid = true;
	for( int sd = 1; sd <= 2000; sd++ )
		for( int fam = 0; fam < 2; fam++ )
		{
			const Plan p = PickSeed( fam ? Family::Dark : Family::Open, (unsigned short)sd );
			const std::vector<int> pool = sk::PoolFor( p, false );
			for( size_t i = 0; i < pool.size(); i++ )
				valid = valid && pool[i] >= 0 && pool[i] < sk::SlotCount() && !sk::SlotAt( pool[i] ).urbanOnly;
			valid = valid && ( pool.empty() == ( p.time == TimeOfDay::Original && p.precip == Precip::None && p.fog == Fog::None && !p.storm ));
		}
	Check( valid, "skies: 4000 random plans: valid slots, no urban-only sky off urban maps, empty pool only for clear Original" );
	Check( sk::SkyBrightness( TimeOfDay::Night, false ) == 1.0f && sk::SkyBrightness( TimeOfDay::Original, true ) == 1.0f && sk::SkyBrightness( TimeOfDay::Dawn, true ) == 0.85f
		&& sk::SkyBrightness( TimeOfDay::Dusk, true ) == 0.60f && sk::SkyBrightness( TimeOfDay::Night, true ) == 0.32f, "skies: brightness 1.00 / 0.85 / 0.60 / 0.32 by time when darkened, 1.0 when not" );
}

void TestSkyPick( void )
{
	namespace sk = tf_weather_skies;
	bool all[32], none[32], some[32];
	for( int i = 0; i < 32; i++ ) { all[i] = true; none[i] = false; some[i] = false; }
	const std::vector<int> dusk = sk::PoolFor( SkyPlan( TimeOfDay::Dusk, Precip::None, Fog::None, false ), false );	// 2,3,4,5
	some[2] = some[4] = true;
	std::vector<int> miss;
	bool fb = true;
	Check( sk::Pick( dusk, all, 0, &miss, &fb ) == 2 && sk::Pick( dusk, all, 1, &miss, &fb ) == 3 && sk::Pick( dusk, all, 5, &miss, &fb ) == 3 && miss.empty() && !fb, "pick: seed modulo the installed members, catalogue order" );
	Check( sk::Pick( dusk, some, 0, &miss, &fb ) == 2 && sk::Pick( dusk, some, 1, &miss, &fb ) == 4 && miss.size() == 2 && miss[0] == 3 && miss[1] == 5 && !fb, "pick: a missing member is never picked and is reported" );
	bool never = true;
	for( int sd = 0; sd < 500; sd++ )
	{
		const int c = sk::Pick( dusk, some, (unsigned short)sd, nullptr );
		never = never && ( c == 2 || c == 4 );
	}
	Check( never, "pick: 500 seeds never give a slot that is not installed" );
	Check( sk::Pick( dusk, none, 7, &miss, &fb ) == -1 && fb && miss.size() == 4, "pick: nothing installed -> the map's own sky (-1), fallback set, every candidate reported missing" );
	Check( sk::Pick( std::vector<int>(), all, 7, &miss, &fb ) == -1 && !fb && miss.empty(), "pick: an empty pool -> the map's own sky, not a fallback" );
	Check( sk::Pick( dusk, nullptr, 7, nullptr ) == -1, "pick: no installed list -> the map's own sky" );
	std::vector<int> odd;
	odd.push_back( -1 );
	odd.push_back( 99 );
	odd.push_back( 3 );
	Check( sk::Pick( odd, all, 0, &miss ) == 3 && miss.empty(), "pick: out-of-range candidates are ignored" );
}

void TestSkyInstalled( void )
{
	namespace sk = tf_weather_skies;
	int installed = 0;
	bool faces = true;
	for( int i = 0; i < sk::SlotCount(); i++ )
	{
		if( !tf_weather_server::SkyInstalled( i ))
		{
			ALERT( at_console, "TFWEATHERTEST info sky slot %s is not installed\n", sk::SlotAt( i ).name );
			continue;
		}
		installed++;
		bool slotOk = true;
		for( int side = 0; side < sk::kSideCount; side++ )
		{
			char path[128];
			sprintf( path, "gfx/env/%s%s.tga", sk::SlotAt( i ).name, sk::SideName( side ));
			int length = 0;
			unsigned char *d = (unsigned char *)LOAD_FILE( path, &length );
			const int size = sk::SlotAt( i ).faceSize;
			const bool ok = d && length >= 18 + size * size * 3 && d[2] == 2 && d[16] == 24 && ( d[12] | d[13] << 8 ) == size && ( d[14] | d[15] << 8 ) == size;
			if( d )
				FREE_FILE( d );
			slotOk = slotOk && ok;
		}
		ALERT( at_console, "TFWEATHERTEST info sky slot %s: six faces %dx%d 24-bit %s\n", sk::SlotAt( i ).name, sk::SlotAt( i ).faceSize, sk::SlotAt( i ).faceSize, slotOk ? "valid" : "INVALID" );
		faces = faces && slotOk;
	}
	Check( faces, "installed: every installed sky slot has six faces of a valid size (24-bit uncompressed TGA)" );
	ALERT( at_console, "TFWEATHERTEST info %d of %d sky slots installed\n", installed, sk::SlotCount() );
	// the sky the running plan chose is an installed slot or the map's own
	const std::string &name = tf_weather_server::SkyName();
	const int idx = sk::FindSlot( name.c_str() );
	const char *cur = CVAR_GET_STRING( "sv_skyname" );
	if( tf_weather_server::Active() )
		Check( name.empty() || ( idx >= 0 && tf_weather_server::SkyInstalled( idx ) && cur && !strcmp( cur, name.c_str() )), "installed: the running plan's sky is an installed slot or the map's own" );
	else
		Check( name.empty() && !tf_weather_server::SkyDarkened(), "installed: no plan, no sky change (single-player and Off keep the map's own sky)" );
}

// P15ck.6: the pure fog rules (pack / unpack, the colour bug, distances, colours)
void TestFogRules( void )
{
	namespace wf = tf_weather_fog;
	const int cases[4][4] = { { 255, 0, 0, 36 }, { 0, 255, 0, 1 }, { 0, 0, 255, 255 }, { 128, 128, 132, 16 } };
	bool roundTrip = true;
	for( int i = 0; i < 4; i++ )
	{
		int r, g, b, d;
		wf::Unpack( wf::Pack( cases[i][0], cases[i][1], cases[i][2], cases[i][3] ), r, g, b, d );
		roundTrip = roundTrip && r == cases[i][0] && g == cases[i][1] && b == cases[i][2] && d == cases[i][3];
	}
	Check( roundTrip, "fog: Pack / Unpack round-trip (255,0,0,36) (0,255,0,1) (0,0,255,255) (128,128,132,16)" );
	{
		int r, g, b, d;
		const unsigned p = wf::Pack( 255, 0, 0, 36 );
		const unsigned oldBuggy = p & 0xFF000000u >> 24;	// the renderer's old expression: the shift binds first, so it read the density byte
		wf::Unpack( p, r, g, b, d );
		Check( oldBuggy == 36u && r == 255 && g == 0 && b == 0 && d == 36, "fog: the old unpack read the density byte as red (36); the fixed unpack reads red 255" );
	}
	Check( fabs( wf::Density( 36 ) - 0.0018 ) < 1e-6 && fabs( wf::Density( 16 ) - 0.0008 ) < 1e-6 && wf::Density( 0 ) == 0.0f, "fog: density is byte x 0.00005 (Dense 0.0018, Light 0.0008, none 0)" );
	Check( fabs( wf::VisibleShare( wf::kDenseByte, 555.0f ) - 0.5 ) < 0.01 && fabs( wf::VisibleShare( wf::kLightByte, 1250.0f ) - 0.5 ) < 0.01 && wf::VisibleShare( 0, 5000.0f ) == 1.0f && wf::VisibleShare( 36, 0.0f ) == 1.0f,
		"fog: Dense is half visible at about 555 u, Light at about 1250 u, no fog is always 1" );
	auto within = []( float got, float want ) { return fabsf( got - want ) <= want * 0.01f; };
	Check( within( wf::CullDistance( wf::kLightByte ), 7050.0f ) && within( wf::CullDistance( wf::kDenseByte ), 3135.0f ), "fog: the cull distance (98 % opaque) is about 7050 u for Light and 3135 u for Dense" );
	Check( within( wf::BotSightDistance( wf::kLightByte ), 4150.0f ) && within( wf::BotSightDistance( wf::kDenseByte ), 1845.0f ), "fog: the bot sight cap (90 % opaque) is about 4150 u for Light and 1845 u for Dense" );
	Check( wf::BotSightDistance( wf::kLightByte ) < wf::CullDistance( wf::kLightByte ) && wf::BotSightDistance( wf::kDenseByte ) < wf::CullDistance( wf::kDenseByte ), "fog: a bot's sight cap is nearer than the cull distance" );
	Check( std::isinf( wf::CullDistance( 0 )) && std::isinf( wf::BotSightDistance( 0 )) && !wf::CullsAt( 0, 1e9f ) && !wf::BotSightBlocked( 0, 1e9f ), "fog: no fog never culls and never caps the sight" );
	const float cd = wf::CullDistance( wf::kDenseByte ), bd = wf::BotSightDistance( wf::kDenseByte );
	Check( !wf::CullsAt( wf::kDenseByte, cd - 5.0f ) && wf::CullsAt( wf::kDenseByte, cd + 5.0f ) && !wf::BotSightBlocked( wf::kDenseByte, bd - 5.0f ) && wf::BotSightBlocked( wf::kDenseByte, bd + 5.0f ), "fog: the cull and the bot cap switch at their distance (just under / over)" );
	// the bot runtime example of the design: 1500 u is seen, 2500 u is not (Dense)
	Check( !wf::BotSightBlocked( wf::kDenseByte, 1500.0f ) && wf::BotSightBlocked( wf::kDenseByte, 2500.0f ) && !wf::CullsAt( wf::kDenseByte, 2500.0f ), "fog: in Dense fog a bot sees 1500 u but not 2500 u, and a human is still sent a player at 2500 u" );
	const wf::Colour day = wf::ColourFor( TimeOfDay::Original ), dawn = wf::ColourFor( TimeOfDay::Dawn ), dusk = wf::ColourFor( TimeOfDay::Dusk ), night = wf::ColourFor( TimeOfDay::Night );
	Check( day.r == 128 && day.g == 128 && day.b == 132 && dawn.r == 140 && dusk.r == 132 && dusk.g == 112 && dusk.b == 98 && night.r == 40 && night.g == 46 && night.b == 60, "fog: the colours are day grey, dawn, dusk grey-orange and night dark blue-grey" );
	Check( dusk.r > dusk.b && night.b > night.r && night.r + night.g + night.b < dusk.r + dusk.g + dusk.b && night.r < day.r, "fog: dusk is warm, night is blue and darker than dusk and day" );
	Check( wf::WeatherFog( Fog::None, TimeOfDay::Night ) == 0u && wf::DensityByteFor( Fog::None ) == 0 && wf::DensityByteFor( Fog::Light ) == 16 && wf::DensityByteFor( Fog::Dense ) == 36, "fog: no fog packs to 0, Light is byte 16 and Dense byte 36" );
	{
		int r, g, b, d;
		wf::Unpack( wf::WeatherFog( Fog::Dense, TimeOfDay::Dusk ), r, g, b, d );
		Check( r == 132 && g == 112 && b == 98 && d == 36, "fog: Dense at dusk packs the dusk colour and byte 36" );
	}
}

// P15ck.6: the server side (PackedFog, the cull decision, bots exempt) on a temporary plan; the running plan is restored at the end
void TestFogServer( void )
{
	namespace wf = tf_weather_fog;
	if( !tf_weather_server::Active())
	{
		Check( tf_weather_server::WeatherFogByte() == 0 && tf_weather_server::PackedFog( 0x11223344 ) == 0x11223344, "fog server: with no active plan (single-player, Off) the map's own fog passes through and nothing is culled" );
		return;
	}
	static edict_t human, bot, farEnt, other, item;
	memset( &human, 0, sizeof( human ));
	human.v.flags = FL_CLIENT;
	bot = human;
	bot.v.flags = FL_CLIENT | FL_FAKECLIENT;
	farEnt = human;
	other = human;
	other.v.flags = FL_MONSTER;
	item = human;
	item.v.flags = 0;
	const Plan saved = tf_weather_server::CurrentPlan();
	Plan p = saved;
	p.fog = Fog::None;
	tf_weather_server::DevApply( p );
	Check( tf_weather_server::WeatherFogByte() == 0 && tf_weather_server::PackedFog( 0x11223344 ) == 0x11223344, "fog server: a plan with no fog passes the map's own fog through" );
	const Vector view( 0, 0, 0 );
	float dist, cull;
	farEnt.v.origin = Vector( 9000, 0, 0 );
	Check( !tf_weather_server::FogCullsAt( &human, view, &farEnt, 1, 0, true, dist, cull ), "fog server: no weather fog, no cull (even at 9000 u)" );
	p.fog = Fog::Dense;
	p.time = TimeOfDay::Dusk;
	tf_weather_server::DevApply( p );
	Check( tf_weather_server::WeatherFogByte() == wf::kDenseByte && (unsigned)tf_weather_server::PackedFog( 0x11223344 ) == wf::WeatherFog( Fog::Dense, TimeOfDay::Dusk ), "fog server: a Dense plan sends the Dense dusk fog instead of the map's" );
	farEnt.v.origin = Vector( 4000, 0, 0 );
	Check( tf_weather_server::FogCullsAt( &human, view, &farEnt, 1, 0, true, dist, cull ) && fabsf( dist - 4000.0f ) < 1.0f && fabsf( cull - 3135.0f ) < 32.0f, "fog server: Dense: a human is not sent a player at 4000 u (cull distance about 3135 u)" );
	farEnt.v.origin = Vector( 3000, 0, 0 );
	Check( !tf_weather_server::FogCullsAt( &human, view, &farEnt, 1, 0, true, dist, cull ), "fog server: Dense: a player at 3000 u is still sent" );
	farEnt.v.origin = Vector( 4000, 0, 0 );
	Check( !tf_weather_server::FogCullsAt( &bot, view, &farEnt, 1, 0, true, dist, cull ), "fog server: a bot (fake client) is exempt from the cull" );
	Check( !tf_weather_server::FogCullsAt( &human, view, &human, 1, 0, true, dist, cull ), "fog server: the viewer himself is never culled" );
	other.v.origin = Vector( 4000, 0, 0 );
	item.v.origin = Vector( 4000, 0, 0 );
	Check( tf_weather_server::FogCullsAt( &human, view, &other, 0, 0, true, dist, cull ) && !tf_weather_server::FogCullsAt( &human, view, &item, 0, 0, true, dist, cull ), "fog server: an NPC (monster) is culled, an item keeps P13q only" );
	Check( !tf_weather_server::FogCullsAt( &human, view, &farEnt, 1, TF_HOSTFLAG_MERGE_VISIBILITY, true, dist, cull ) && !tf_weather_server::FogCullsAt( &human, view, &farEnt, 1, 0, false, dist, cull ), "fog server: the portal pass and a packet without a PVS set are not culled" );
	p.fog = Fog::Light;
	tf_weather_server::DevApply( p );
	farEnt.v.origin = Vector( 5000, 0, 0 );
	const bool lightNear = tf_weather_server::FogCullsAt( &human, view, &farEnt, 1, 0, true, dist, cull );
	farEnt.v.origin = Vector( 8000, 0, 0 );
	const bool lightFar = tf_weather_server::FogCullsAt( &human, view, &farEnt, 1, 0, true, dist, cull );
	Check( !lightNear && lightFar && tf_weather_server::WeatherFogByte() == wf::kLightByte, "fog server: Light: 5000 u is sent, 8000 u is not (cull distance about 7050 u)" );
	tf_weather_server::DevApply( saved );
}

void Cmd_TestWeather_f( void )
{
	g_passed = g_failed = 0;
	TestChances();
	TestDark();
	TestFairness();
	TestHostChoices();
	TestVoted();
	TestMapsFile();
	TestSingleplayer();
	TestWire();
	TestShippedFile();
	TestSkyPools();
	TestSkyPick();
	TestSkyInstalled();
	TestFogRules();
	TestFogServer();
	ALERT( at_console, "tf_test_weather: %d passed, %d failed\n", g_passed, g_failed );
}

bool RefuseInSingleplayer( const char *cmd )
{
	if( tf_weather_server::Multiplayer() )
		return false;
	ALERT( at_console, "TFWEATHER refuse cmd=%s why=singleplayer\n", cmd );
	return true;
}

void Cmd_DevWeather_f( void )
{
	if( RefuseInSingleplayer( "tf_dev_weather" ))
		return;
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_dev_weather <random|original|dawn|dusk|night> <random|clear|rain|snow|fog|storm> [none|light|dense]\n" );
		return;
	}
	wc::HostTime t;
	wc::HostKind k;
	if( !wc::FromSetting( CMD_ARGV( 1 ), t ) || !wc::FromSetting( CMD_ARGV( 2 ), k ) || k == wc::HostKind::Off )
	{
		ALERT( at_console, "TFWEATHER refuse cmd=tf_dev_weather why=unknown\n" );
		return;
	}
	PickInput in;
	in.family = tf_weather_server::ModeFamily();
	in.seed = (unsigned short)RANDOM_LONG( 1, 0xFFFF );
	in.time = t;
	in.kind = k;
	in.bans = tf_weather_server::MapBans();
	Plan p = Pick( in );
	if( CMD_ARGC() > 3 )
	{
		const char *f = CMD_ARGV( 3 );
		if( !strcmp( f, "none" )) p.fog = Fog::None;
		else if( !strcmp( f, "light" )) p.fog = Fog::Light;
		else if( !strcmp( f, "dense" )) p.fog = Fog::Dense;
		if( p.time == TimeOfDay::Night && p.fog == Fog::Dense ) { p.fog = Fog::Light; p.corrections |= kNightDenseToLight; }
	}
	tf_weather_server::DevApply( p );
}

void Cmd_DevWeatherSeed_f( void )
{
	if( RefuseInSingleplayer( "tf_dev_weather_seed" ))
		return;
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_dev_weather_seed <1-65535|now>\n" );
		return;
	}
	if( !strcmp( CMD_ARGV( 1 ), "now" ))
	{
		PickInput in;
		in.family = tf_weather_server::ModeFamily();
		in.seed = tf_weather_server::DevSeed() ? tf_weather_server::DevSeed() : (unsigned short)RANDOM_LONG( 1, 0xFFFF );
		in.bans = tf_weather_server::MapBans();
		tf_weather_server::DevApply( Pick( in ));
		return;
	}
	const int n = atoi( CMD_ARGV( 1 ));
	if( n < 1 || n > 0xFFFF )
	{
		ALERT( at_console, "TFWEATHER refuse cmd=tf_dev_weather_seed why=range\n" );
		return;
	}
	tf_weather_server::SetDevSeed( (unsigned short)n );
	ALERT( at_console, "TFWEATHER seed next=%d\n", n );
}

void Cmd_DevWeatherSky_f( void )
{
	if( RefuseInSingleplayer( "tf_dev_weather_sky" ))
		return;
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_dev_weather_sky <tf_slot|slot|map>   (shows one sky slot or the map's own sky; the plan is kept)\n" );
		return;
	}
	const char *w = CMD_ARGV( 1 );
	int slot = -1;
	if( strcmp( w, "map" ))
	{
		slot = tf_weather_skies::FindSlot( w );
		if( slot < 0 )
		{
			std::string full = std::string( "tf_" ) + w;
			slot = tf_weather_skies::FindSlot( full.c_str() );
		}
		if( slot < 0 )
		{
			ALERT( at_console, "TFWEATHER refuse cmd=tf_dev_weather_sky why=unknown\n" );
			return;
		}
	}
	if( !tf_weather_server::DevForceSky( slot ))
		ALERT( at_console, "TFWEATHER sky-missing=%s\n", tf_weather_skies::SlotAt( slot ).name );
}

// tf_dev_thunder [seed]: one lightning strike now (a random seed without an argument); refused in single-player and without an active storm plan
void Cmd_DevThunder_f( void )
{
	if( RefuseInSingleplayer( "tf_dev_thunder" ))
		return;
	const int n = CMD_ARGC() >= 2 ? atoi( CMD_ARGV( 1 )) : 0;
	if( n < 0 || n > 0xFFFF )
	{
		ALERT( at_console, "TFWEATHER refuse cmd=tf_dev_thunder why=range\n" );
		return;
	}
	if( !tf_weather_server::DevThunder( (unsigned short)n ))
		ALERT( at_console, "TFWEATHER refuse cmd=tf_dev_thunder why=nostorm\n" );
}

void Cmd_DevWeatherInfo_f( void )
{
	if( RefuseInSingleplayer( "tf_dev_weather_info" ))
		return;
	const Plan &p = tf_weather_server::CurrentPlan();
	const Bans &b = tf_weather_server::MapBans();
	ALERT( at_console, "TFWEATHERINFO family=%s modefamily=%s time=%s precip=%s fog=%s storm=%d seed=%d wind=%d,%d why=%s active=%d mapsky=%s sky=%s mapfog=%d bans=rain:%d,snow:%d,fog:%d,storm:%d urban=%d\n",
		FamilyName( p.family ), FamilyName( tf_weather_server::ModeFamily() ), TimeName( p.time ), PrecipName( p.precip ), FogName( p.fog ), p.storm ? 1 : 0, (int)p.seed,
		(int)p.windX, (int)p.windY, WhyName( p.why ), tf_weather_server::Active() ? 1 : 0, tf_weather_server::MapSky().c_str(), tf_weather_server::SkyName().empty() ? "map" : tf_weather_server::SkyName().c_str(), tf_weather_server::MapFog(),
		b.rain ? 1 : 0, b.snow ? 1 : 0, b.fog ? 1 : 0, b.storm ? 1 : 0, b.urban ? 1 : 0 );
}
}

namespace tf_weather_server
{
static cvar_t tf_dev_fogcull = { "tf_dev_fogcull", "0", 0 };	// P15ck.6: 1 logs TFFOGCULL (one line per host / entity pair per second)
bool FogCullLogOn( void ) { return tf_dev_fogcull.value != 0.0f; }

void RegisterDevCommands( void )
{
	CVAR_REGISTER( &tf_dev_fogcull );
	g_engfuncs.pfnAddServerCommand( "tf_test_weather", Cmd_TestWeather_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_weather", Cmd_DevWeather_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_weather_seed", Cmd_DevWeatherSeed_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_weather_info", Cmd_DevWeatherInfo_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_weather_sky", Cmd_DevWeatherSky_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_thunder", Cmd_DevThunder_f );	// P15ck.7
	g_engfuncs.pfnAddServerCommand( "tf_dev_thunder_seed", Cmd_DevThunder_f );
}
}
#endif // TF_DEV_TESTS
