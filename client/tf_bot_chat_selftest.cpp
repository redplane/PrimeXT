/*
tf_bot_chat_selftest.cpp - tf_bot_chat_selftest console command (Tactical Force P15co.5)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line "TFBOTCHATTEST ... passed=<n> failed=<n>".
Exercises the pure bot chat rules (game_shared/bot/tf_bot_chat.h): the host setting, the events by side, the lucky kill, the rationing gate and the roll, the data file parser,
the placeholders and the line picking, the typing delay. The Create Server row is checked in tf_create_server_selftest.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "bot/tf_bot_chat.h"
#include <string.h>
#include <stdio.h>
#include <string>
#include <vector>

namespace {

using namespace tf_bot_chat;

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Parse( const std::string &text, ChatFile &f, std::string &err ) { return ParseFile( text.c_str(), text.size(), f, err ); }

void TestBotChatSetting()
{
	bool known = false;
	Check( ParseSetting( "on", &known ) == Setting::On && known, "setting: on" );
	Check( ParseSetting( " ON ", &known ) == Setting::On && known, "setting: ' ON ' (blanks and case ignored)" );
	Check( ParseSetting( "plans", &known ) == Setting::PlansOnly && known, "setting: plans" );
	Check( ParseSetting( "Plans", &known ) == Setting::PlansOnly && known, "setting: Plans" );
	Check( ParseSetting( "off", &known ) == Setting::Off && known, "setting: off" );
	Check( ParseSetting( "\"off\"", &known ) == Setting::Off && known, "setting: quoted off" );
	Check( ParseSetting( "", &known ) == Setting::On && !known, "setting: empty -> on, unknown" );
	Check( ParseSetting( nullptr, &known ) == Setting::On && !known, "setting: null -> on, unknown" );
	Check( ParseSetting( "banana", &known ) == Setting::On && !known, "setting: unknown word -> on" );
	Check( ParseSetting( "banana" ) == Setting::On, "setting: unknown word, no flag pointer" );
	Check( AllowsReactions( Setting::On ) && !AllowsReactions( Setting::PlansOnly ) && !AllowsReactions( Setting::Off ), "setting: reactions only when on" );
	Check( AllowsPlans( Setting::On ) && AllowsPlans( Setting::PlansOnly ) && !AllowsPlans( Setting::Off ), "setting: plans when on or plans" );
	Check( !strcmp( SettingWord( Setting::On ), "on" ) && !strcmp( SettingWord( Setting::PlansOnly ), "plans" ) && !strcmp( SettingWord( Setting::Off ), "off" ), "setting: words" );
	Check( SettingAllows( Setting::On, Event::Kill ) && !SettingAllows( Setting::PlansOnly, Event::Kill ) && !SettingAllows( Setting::Off, Event::Kill ), "setting: a reaction needs on" );
	Check( SettingAllows( Setting::On, Event::PlanFlank ) && SettingAllows( Setting::PlansOnly, Event::PlanFlank ) && !SettingAllows( Setting::Off, Event::PlanFlank ), "setting: a plan line needs on or plans" );
	Check( !SettingAllows( Setting::On, Event::Count ), "setting: Count is never allowed" );
}

void TestEventNames()
{
	bool all = true;
	for( int i = 0; i < (int)Event::Count; i++ )
	{
		Event back;
		if( !EventName( (Event)i )[0] || !EventFromName( EventName( (Event)i ), back ) || back != (Event)i ) all = false;
	}
	Check( all, "event names: every event round trips through its JSON name" );
	Event e;
	Check( !EventFromName( "nope", e ) && !EventFromName( nullptr, e ), "event names: unknown and null refused" );
	Check( !strcmp( EventName( Event::LuckyKill ), "lucky-kill" ) && !strcmp( EventName( Event::WeatherStorm ), "weather-storm" ), "event names: spelled as the file groups" );
	Check( !EventName( Event::Count )[0], "event names: Count has none" );
	Check( !IsPlan( Event::ZombieTaunt ) && IsPlan( Event::PlanFlank ) && IsPlan( Event::PlanHighGround ), "event names: plans" );
}

void TestEventsByTeam()
{
	Check( ForSide( Event::Kill, true ) == Event::ZombieTaunt, "side: zombie kill -> taunt" );
	Check( ForSide( Event::LuckyKill, true ) == Event::ZombieTaunt, "side: zombie lucky kill -> taunt" );
	Check( ForSide( Event::Waiting, true ) == Event::ZombieTaunt, "side: zombie waiting -> taunt" );
	Check( ForSide( Event::ZombieTaunt, true ) == Event::ZombieTaunt, "side: zombie taunt stays" );
	Check( ForSide( Event::Killed, true ) == Event::Count, "side: zombie killed -> nothing" );
	Check( ForSide( Event::RoundWon, true ) == Event::Count && ForSide( Event::RoundLost, true ) == Event::Count, "side: zombie round result -> nothing" );
	Check( ForSide( Event::Greeting, true ) == Event::Count && ForSide( Event::MatchEnd, true ) == Event::Count, "side: zombie greeting and gg -> nothing" );
	Check( ForSide( Event::WeatherRain, true ) == Event::Count && ForSide( Event::WeatherNight, true ) == Event::Count, "side: zombie weather -> nothing" );
	Check( ForSide( Event::PlanFlank, true ) == Event::Count && ForSide( Event::PlanPlanting, true ) == Event::Count, "side: zombie plan lines -> nothing" );
	bool keeps = true;
	for( int i = 0; i < (int)Event::ZombieTaunt; i++ )
		if( ForSide( (Event)i, false ) != (Event)i ) keeps = false;
	Check( keeps, "side: a human-side bot keeps every reaction (also Free For All)" );
	Check( ForSide( Event::ZombieTaunt, false ) == Event::Count, "side: a human never says a zombie taunt" );
	Check( ForSide( Event::PlanFlank, false ) == Event::PlanFlank, "side: a human-side bot keeps plan lines" );
	Check( ForSide( Event::Count, false ) == Event::Count && ForSide( Event::Count, true ) == Event::Count, "side: Count stays Count" );
}

void TestLuckyKill()
{
	Check( KillEvent( 20, false ) == Event::LuckyKill, "lucky: health 20" );
	Check( KillEvent( 21, false ) == Event::Kill, "lucky: health 21 is a plain kill" );
	Check( KillEvent( 100, true ) == Event::LuckyKill, "lucky: flashed" );
	Check( KillEvent( 1, true ) == Event::LuckyKill && KillEvent( 0, false ) == Event::LuckyKill, "lucky: 1 flashed, 0 health" );
}

void TestReactionGate()
{
	Check( !SpawnQuietOver( 104.99f, 100.0f ), "gate: 4.99 s after the spawn is quiet" );
	Check( SpawnQuietOver( 105.0f, 100.0f ), "gate: 5.0 s after the spawn is over" );
	Check( SpawnQuietOver( 5.0f, -1000.0f ), "gate: a bot that never spawned is not quiet" );
	ReactionGate g;
	Check( g.Reserve( 10.0f ), "gate: first place" );
	Check( g.Reserve( 20.0f ), "gate: second place" );
	Check( !g.Reserve( 30.0f ), "gate: third inside 60 s refused" );
	Check( !g.Reserve( 69.9f ), "gate: still refused 59.9 s after the first" );
	Check( g.InWindow( 69.9f ) == 2, "gate: two in the window" );
	Check( g.Reserve( 70.0f ), "gate: allowed when the first is 60 s old" );
	Check( g.InWindow( 70.0f ) == 2, "gate: window holds the second and the new one" );
	Check( !g.Reserve( 71.0f ), "gate: full again" );
	g.Reset();
	Check( g.InWindow( 0.0f ) == 0 && g.Reserve( 1.0f ), "gate: reset empties it" );
	ReactionGate b;
	b.Reserve( 500.0f ); b.Reserve( 510.0f );
	Check( b.Reserve( 2.0f ), "gate: a clock that went back resets" );
	ReactionGate big;
	int granted = 0;
	for( int i = 0; i < 32; i++ )	// 32 bots offering one event in the same second
		if( big.Reserve( 100.0f )) granted++;
	Check( granted == kReactPerMinute, "gate: 32 offers at once get 2 places" );
	granted = 0;
	for( int i = 0; i < 600; i++ )	// every 0.5 s for 5 minutes
		if( big.Reserve( 100.0f + (float)i * 0.5f )) granted++;
	Check( granted <= 2 * 5 + 2, "gate: at most 2 a minute over 5 minutes" );
	// the sliding rule: no 60 s span holds more than 2
	ReactionGate s;
	std::vector<float> t;
	for( int i = 0; i < 4000; i++ )
	{
		const float now = (float)i * 0.25f;
		if( s.Reserve( now )) t.push_back( now );
	}
	bool ok = true;
	for( size_t i = 2; i < t.size(); i++ )
		if( t[i] - t[i - 2] < kReactWindow ) ok = false;
	Check( ok && t.size() > 10, "gate: no three reservations inside 60 s over 1000 s" );
	// the frequent events (a kill, being killed, a joke, a taunt) share one of the two places
	ReactionGate p;
	Check( p.Reserve( 10.0f, true ), "gate: a frequent event takes the first place" );
	Check( !p.Reserve( 11.0f, true ), "gate: a second frequent event inside 60 s is refused" );
	Check( p.Reserve( 12.0f, false ), "gate: a rarer event (round result, gg, greeting) still gets the other place" );
	Check( !p.Reserve( 13.0f, false ) && !p.Reserve( 13.0f, true ), "gate: the window is then full for both kinds" );
	Check( p.Reserve( 70.5f, true ), "gate: a frequent event is allowed again 60 s after the first (the rarer one at 12 s is still held)" );
	ReactionGate q;
	Check( q.Reserve( 1.0f, false ) && q.Reserve( 2.0f, false ) && !q.Reserve( 3.0f, true ), "gate: two rarer events fill the window" );
	ReactionGate r;
	int lowGranted = 0;
	for( int i = 0; i < 40; i++ )
		if( r.Reserve( 100.0f + (float)i, true )) lowGranted++;
	Check( lowGranted == 1, "gate: 40 frequent offers in 40 s get one place" );
	Check( IsLowPriority( Event::Kill ) && IsLowPriority( Event::LuckyKill ) && IsLowPriority( Event::Killed ) && IsLowPriority( Event::Waiting ) && IsLowPriority( Event::ZombieTaunt ), "gate: kill, lucky kill, killed, waiting, taunt are frequent" );
	Check( !IsLowPriority( Event::RoundWon ) && !IsLowPriority( Event::RoundLost ) && !IsLowPriority( Event::MatchEnd ) && !IsLowPriority( Event::Greeting ) && !IsLowPriority( Event::WeatherRain ) && !IsLowPriority( Event::PlanFlank ), "gate: round results, gg, greeting, weather, plan lines are not" );
}

void TestRoll()
{
	int hits = 0;
	for( unsigned i = 1; i <= 20000; i++ )
		if( Roll( kReactChance, i * 2654435761u )) hits++;
	Check( hits > 4500 && hits < 5500, "roll: 1 in 4 over 20000 seeds" );
	bool never = true, always = true;
	for( unsigned i = 1; i <= 2000; i++ )
	{
		if( Roll( 0.0f, i )) never = false;
		if( !Roll( 1.0f, i )) always = false;
	}
	Check( never && always, "roll: chance 0 never, chance 1 always" );
	Check( Roll( 0.5f, 7 ) == Roll( 0.5f, 7 ), "roll: the same seed gives the same answer" );
	bool inRange = true;
	for( unsigned i = 0; i < 5000; i++ )
		if( Unit( i ) < 0.0f || Unit( i ) >= 1.0f ) inRange = false;
	Check( inRange, "roll: Unit in [0, 1)" );
}

void TestParseChatFile()
{
	ChatFile f;
	std::string err;
	const std::string good = "{\"version\":1,\"reactions\":{\"kill\":[\"Got {victim}.\",\"One less.\"],\"greeting\":[\"Hi all.\"],\"zombie-taunt\":[\"Braaains\"],\"nonsense\":[\"x\"]},"
		"\"plans\":{\"flank\":[\"Going around {place}.\"],\"kill\":[\"wrong section\"]}}";
	Check( Parse( good, f, err ) && err.empty(), "file: a valid file parses" );
	Check( f.group[(int)Event::Kill].size() == 2 && f.group[(int)Event::Greeting].size() == 1 && f.group[(int)Event::ZombieTaunt].size() == 1, "file: groups kept" );
	Check( f.group[(int)Event::PlanFlank].size() == 1, "file: the plans section fills a plan group" );
	Check( f.groups == 4 && f.lines == 5 && f.dropped == 0, "file: counts (unknown group and a reaction in the plans section ignored)" );
	Check( !Parse( "", f, err ) && err == "empty", "file: empty is broken" );
	Check( !Parse( "{\"reactions\":{}}", f, err ) && err == "version is not 1", "file: version missing is broken" );
	Check( !Parse( "{\"version\":2,\"reactions\":{}}", f, err ), "file: version 2 is broken" );
	Check( !Parse( "this is not json", f, err ) && !err.empty(), "file: not JSON is broken" );
	Check( !Parse( "[1,2]", f, err ) && err == "not an object", "file: an array is broken" );
	Check( Parse( "{\"version\":1,\"reactions\":{\"kill\":\"not an array\",\"killed\":[\"ok\",3],\"greeting\":[\"fine\"]}}", f, err ) && f.group[(int)Event::Kill].empty()
		&& f.group[(int)Event::Killed].empty() && f.group[(int)Event::Greeting].size() == 1, "file: a group that is not an array of strings is ignored" );
	const std::string l101( 101, 'a' ), l100( 100, 'b' );
	Check( Parse( "{\"version\":1,\"reactions\":{\"kill\":[\"" + l101 + "\",\"" + l100 + "\"]}}", f, err ) && f.group[(int)Event::Kill].size() == 1 && f.dropped == 1, "file: 101 characters dropped, 100 kept" );
	Check( Parse( "{\"version\":1,\"reactions\":{\"kill\":[\"caf\\u00e9\",\"fine\",\"\\u0416\"]}}", f, err ) && f.group[(int)Event::Kill].size() == 1 && f.dropped == 2, "file: non-Latin lines dropped (counted)" );
	Check( Parse( "{\"version\":1,\"reactions\":{\"kill\":[\"{bogus} line\",\"{victim}\",\"\"]}}", f, err ) && f.group[(int)Event::Kill].size() == 1 && f.dropped == 2, "file: unknown placeholder and an empty line dropped" );
	Check( Parse( "{\"version\":1}", f, err ) && f.lines == 0 && f.groups == 0, "file: no sections is an empty but valid file" );
}

void TestExpandAndPick()
{
	Fill f;
	std::string out;
	Check( Expand( "plain", f, out ) && out == "plain", "expand: no placeholder" );
	f.victim = "Alpha"; f.me = "Beta";
	Check( Expand( "Got {victim}, said {me}.", f, out ) && out == "Got Alpha, said Beta.", "expand: victim and me filled" );
	Check( !Expand( "Thanks {killer}", f, out ), "expand: killer has no value" );
	f.count = 3; f.place = "B site"; f.site = "A";
	Check( Expand( "{count} at {place} / {site}", f, out ) && out == "3 at B site / A", "expand: count, place, site" );
	f.count = 0;
	Check( Expand( "{count}", f, out ) && out == "0", "expand: a count of 0 is a value" );
	Fill empty;
	empty.me = "";
	Check( !Expand( "{me}", empty, out ), "expand: an empty name cannot be filled" );

	std::vector<std::string> g3 = { "one", "two", "three" };
	Fill n;
	int last = -1;
	bool never = true;
	int seen[3] = {};
	for( unsigned i = 0; i < 1000; i++ )
	{
		const int idx = PickLine( g3, last, n, i * 40503u + 1, out );
		if( idx < 0 || idx == last || out != g3[idx] ) never = false;
		else seen[idx]++;
		last = idx;
	}
	Check( never, "pick: never the same line twice in a row (1000 picks, 3 lines)" );
	Check( seen[0] > 200 && seen[1] > 200 && seen[2] > 200, "pick: every line comes up" );
	std::vector<std::string> g1 = { "only" };
	Check( PickLine( g1, 0, n, 5, out ) == 0 && out == "only", "pick: a one-line group repeats" );
	std::vector<std::string> gp = { "Got {victim}.", "Easy.", "Hi {killer}" };
	Fill v; v.victim = "Zed";
	bool noKiller = true;
	for( unsigned i = 0; i < 200; i++ )
	{
		const int idx = PickLine( gp, -1, v, i + 1, out );
		if( idx < 0 || idx == 2 ) noKiller = false;
	}
	Check( noKiller, "pick: a line whose placeholder has no value is skipped" );
	PickLine( gp, -1, v, 1, out );
	Check( out.find( '{' ) == std::string::npos, "pick: placeholders filled in the result" );
	std::vector<std::string> bad = { "Hi {killer}", "{victim} gone" };
	Check( PickLine( bad, -1, n, 3, out ) == -1, "pick: every line unusable -> none" );
	Check( PickLine( std::vector<std::string>(), -1, n, 3, out ) == -1, "pick: an empty group -> none" );
	// the one usable line was said last: it may repeat
	std::vector<std::string> mixed = { "Hi {killer}", "Easy." };
	Check( PickLine( mixed, 1, n, 9, out ) == 1, "pick: the only usable line repeats even when it was last" );
	// the lines any bot said recently are avoided while another is left
	const int recent[2] = { 0, 2 };
	bool onlyOne = true;
	for( unsigned i = 0; i < 300; i++ )
		if( PickLineAvoiding( g3, -1, recent, 2, n, i * 977u + 5, out ) != 1 ) onlyOne = false;
	Check( onlyOne, "pick: recent lines of other bots are avoided (the one left is picked)" );
	const int all3[3] = { 0, 1, 2 };
	bool ownStillOut = true;
	for( unsigned i = 0; i < 300; i++ )
		if( PickLineAvoiding( g3, 1, all3, 3, n, i * 977u + 5, out ) == 1 ) ownStillOut = false;
	Check( ownStillOut, "pick: every line recent -> only the bot's own last line stays excluded" );
	Check( PickLineAvoiding( g1, 0, all3, 3, n, 4, out ) == 0, "pick: a one-line group still repeats when avoided" );
	Check( PickLineAvoiding( g3, -1, nullptr, 3, n, 4, out ) >= 0, "pick: a null avoid list is accepted" );
}

void TestTypingDelay()
{
	bool ok = true;
	float lo = 9.0f, hi = 0.0f;
	for( unsigned i = 0; i < 5000; i++ )
	{
		const float d = TypingDelay( i * 7919u + 3 );
		if( d < kTypingDelayMin || d > kTypingDelayMax ) ok = false;
		if( d < lo ) lo = d;
		if( d > hi ) hi = d;
	}
	Check( ok, "typing delay: always within 1.0 to 3.0 s" );
	Check( lo < 1.1f && hi > 2.9f, "typing delay: the whole range is used" );
}

void TestConstants()
{
	Check( kSpawnQuiet == 5.0f && kReactChance == 0.25f && kReactPerMinute == 2 && kReactWindow == 60.0f, "numbers: 5 s, 1 in 4, 2 per 60 s (the human's)" );
	Check( kMaxLineChars == 100 && kVersion == 1 && kLuckyHealth == 20, "numbers: 100 characters, version 1, lucky at 20 health" );
}

void TestBotChatSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestBotChatSetting();
	TestEventNames();
	TestEventsByTeam();
	TestLuckyKill();
	TestReactionGate();
	TestRoll();
	TestParseChatFile();
	TestExpandAndPick();
	TestTypingDelay();
	TestConstants();
	gEngfuncs.Con_Printf( "TFBOTCHATTEST tf_bot_chat_selftest: passed=%d failed=%d\n", g_passed, g_failed );
}
}

void TF_BotChat_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_bot_chat_selftest", TestBotChatSelfTest_f );
}

#endif // TF_DEV_TESTS
