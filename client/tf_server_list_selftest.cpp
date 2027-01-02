/*
tf_server_list_selftest.cpp - tf_server_list_selftest console command (Tactical Force P15ax.6)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises game_shared/tf_server_list.h and the pacing rules of tf_handshake.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_server_list.h"
#include <string.h>
#include <string>

using namespace tf_server_list;
using tf_version::Verdict;
using tf_handshake::Answer;
using tf_handshake::Gameplay;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

const char *Info( const char *gamedir, const char *host = "Room", const char *map = "de_dust2", const char *pw = "0" )
{
	static std::string s;
	s = std::string( "\\host\\" ) + host + "\\map\\" + map + "\\numcl\\2\\maxcl\\8\\password\\" + pw + "\\gamedir\\" + gamedir;
	return s.c_str();
}

Answer Ans( Gameplay g, const char *id, tf_version::Version v = { 1, 0, 0 } )
{
	Answer a;
	memset( &a, 0, sizeof( a ));
	a.version = v;
	a.accepts = { { 1, 0, 0 }, { 2, 0, 0 } };
	a.gungameOrder = -1;	// P15dc.2: no order key (the memset 0 would read Sequential)
	a.gameplay = g;
	strncpy( a.id, id, 16 );
	return a;
}

void TestFound( void )
{
	Model m;
	Check( m.Found( "10.0.0.5:27015", Info( "tactical-force" ), false, 12 ) && m.Count() == 1 && m.At( 0 ).state == RowState::Pending && m.At( 0 ).name == "Room" && m.At( 0 ).map == "de_dust2"
		&& m.At( 0 ).players == 2 && m.At( 0 ).maxPlayers == 8 && !m.At( 0 ).password && m.At( 0 ).ping == 12, "Found: a tactical-force server is a Pending row with its info" );
	Check( !m.Found( "10.0.0.6:27015", Info( "valve" ), false, 5 ) && !m.Found( "10.0.0.7:27015", Info( "" ), false, 5 ) && !m.Found( "10.0.0.8:27015", "garbage", false, 5 ) && !m.Found( nullptr, Info( "tactical-force" ), false, 5 ) && m.Count() == 1,
		"Found: another game (valve), no gamedir, garbage and no address are never listed" );
	Check( m.Found( "10.0.0.5:27015", Info( "tactical-force", "Renamed", "fy_snow", "1" ), true, 30 ) && m.Count() == 1 && m.At( 0 ).name == "Renamed" && m.At( 0 ).map == "fy_snow" && m.At( 0 ).password && m.At( 0 ).lan && m.At( 0 ).ping == 30,
		"Found: the same address twice is one row, updated (name, map, lock, LAN, ping)" );
}

void TestHandshake( void )
{
	Model m;
	m.Found( "a:1", Info( "tactical-force" ), false, 10 );
	m.Found( "b:1", Info( "tactical-force" ), false, 10 );
	m.Found( "c:1", Info( "tactical-force" ), false, 10 );
	m.Found( "d:1", Info( "tactical-force" ), false, 10 );
	m.Handshake( "a:1", false, Answer(), Verdict::Malformed );
	Check( m.Count() == 3 && !m.Find( "a:1" ) && m.Removed() == 1, "Handshake: no answer removes the row and counts it" );
	m.Handshake( "b:1", true, Ans( Gameplay::BombDefuse, "00000000000000b1" ), Verdict::Accepted );
	Check( m.Find( "b:1" )->state == RowState::Ok && m.Find( "b:1" )->answer.gameplay == Gameplay::BombDefuse, "Handshake: accepted is Ok with its game play" );
	m.Handshake( "c:1", true, Ans( Gameplay::Deathmatch, "00000000000000c1", { 2, 5, 0 } ), Verdict::TooNew );
	m.Handshake( "d:1", true, Ans( Gameplay::FreeForAll, "00000000000000d1", { 0, 9, 0 } ), Verdict::TooOld );
	Check( m.Find( "c:1" )->state == RowState::Greyed && m.Find( "d:1" )->state == RowState::Greyed && m.Find( "c:1" )->verdict == Verdict::TooNew, "Handshake: too new and too old are Greyed with their verdict" );
	m.Handshake( "zzz:1", true, Ans( Gameplay::Deathmatch, "00000000000000ee" ), Verdict::Accepted );
	Check( m.Count() == 3 && m.Pending() == 0, "Handshake: an unknown address changes nothing" );
	m.Found( "e:1", Info( "tactical-force" ), false, 1 );
	Check( m.Pending() == 1, "Pending counts the rows without an answer" );
	m.Remove( "e:1" );
	m.Clear();
	Check( m.Count() == 0 && m.Removed() == 0, "Clear empties the list and the counters" );
}

void TestDedupe( void )
{
	Model m;
	m.Found( "inet:1", Info( "tactical-force" ), false, 50 );
	m.Found( "lan:1", Info( "tactical-force" ), true, 90 );
	m.Handshake( "inet:1", true, Ans( Gameplay::BombDefuse, "0000000000000001" ), Verdict::Accepted );
	m.Handshake( "lan:1", true, Ans( Gameplay::BombDefuse, "0000000000000001" ), Verdict::Accepted );
	Check( m.Count() == 1 && m.Find( "lan:1" ) && m.Removed() == 1, "Dedupe: the same id on the LAN and the Internet is one row, the LAN one" );
	Model n;
	n.Found( "x:1", Info( "tactical-force" ), false, 80 );
	n.Found( "y:1", Info( "tactical-force" ), false, 20 );
	n.Handshake( "x:1", true, Ans( Gameplay::Deathmatch, "0000000000000002" ), Verdict::Accepted );
	n.Handshake( "y:1", true, Ans( Gameplay::Deathmatch, "0000000000000002" ), Verdict::Accepted );
	Check( n.Count() == 1 && n.Find( "y:1" ), "Dedupe: two Internet rows of one server keep the lower ping" );
	Model o;
	o.Found( "p:1", Info( "tactical-force" ), false, 10 );
	o.Found( "q:1", Info( "tactical-force" ), false, 10 );
	o.Handshake( "p:1", true, Ans( Gameplay::Deathmatch, "0000000000000003" ), Verdict::Accepted );
	o.Handshake( "q:1", true, Ans( Gameplay::Deathmatch, "0000000000000004" ), Verdict::Accepted );
	Check( o.Count() == 2, "Dedupe: different ids stay two rows" );
	Model f;
	f.Found( "f1:1", Info( "tactical-force" ), false, 10 );
	f.Found( "f2:1", Info( "tactical-force" ), true, 10 );
	f.SetFavorite( "f1:1", true );
	f.Handshake( "f1:1", true, Ans( Gameplay::Deathmatch, "0000000000000005" ), Verdict::Accepted );
	f.Handshake( "f2:1", true, Ans( Gameplay::Deathmatch, "0000000000000005" ), Verdict::Accepted );
	Check( f.Count() == 1 && f.At( 0 ).address == "f2:1" && f.At( 0 ).favorite, "Dedupe: a favourite mark survives when its twin is the kept row" );
}

void TestPasses( void )
{
	Model m;
	m.Found( "a:1", Info( "tactical-force" ), false, 1 );
	m.Found( "b:1", Info( "tactical-force" ), false, 1 );
	m.Found( "c:1", Info( "tactical-force" ), false, 1 );
	m.Handshake( "a:1", true, Ans( Gameplay::BombDefuse, "0000000000000a01" ), Verdict::Accepted );
	m.Handshake( "b:1", true, Ans( Gameplay::TeamDeathmatch, "0000000000000a02" ), Verdict::Accepted );
	const Row &a = *m.Find( "a:1" ), &b = *m.Find( "b:1" ), &c = *m.Find( "c:1" );
	Check( Model::Passes( a, "" ) && Model::Passes( b, "All" ) && Model::Passes( b, nullptr ), "Passes: empty, All and nullptr pass every row" );
	Check( Model::Passes( a, "Bomb defuse" ) && !Model::Passes( b, "Bomb defuse" ) && Model::Passes( b, "Team Deathmatch" ) && !Model::Passes( a, "Free for all" ), "Passes: a mode passes only its rows" );
	Check( Model::Passes( c, "Bomb defuse" ) && Model::Passes( c, "Free for all" ), "Passes: a Pending row passes every filter until its answer arrives" );
	m.Found( "g:1", Info( "tactical-force" ), false, 1 );
	Answer ga = Ans( Gameplay::BombDefuse, "0000000000000a03" );
	ga.ghost = true;	// P15cf.2
	m.Handshake( "g:1", true, ga, Verdict::Accepted );
	const Row &gr = *m.Find( "g:1" );
	Check( Model::Passes( gr, "Ghost" ) && !Model::Passes( gr, "Bomb defuse" ) && !Model::Passes( a, "Ghost" ), "Passes: a Ghost row passes the Ghost filter only (P15cf.2)" );
}

// P15cr.5: a Zombie server shows its type in the Mode column, the Mode filter "Zombie" still matches it
void TestZombieTypeFilter( void )
{
	Model m;
	m.Found( "z:1", Info( "tactical-force" ), false, 1 );
	m.Found( "y:1", Info( "tactical-force" ), false, 1 );
	Answer za = Ans( Gameplay::TeamRounds, "0000000000000c01" );
	za.zombie = true;
	za.zombieType = (int)tf_zombie_type::ZombieType::Mix;
	m.Handshake( "z:1", true, za, Verdict::Accepted );
	Answer ya = Ans( Gameplay::TeamRounds, "0000000000000c02" );
	ya.zombie = true;	// an older server: no type
	ya.zombieType = -1;
	m.Handshake( "y:1", true, ya, Verdict::Accepted );
	const Row &z = *m.Find( "z:1" ), &y = *m.Find( "y:1" );
	Check( Model::Passes( z, "Zombie" ) && Model::Passes( y, "Zombie" ) && !Model::Passes( z, "Team rounds" ) && !Model::Passes( z, "Ghost" ), "Passes: the Zombie filter matches every Zombie type (P15cr.5)" );
	Check( !Model::Passes( z, "Zombie (Mix)" ), "Passes: the label is not a filter value" );
	Answer na = Ans( Gameplay::TeamRounds, "0000000000000c03" );	// P15cs.5
	na.zombie = true;
	na.zombieType = (int)tf_zombie_type::ZombieType::Nemesis;
	m.Found( "n:1", Info( "tactical-force" ), false, 1 );
	m.Handshake( "n:1", true, na, Verdict::Accepted );
	const Row &nr = *m.Find( "n:1" );
	Check( Model::Passes( nr, "Zombie" ) && !strcmp( tf_handshake::DisplayLabel( nr.answer ), "Zombie (Nemesis)" ), "the Zombie filter matches a Nemesis server, which reads Zombie (Nemesis) (P15cs.5)" );
	Check( !strcmp( tf_handshake::DisplayLabel( z.answer ), "Zombie (Mix)" ) && !strcmp( tf_handshake::DisplayLabel( y.answer ), "Zombie" ), "the Mode column text: Zombie (Mix) and an older server's Zombie" );
}

// P15dc.2: a Gun game server shows its order in the Mode column, the Mode filter "Team Deathmatch" still matches it
void TestGunGameOrderFilter( void )
{
	Model m;
	m.Found( "s:1", Info( "tactical-force" ), false, 1 );
	m.Found( "r:1", Info( "tactical-force" ), false, 1 );
	Answer sa = Ans( Gameplay::TeamDeathmatch, "0000000000000e01" );
	sa.deathmatchType = (int)tf_deathmatch_type::DeathmatchType::GunGame;
	sa.gungameOrder = (int)tf_gungame_order::Order::Sequential;
	m.Handshake( "s:1", true, sa, Verdict::Accepted );
	Answer ra = Ans( Gameplay::FreeForAll, "0000000000000e02" );
	ra.deathmatchType = (int)tf_deathmatch_type::DeathmatchType::GunGame;
	ra.gungameOrder = (int)tf_gungame_order::Order::Random;
	m.Handshake( "r:1", true, ra, Verdict::Accepted );
	const Row &s = *m.Find( "s:1" ), &r = *m.Find( "r:1" );
	Check( Model::Passes( s, "Team Deathmatch" ) && Model::Passes( r, "Free for all" ) && !Model::Passes( s, "Team Deathmatch (Gun game, Sequential)" ), "Passes: the Team Deathmatch filter matches a 'Gun game, Sequential' row; the label is not a filter value (P15dc.2)" );
	Check( !strcmp( tf_handshake::DisplayLabel( s.answer ), "Team Deathmatch (Gun game, Sequential)" ) && !strcmp( tf_handshake::DisplayLabel( r.answer ), "Free for all (Gun game, Random)" ), "the Mode column reads the order (P15dc.2)" );
}

// P15cz.3: a Gun game server shows its kind in the Mode column, the Mode filter "Team Deathmatch" still matches it
void TestDeathmatchTypeFilter( void )
{
	Model m;
	m.Found( "g:1", Info( "tactical-force" ), false, 1 );
	m.Found( "d:1", Info( "tactical-force" ), false, 1 );
	m.Found( "f:1", Info( "tactical-force" ), false, 1 );
	Answer ga = Ans( Gameplay::TeamDeathmatch, "0000000000000d01" );
	ga.deathmatchType = (int)tf_deathmatch_type::DeathmatchType::GunGame;
	m.Handshake( "g:1", true, ga, Verdict::Accepted );
	Answer da = Ans( Gameplay::TeamDeathmatch, "0000000000000d02" );
	da.deathmatchType = (int)tf_deathmatch_type::DeathmatchType::Default;
	m.Handshake( "d:1", true, da, Verdict::Accepted );
	Answer fa = Ans( Gameplay::FreeForAll, "0000000000000d03" );
	fa.deathmatchType = (int)tf_deathmatch_type::DeathmatchType::GunGame;
	m.Handshake( "f:1", true, fa, Verdict::Accepted );
	const Row &g = *m.Find( "g:1" ), &d = *m.Find( "d:1" ), &f = *m.Find( "f:1" );
	Check( Model::Passes( g, "Team Deathmatch" ) && Model::Passes( d, "Team Deathmatch" ) && Model::Passes( f, "Free for all" ) && !Model::Passes( g, "Free for all" ), "Passes: the Team Deathmatch filter matches a Gun game server too (P15cz.3)" );
	Check( !Model::Passes( g, "Team Deathmatch (Gun game)" ), "Passes: the label is not a filter value" );
	Check( !strcmp( tf_handshake::DisplayLabel( g.answer ), "Team Deathmatch (Gun game)" ) && !strcmp( tf_handshake::DisplayLabel( d.answer ), "Team Deathmatch" ) && !strcmp( tf_handshake::DisplayLabel( f.answer ), "Free for all (Gun game)" ), "the Mode column text: Gun game shows its kind, Default keeps today's label" );
}

void TestJoin( void )
{
	Model m;
	m.Found( "a:1", Info( "tactical-force" ), false, 1 );
	m.Handshake( "a:1", true, Ans( Gameplay::BombDefuse, "0000000000000b01" ), Verdict::Accepted );
	const Row listed = *m.Find( "a:1" );
	Answer same = Ans( Gameplay::BombDefuse, "0000000000000b01" );
	Check( CheckJoin( listed, true, same, Verdict::Accepted ) == JoinCheck::Join, "CheckJoin: the same answer joins" );
	Check( CheckJoin( listed, false, Answer(), Verdict::Malformed ) == JoinCheck::NoAnswer, "CheckJoin: no answer is NoAnswer" );
	Check( CheckJoin( listed, true, Ans( Gameplay::BombDefuse, "0000000000000b01", { 2, 0, 0 } ), Verdict::TooNew ) == JoinCheck::NotAccepted, "CheckJoin: a verdict of too new is NotAccepted" );
	Check( CheckJoin( listed, true, Ans( Gameplay::TeamDeathmatch, "0000000000000b01" ), Verdict::Accepted ) == JoinCheck::Changed, "CheckJoin: a changed game play is Changed" );
	Check( CheckJoin( listed, true, Ans( Gameplay::BombDefuse, "0000000000000b01", { 1, 0, 5 } ), Verdict::Accepted ) == JoinCheck::Changed, "CheckJoin: a changed version is Changed" );
	Row pending = listed;
	pending.state = RowState::Pending;
	Check( CheckJoin( pending, true, Ans( Gameplay::FreeForAll, "0000000000000b01" ), Verdict::Accepted ) == JoinCheck::Join, "CheckJoin: a row that was still Pending has nothing to compare with" );
	char t[200];
	Check( ChangeText( listed, Ans( Gameplay::TeamDeathmatch, "0000000000000b01" ), t, sizeof( t )) > 0 && !strcmp( t, "This server now plays Team Deathmatch (was Bomb defuse). Join anyway?" ), "ChangeText: only the game play" );
	Check( ChangeText( listed, Ans( Gameplay::BombDefuse, "0000000000000b01", { 1, 2, 0 } ), t, sizeof( t )) > 0 && !strcmp( t, "This server now runs Tactical Force 1.2.0 (was 1.0.0). Join anyway?" ), "ChangeText: only the version" );
	Check( ChangeText( listed, Ans( Gameplay::FreeForAll, "0000000000000b01", { 1, 2, 0 } ), t, sizeof( t )) > 0 && !strcmp( t, "This server now plays Free for all (was Bomb defuse) and runs Tactical Force 1.2.0 (was 1.0.0). Join anyway?" ), "ChangeText: both parts" );
	Check( ChangeText( listed, same, t, sizeof( t )) == 0 && t[0] == '\0' && ChangeText( listed, same, nullptr, 4 ) == 0, "ChangeText: nothing changed gives an empty text" );
	const tf_version::Range r = tf_version::BuildRange();
	Check( VersionReason( "2.0.0", Verdict::TooNew, r, t, sizeof( t )) > 0 && !strcmp( t, "Your version 2.0.0 is too new for this server (it accepts 1.2.0 to below 2.0.0)." ), "VersionReason: the too-new text" );
	Check( VersionReason( "0.9.0", Verdict::TooOld, r, t, sizeof( t )) > 0 && !strcmp( t, "Your version 0.9.0 is too old for this server (it accepts 1.2.0 to below 2.0.0)." )
		&& VersionReason( "1.2.0", Verdict::Accepted, r, t, sizeof( t )) == 0 && t[0] == '\0', "VersionReason: the too-old text, an empty text for an accepted verdict" );
	Check( tf_version::Check( "1.0.0", r ) == Verdict::TooOld && VersionReason( "1.0.0", Verdict::TooOld, r, t, sizeof( t )) > 0 && !strcmp( t, "Your version 1.0.0 is too old for this server (it accepts 1.2.0 to below 2.0.0)." ), "VersionReason: a 1.0.0 client (built before P15dc) gets the too-old text (P15dc.2)" );
}

void TestAddress( void )
{
	std::string s;
	Check( NormalizeAddress( "192.168.1.20", s ) && s == "192.168.1.20:27015", "NormalizeAddress: no port gets :27015" );
	Check( NormalizeAddress( " 10.0.0.1:27016 ", s ) && s == "10.0.0.1:27016" && NormalizeAddress( "host.example:27015", s ) && s == "host.example:27015", "NormalizeAddress: trimmed, a port is kept" );
	Check( NormalizeAddress( "[::1]", s ) && s == "[::1]:27015" && NormalizeAddress( "[::1]:27020", s ) && s == "[::1]:27020", "NormalizeAddress: IPv6 in brackets, with and without a port" );
	Check( !NormalizeAddress( "", s ) && !NormalizeAddress( "   ", s ) && !NormalizeAddress( "1.2.3.4 5", s ) && !NormalizeAddress( nullptr, s ) && !NormalizeAddress( "a\tb", s ), "NormalizeAddress: empty, blank, an inner space or tab and nullptr are refused" );
	Check( IsLanAddress( "192.168.1.20:27015" ) && IsLanAddress( "10.1.2.3:1" ) && IsLanAddress( "172.20.0.1:1" ) && IsLanAddress( "127.0.0.1:27015" ) && !IsLanAddress( "172.32.0.1:1" ) && !IsLanAddress( "8.8.8.8:27015" ) && !IsLanAddress( "host:1" ) && !IsLanAddress( nullptr ),
		"IsLanAddress: private ranges and loopback are LAN, public and names are not" );
	Check( !strcmp( kNoAnswerText, "This is not a Tactical Force server (no answer)." ) && !strcmp( kEmptyText, "No Tactical Force servers found" ), "texts: no answer and empty list" );
}

void TestPacing( void )
{
	using namespace tf_handshake;
	Check( TriesAllowed( false ) == 2 && TriesAllowed( true ) == 3, "pacing: 2 tries for an address, 3 for a server found alive" );
	Check( RetryDelay( 1, false ) == 0.0 && RetryDelay( 1, true ) == 0.0 && RetryDelay( 2, true ) == kBackoffKnownAlive && RetryDelay( 2, false ) == 0.0, "pacing: the extra try of a known-alive server waits the back-off, the others retry at once" );
	Check( kStartGap == 0.125 && 1.0 / kStartGap == 8.0 && kMinGapSameAddress == 1.2 && kMaxInFlight == 16, "pacing: 8 new addresses per second, 1.2 s between tries to one address, 16 in flight" );
	// the challenge bucket of the engine server (SV_RATELIMIT_CHALLENGE: 1 token per second per asking address, burst 5, one token per handshake): what one client address can have answered by one server
	double tokens = 5.0;
	int answered = 0;
	for( double t = 0.0; t < 10.0; t += kMinGapSameAddress )
	{
		tokens += kMinGapSameAddress * 1.0;
		if( tokens > 5.0 ) tokens = 5.0;
		if( tokens >= 1.0 ) { tokens -= 1.0; answered++; }	// a handshake costs one challenge token
	}
	Check( answered == 9, "pacing: one try every 1.2 s to one address never runs the server's challenge bucket dry (9 of 9 in 10 s)" );
}

void ServerListSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestFound();
	TestHandshake();
	TestDedupe();
	TestPasses();
	TestZombieTypeFilter();	// P15cr.5
	TestDeathmatchTypeFilter();	// P15cz.3
	TestGunGameOrderFilter();	// P15dc.2
	TestJoin();
	TestAddress();
	TestPacing();
	gEngfuncs.Con_Printf( "tf_server_list_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_ServerList_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_server_list_selftest", ServerListSelfTest_f );
}

#endif // TF_DEV_TESTS
