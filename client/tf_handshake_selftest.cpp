/*
tf_handshake_selftest.cpp - tf_handshake_selftest console command (Tactical Force P15ax.5)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises game_shared/tf_handshake.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_handshake.h"
#include <string.h>
#include <string>

using namespace tf_handshake;
using tf_version::Verdict;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

const char *kFull = "\\sv_tf_handshake\\1\\sv_tf_version\\1.2.3\\sv_tf_client_min\\1.0.0\\sv_tf_client_below\\2.0.0\\sv_tf_gameplay\\Bomb defuse\\sv_tf_id\\0123456789abcdef";

// the full answer with one key's value replaced (value nullptr: the key removed)
std::string With( const char *key, const char *value )
{
	static const char *const keys[] = { kFormatKey, kVersionKey, kMinKey, kBelowKey, kGameplayKey, kIdKey };
	static const char *const vals[] = { "1", "1.2.3", "1.0.0", "2.0.0", "Bomb defuse", "0123456789abcdef" };
	std::string s;
	for( int i = 0; i < 6; i++ )
	{
		const char *v = vals[i];
		if( !strcmp( key, keys[i] ))
		{
			if( !value ) continue;
			v = value;
		}
		s += std::string( "\\" ) + keys[i] + "\\" + v;
	}
	return s;
}

void TestGameplay( void )
{
	bool all = true;
	for( Gameplay g : { Gameplay::Deathmatch, Gameplay::BombDefuse, Gameplay::TeamDeathmatch, Gameplay::FreeForAll } )
	{
		Gameplay back = Gameplay::FreeForAll;
		all = all && GameplayFromName( GameplayName( g ), back ) && back == g;
	}
	Check( all, "Gameplay: the four names round trip" );
	Gameplay x = Gameplay::Deathmatch;
	Check( !GameplayFromName( "bomb defuse", x ) && !GameplayFromName( "", x ) && !GameplayFromName( nullptr, x ) && !GameplayFromName( "Deathmatch ", x ) && !strcmp( GameplayName( (Gameplay)9 ), "" ),
		"Gameplay: wrong case, empty, nullptr and a trailing space are refused; out of range has no name" );
	using M = tf_game_mode::Mode;
	Check( GameplayFor( M::Classic ) == Gameplay::Deathmatch && GameplayFor( M::BombDefuse ) == Gameplay::BombDefuse && GameplayFor( M::TeamDeathmatch ) == Gameplay::TeamDeathmatch && GameplayFor( M::FreeForAll ) == Gameplay::FreeForAll,
		"GameplayFor: classic -> Deathmatch, the other three by name" );
	Gameplay tr = Gameplay::Deathmatch;
	Check( GameplayFor( M::Elimination ) == Gameplay::TeamRounds && !strcmp( GameplayName( Gameplay::TeamRounds ), "Team rounds" ) && GameplayFromName( "Team rounds", tr ) && tr == Gameplay::TeamRounds,
		"GameplayFor: Elimination -> TeamRounds, named \"Team rounds\" (P15az.7)" );
}

void TestParse( void )
{
	Answer a;
	memset( &a, 0, sizeof( a ));
	Check( ParseAnswer( kFull, a ) && a.version.major == 1 && a.version.minor == 2 && a.version.patch == 3 && tf_version::Compare( a.accepts.min, { 1, 0, 0 } ) == 0
		&& tf_version::Compare( a.accepts.below, { 2, 0, 0 } ) == 0 && a.gameplay == Gameplay::BombDefuse && !strcmp( a.id, "0123456789abcdef" ), "ParseAnswer: a full valid string gives every field" );
	bool all = true;
	for( const char *k : { kFormatKey, kVersionKey, kMinKey, kBelowKey, kGameplayKey, kIdKey } )
		all = all && !ParseAnswer( With( k, nullptr ).c_str(), a );
	Check( all, "ParseAnswer: each of the six keys missing in turn is no answer" );
	Check( !ParseAnswer( With( kFormatKey, "2" ).c_str(), a ) && !ParseAnswer( With( kFormatKey, "0" ).c_str(), a ) && !ParseAnswer( With( kFormatKey, "1.0" ).c_str(), a ) && !ParseAnswer( With( kFormatKey, "" ).c_str(), a ),
		"ParseAnswer: another handshake format (2, 0, 1.0, empty) is no answer" );
	Check( !ParseAnswer( With( kVersionKey, "1.0" ).c_str(), a ) && !ParseAnswer( With( kVersionKey, "abc" ).c_str(), a ) && !ParseAnswer( With( kMinKey, "x" ).c_str(), a ) && !ParseAnswer( With( kBelowKey, "-1.0.0" ).c_str(), a ), "ParseAnswer: a bad version in any of the three is no answer" );
	Check( !ParseAnswer( With( kMinKey, "1.5.0" ).c_str(), a ) && !ParseAnswer( With( kBelowKey, "1.2.3" ).c_str(), a ) && !ParseAnswer( With( kBelowKey, "1.0.0" ).c_str(), a ), "ParseAnswer: min above the version, version at or above the bound is no answer" );
	Check( ParseAnswer( With( kMinKey, "1.2.3" ).c_str(), a ) && ParseAnswer( With( kBelowKey, "1.2.4" ).c_str(), a ), "ParseAnswer: min equal to the version and a bound just above it are valid" );
	Check( !ParseAnswer( With( kGameplayKey, "Hostage rescue" ).c_str(), a ) && !ParseAnswer( With( kGameplayKey, "bomb defuse" ).c_str(), a ) && !ParseAnswer( With( kGameplayKey, "" ).c_str(), a ), "ParseAnswer: an unknown or wrong-case game play is no answer" );
	Check( !ParseAnswer( With( kIdKey, "0123456789abcde" ).c_str(), a ) && !ParseAnswer( With( kIdKey, "0123456789abcdeg" ).c_str(), a ) && !ParseAnswer( With( kIdKey, "0123456789abcdef0" ).c_str(), a ) && ParseAnswer( With( kIdKey, "ABCDEF0123456789" ).c_str(), a ),
		"ParseAnswer: an id of 15 or 17 digits or with g is no answer, upper-case hex is accepted" );
	Check( ParseAnswer(( std::string( kFull ) + "\\mp_timelimit\\0\\sv_gravity\\800" ).c_str(), a ) && ParseAnswer(( std::string( "\\mp_timelimit\\0" ) + kFull ).c_str(), a ), "ParseAnswer: unknown extra keys before and after are ignored" );
	Check( !ParseAnswer( "\\mp_timelimit\\0\\mp_fraglimit\\0\\mp_friendlyfire\\0\\sv_gravity\\800\\rules\\4", a ), "ParseAnswer: a Half-Life rules string is no answer" );
	Check( !ParseAnswer( nullptr, a ) && !ParseAnswer( "", a ) && !ParseAnswer( "garbage", a ) && !ParseAnswer( "\\sv_tf_handshake", a ) && !ParseAnswer( "\\sv_tf_handshake\\1\\sv_tf_version", a ), "ParseAnswer: nullptr, empty, garbage and a cut-off string are no answer" );
	Check( !ParseAnswer( With( kVersionKey, "1.2.3\\1.2.4" ).c_str(), a ), "ParseAnswer: a key repeated by a malformed value does not fool the parser" );
}

// P15cf.2: the optional sv_tf_ghost key
void TestGhostKey( void )
{
	Answer a;
	Check( ParseAnswer( kFull, a ) && !a.ghost && !strcmp( DisplayName( a ), "Bomb defuse" ), "ParseAnswer: no sv_tf_ghost key parses (an older server), ghost false" );
	const std::string one = std::string( kFull ) + "\\sv_tf_ghost\\1";
	Check( ParseAnswer( one.c_str(), a ) && a.ghost && !strcmp( DisplayName( a ), "Ghost" ) && a.gameplay == Gameplay::BombDefuse, "ParseAnswer: sv_tf_ghost 1 -> ghost, DisplayName Ghost" );
	const std::string zero = std::string( kFull ) + "\\sv_tf_ghost\\0", x = std::string( kFull ) + "\\sv_tf_ghost\\x", empty = std::string( kFull ) + "\\sv_tf_ghost\\";
	Check( ParseAnswer( zero.c_str(), a ) && !a.ghost && ParseAnswer( x.c_str(), a ) && !a.ghost && ParseAnswer( empty.c_str(), a ) && !a.ghost, "ParseAnswer: sv_tf_ghost 0, x or empty -> ghost false" );
	Check( !strcmp( kGhostKey, "sv_tf_ghost" ), "the key name" );
}

// P15cr.5: the optional sv_tf_zombie_type key
void TestZombieTypeKey( void )
{
	Answer a;
	const std::string base = std::string( kFull ) + "\\sv_tf_zombie\\1";
	Check( ParseAnswer( base.c_str(), a ) && a.zombie && a.zombieType == -1 && !strcmp( DisplayLabel( a ), "Zombie" ) && !strcmp( DisplayName( a ), "Zombie" ), "zombie type: a Zombie server with no key (an older server) shows Zombie" );
	const std::string sv = base + "\\sv_tf_zombie_type\\survivor";
	Check( ParseAnswer( sv.c_str(), a ) && a.zombieType == (int)tf_zombie_type::ZombieType::Survivor && !strcmp( DisplayLabel( a ), "Zombie (Survivor)" ) && !strcmp( DisplayName( a ), "Zombie" ), "zombie type: survivor -> Zombie (Survivor), DisplayName stays Zombie (the filter)" );
	const std::string mx = base + "\\sv_tf_zombie_type\\mix", cl = base + "\\sv_tf_zombie_type\\classic";
	Check( ParseAnswer( mx.c_str(), a ) && !strcmp( DisplayLabel( a ), "Zombie (Mix)" ) && ParseAnswer( cl.c_str(), a ) && !strcmp( DisplayLabel( a ), "Zombie (Classic)" ), "zombie type: mix and classic" );
	const std::string nm = base + "\\sv_tf_zombie_type\\nemesis";
	Check( ParseAnswer( nm.c_str(), a ) && a.zombieType == (int)tf_zombie_type::ZombieType::Nemesis && !strcmp( DisplayLabel( a ), "Zombie (Nemesis)" ) && !strcmp( DisplayName( a ), "Zombie" ), "zombie type: nemesis -> Zombie (Nemesis) (P15cs.5)" );
	const std::string bad = base + "\\sv_tf_zombie_type\\x", empty = base + "\\sv_tf_zombie_type\\", upper = base + "\\sv_tf_zombie_type\\SURVIVOR";
	Check( ParseAnswer( bad.c_str(), a ) && a.zombieType == -1 && !strcmp( DisplayLabel( a ), "Zombie" ) && ParseAnswer( empty.c_str(), a ) && a.zombieType == -1 && !strcmp( DisplayLabel( a ), "Zombie" ), "zombie type: a bad or empty value shows Zombie" );
	Check( ParseAnswer( upper.c_str(), a ) && !strcmp( DisplayLabel( a ), "Zombie (Survivor)" ), "zombie type: letter case is ignored" );
	const std::string notZombie = std::string( kFull ) + "\\sv_tf_zombie_type\\survivor";
	Check( ParseAnswer( notZombie.c_str(), a ) && a.zombieType == -1 && !strcmp( DisplayLabel( a ), "Bomb defuse" ), "zombie type: a non-Zombie answer ignores the key" );
	const std::string ghost = base + "\\sv_tf_ghost\\1\\sv_tf_zombie_type\\mix";
	Check( ParseAnswer( ghost.c_str(), a ) && !strcmp( DisplayLabel( a ), "Ghost" ), "zombie type: Ghost keeps its name" );
	Check( ParseAnswer( kFull, a ) && !strcmp( DisplayLabel( a ), DisplayName( a )), "zombie type: every other answer's label is its display name" );
	Check( !strcmp( kZombieTypeKey, "sv_tf_zombie_type" ), "zombie type: the key name" );
}

// P15cz.3: the optional sv_tf_deathmatch_type key
void TestDeathmatchTypeKey( void )
{
	Answer a;
	std::string base = kFull;
	const size_t at = base.find( "Bomb defuse" );
	Check( at != std::string::npos, "deathmatch type: the full test answer is a Bomb defuse answer" );
	std::string t = base, f = base;
	t.replace( at, 11, "Team Deathmatch" );
	f.replace( at, 11, "Free for all" );
	Check( ParseAnswer( t.c_str(), a ) && a.deathmatchType == -1 && !strcmp( DisplayLabel( a ), "Team Deathmatch" ), "deathmatch type: a Team Deathmatch answer with no key (an older server) shows Team Deathmatch" );
	const std::string tg = t + "\\sv_tf_deathmatch_type\\gungame", td = t + "\\sv_tf_deathmatch_type\\default", tb = t + "\\sv_tf_deathmatch_type\\x", te = t + "\\sv_tf_deathmatch_type\\", tr = t + "\\sv_tf_deathmatch_type\\random";
	Check( ParseAnswer( tg.c_str(), a ) && a.deathmatchType == (int)tf_deathmatch_type::DeathmatchType::GunGame && !strcmp( DisplayLabel( a ), "Team Deathmatch (Gun game)" ) && !strcmp( DisplayName( a ), "Team Deathmatch" ), "deathmatch type: gungame -> Team Deathmatch (Gun game), DisplayName stays Team Deathmatch (the filter)" );
	Check( ParseAnswer( td.c_str(), a ) && a.deathmatchType == 0 && !strcmp( DisplayLabel( a ), "Team Deathmatch" ), "deathmatch type: default keeps today's label" );
	Check( ParseAnswer( tb.c_str(), a ) && a.deathmatchType == -1 && !strcmp( DisplayLabel( a ), "Team Deathmatch" ) && ParseAnswer( te.c_str(), a ) && a.deathmatchType == -1 && !strcmp( DisplayLabel( a ), "Team Deathmatch" ), "deathmatch type: a bad or empty value shows Team Deathmatch" );
	Check( ParseAnswer( tr.c_str(), a ) && a.deathmatchType == -1 && !strcmp( DisplayLabel( a ), "Team Deathmatch" ), "deathmatch type: random is never shown (the server publishes the resolved kind)" );
	const std::string fg = f + "\\sv_tf_deathmatch_type\\gungame", fu = f + "\\sv_tf_deathmatch_type\\GUNGAME";
	Check( ParseAnswer( fg.c_str(), a ) && !strcmp( DisplayLabel( a ), "Free for all (Gun game)" ) && !strcmp( DisplayName( a ), "Free for all" ) && ParseAnswer( fu.c_str(), a ) && !strcmp( DisplayLabel( a ), "Free for all (Gun game)" ), "deathmatch type: Free for all (Gun game), letter case ignored" );
	const std::string bomb = std::string( kFull ) + "\\sv_tf_deathmatch_type\\gungame";
	Check( ParseAnswer( bomb.c_str(), a ) && !strcmp( DisplayLabel( a ), "Bomb defuse" ), "deathmatch type: a Bomb defuse answer ignores the key" );
	const std::string gz = tg + "\\sv_tf_ghost\\1", zz = tg + "\\sv_tf_zombie\\1";
	Check( ParseAnswer( gz.c_str(), a ) && !strcmp( DisplayLabel( a ), "Ghost" ) && ParseAnswer( zz.c_str(), a ) && !strcmp( DisplayLabel( a ), "Zombie" ), "deathmatch type: Ghost and Zombie keep their names" );
	Check( !strcmp( kDeathmatchTypeKey, "sv_tf_deathmatch_type" ), "deathmatch type: the key name" );
}

// P15dc.2 (D2.11): the optional sv_tf_gungame_order key names the order of a Gun game match
void TestGunGameOrderKey( void )
{
	Answer a;
	std::string base = kFull;
	const size_t at = base.find( "Bomb defuse" );
	std::string t = base, f = base;
	t.replace( at, 11, "Team Deathmatch" );
	f.replace( at, 11, "Free for all" );
	const std::string gun = "\\sv_tf_deathmatch_type\\gungame";
	Check( ParseAnswer(( t + gun + "\\sv_tf_gungame_order\\sequential" ).c_str(), a ) && a.gungameOrder == (int)tf_gungame_order::Order::Sequential && !strcmp( DisplayLabel( a ), "Team Deathmatch (Gun game, Sequential)" ) && !strcmp( DisplayName( a ), "Team Deathmatch" ), "gun game order: sequential -> Team Deathmatch (Gun game, Sequential)" );
	Check( ParseAnswer(( t + gun + "\\sv_tf_gungame_order\\random" ).c_str(), a ) && a.gungameOrder == (int)tf_gungame_order::Order::Random && !strcmp( DisplayLabel( a ), "Team Deathmatch (Gun game, Random)" ), "gun game order: random -> Team Deathmatch (Gun game, Random)" );
	Check( ParseAnswer(( t + gun ).c_str(), a ) && a.gungameOrder == -1 && !strcmp( DisplayLabel( a ), "Team Deathmatch (Gun game)" ), "gun game order: no key (an older server) -> Team Deathmatch (Gun game)" );
	Check( ParseAnswer(( t + gun + "\\sv_tf_gungame_order\\x" ).c_str(), a ) && a.gungameOrder == -1 && !strcmp( DisplayLabel( a ), "Team Deathmatch (Gun game)" ) && ParseAnswer(( t + gun + "\\sv_tf_gungame_order\\" ).c_str(), a ) && a.gungameOrder == -1, "gun game order: a bad or empty value is no key" );
	Check( ParseAnswer(( t + gun + "\\sv_tf_gungame_order\\SEQUENTIAL" ).c_str(), a ) && !strcmp( DisplayLabel( a ), "Team Deathmatch (Gun game, Sequential)" ), "gun game order: letter case is ignored" );
	Check( ParseAnswer(( f + gun + "\\sv_tf_gungame_order\\random" ).c_str(), a ) && !strcmp( DisplayLabel( a ), "Free for all (Gun game, Random)" ) && ParseAnswer(( f + gun + "\\sv_tf_gungame_order\\sequential" ).c_str(), a ) && !strcmp( DisplayLabel( a ), "Free for all (Gun game, Sequential)" ) && !strcmp( DisplayName( a ), "Free for all" ), "gun game order: Free for all" );
	Check( ParseAnswer(( t + "\\sv_tf_deathmatch_type\\default\\sv_tf_gungame_order\\sequential" ).c_str(), a ) && a.gungameOrder == -1 && !strcmp( DisplayLabel( a ), "Team Deathmatch" ), "gun game order: a Default match ignores the key" );
	Check( ParseAnswer(( std::string( kFull ) + gun + "\\sv_tf_gungame_order\\sequential" ).c_str(), a ) && !strcmp( DisplayLabel( a ), "Bomb defuse" ), "gun game order: a Bomb defuse answer ignores the key" );
	Check( ParseAnswer(( t + gun + "\\sv_tf_gungame_order\\sequential\\sv_tf_ghost\\1" ).c_str(), a ) && !strcmp( DisplayLabel( a ), "Ghost" ) && ParseAnswer(( t + gun + "\\sv_tf_gungame_order\\sequential\\sv_tf_zombie\\1" ).c_str(), a ) && !strcmp( DisplayLabel( a ), "Zombie" ), "gun game order: Ghost and Zombie keep their names" );
	Check( !strcmp( kGunGameOrderKey, "sv_tf_gungame_order" ) && strlen( DisplayLabel( a )) < 48, "gun game order: the key name; the labels fit 48 characters" );
}

void TestId( void )
{
	char buf[32];
	Check( FormatId( 0, buf, sizeof( buf )) == 16 && !strcmp( buf, "0000000000000000" ) && FormatId( ~0ULL, buf, sizeof( buf )) == 16 && !strcmp( buf, "ffffffffffffffff" ), "FormatId: 0 and the maximum" );
	Check( FormatId( 0xabc, buf, sizeof( buf )) == 16 && !strcmp( buf, "0000000000000abc" ) && FormatId( 1, buf, 16 ) == 0 && FormatId( 1, nullptr, 32 ) == 0, "FormatId: 16 digits, 0 when the buffer is too small" );
}

void TestCheckClient( void )
{
	const tf_version::Range r = tf_version::BuildRange();
	char reason[128];
	Check( CheckClient( "1.1.0", r ) == Verdict::Accepted && RefuseReason( Verdict::Accepted, "1.1.0", r, reason, sizeof( reason )) == 0 && reason[0] == '\0', "CheckClient: 1.1.0 is accepted, the reason is empty" );
	Check( CheckClient( "0.9.0", r ) == Verdict::TooOld && RefuseReason( Verdict::TooOld, "0.9.0", r, reason, sizeof( reason )) > 0
		&& !strcmp( reason, "Your Tactical Force 0.9.0 is too old for this server (it accepts 1.1.0 to below 2.0.0)." ), "RefuseReason: the too-old text names both versions" );
	Check( CheckClient( "1.0.0", r ) == Verdict::TooOld && RefuseReason( Verdict::TooOld, "1.0.0", r, reason, sizeof( reason )) > 0
		&& !strcmp( reason, "Your Tactical Force 1.0.0 is too old for this server (it accepts 1.1.0 to below 2.0.0)." ), "RefuseReason: a 1.0.0 client (built before P15dc) is refused with the existing text (P15dc.2)" );
	Check( CheckClient( "2.0.0", r ) == Verdict::TooNew && RefuseReason( Verdict::TooNew, "2.0.0", r, reason, sizeof( reason )) > 0
		&& !strcmp( reason, "Your Tactical Force 2.0.0 is too new for this server (it accepts 1.1.0 to below 2.0.0)." ), "RefuseReason: the too-new text names both versions" );
	bool none = true;
	for( const char *v : { "", "abc", "1.0", "1.0.0-beta" } )
		none = none && CheckClient( v, r ) == Verdict::Malformed && RefuseReason( Verdict::Malformed, v, r, reason, sizeof( reason )) > 0
			&& !strcmp( reason, "This server accepts Tactical Force 1.1.0 to below 2.0.0; your game sent no Tactical Force version." );
	Check( none && CheckClient( nullptr, r ) == Verdict::Malformed, "RefuseReason: no or malformed version gets the no-version text" );
	const tf_version::Range big = { { 65535, 65535, 65535 }, { 65535, 65535, 65535 } };
	bool fits = true;
	for( Verdict v : { Verdict::TooOld, Verdict::TooNew, Verdict::Malformed } )
	{
		const int n = RefuseReason( v, "65535.65535.65535", big, reason, sizeof( reason ));
		fits = fits && n > 0 && n < kReasonMax && (int)strlen( reason ) == n;
	}
	Check( fits, "RefuseReason: every text stays under 128 characters, also for 65535.65535.65535" );
	char tiny[16];
	const int tinyN = RefuseReason( Verdict::TooOld, "0.9.0", r, tiny, sizeof( tiny ));
	Check( tinyN == (int)strlen( tiny ) && tinyN == 15 && RefuseReason( Verdict::TooOld, "0.9.0", r, nullptr, 8 ) == 0, "RefuseReason: a small buffer is cut, nullptr gives 0" );
	Check( kTries == 2 && kMaxInFlight == 16 && kTryTimeout == 2.0f && kFormat == 1, "constants: 2 s, 2 tries, 16 in flight, format 1" );
}

void HandshakeSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestGameplay();
	TestParse();
	TestGhostKey();	// P15cf.2
	TestZombieTypeKey();	// P15cr.5
	TestDeathmatchTypeKey();	// P15cz.3
	TestGunGameOrderKey();	// P15dc.2
	TestId();
	TestCheckClient();
	gEngfuncs.Con_Printf( "tf_handshake_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Handshake_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_handshake_selftest", HandshakeSelfTest_f );
}

#endif // TF_DEV_TESTS
