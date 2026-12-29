/*
tf_survivor_selftest.cpp - tf_survivor_selftest console command (Tactical Force P15cr.4)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure rules of the Zombie type (game_shared/tf_zombie_type.h) and of the Survivor round (game_shared/tf_survivor_rules.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_zombie_type.h"
#include "tf_survivor_rules.h"
#include "tf_zombie_rules.h"
#include "tf_round_rules.h"
#include <limits>
#include <string.h>

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

using tf_zombie_type::ZombieType;
using tf_zombie_type::RoundKind;
using tf_round_rules::Winner;
using tf_round_rules::Why;
namespace tzt = tf_zombie_type;
namespace sr = tf_survivor_rules;

bool Is( const tf_round_rules::Decision &d, Winner w, Why y ) { return d.winner == w && d.why == y; }

void TestZombieTypeWords( void )
{
	Check( !strcmp( tzt::Word( ZombieType::Classic ), "classic" ) && !strcmp( tzt::Word( ZombieType::Survivor ), "survivor" ) && !strcmp( tzt::Word( ZombieType::Mix ), "mix" ) && !strcmp( tzt::Word( ZombieType::Count ), "" ), "ZombieType words: classic, survivor, mix, '' for Count" );
	Check( !strcmp( tzt::Label( ZombieType::Classic ), "Classic" ) && !strcmp( tzt::Label( ZombieType::Survivor ), "Survivor" ) && !strcmp( tzt::Label( ZombieType::Mix ), "Mix" ) && !strcmp( tzt::Label( ZombieType::Count ), "" ), "ZombieType labels: Classic, Survivor, Mix, '' for Count" );
	ZombieType t = ZombieType::Classic;
	Check( tzt::FromWord( "Survivor", t ) && t == ZombieType::Survivor, "FromWord( Survivor ) is Survivor" );
	Check( tzt::FromWord( " MIX ", t ) && t == ZombieType::Mix, "FromWord( ' MIX ' ): letter case and spaces ignored" );
	Check( tzt::FromWord( "classic", t ) && t == ZombieType::Classic, "FromWord( classic )" );
	Check( tzt::FromWord( "S u r v i v o r", t ) && t == ZombieType::Survivor, "FromWord: spaces inside are ignored" );
	t = ZombieType::Mix;
	Check( !tzt::FromWord( "x", t ) && t == ZombieType::Classic, "FromWord( x ) is false and the out value Classic" );
	t = ZombieType::Mix;
	Check( !tzt::FromWord( nullptr, t ) && t == ZombieType::Classic, "FromWord( nullptr ) is false and Classic" );
	t = ZombieType::Mix;
	Check( !tzt::FromWord( "", t ) && t == ZombieType::Classic, "FromWord( '' ) is false and Classic" );
	t = ZombieType::Mix;
	Check( !tzt::FromWord( "survivorsurvivorsurvivorsurvivor", t ) && t == ZombieType::Classic, "FromWord: a text longer than any word is false" );
	Check( tzt::FromSaved( "mix" ) == ZombieType::Mix && tzt::FromSaved( "garbage" ) == tzt::kDefaultType && tzt::FromSaved( nullptr ) == ZombieType::Classic, "FromSaved: a word, else Classic" );
	char buf[32];
	const int n = tzt::DisplayLabel( ZombieType::Survivor, buf, sizeof( buf ));
	Check( n == 17 && !strcmp( buf, "Zombie (Survivor)" ), "DisplayLabel( Survivor ) = 'Zombie (Survivor)'" );
	Check( tzt::DisplayLabel( ZombieType::Classic, buf, sizeof( buf )) == 16 && !strcmp( buf, "Zombie (Classic)" ) && tzt::DisplayLabel( ZombieType::Mix, buf, sizeof( buf )) == 12 && !strcmp( buf, "Zombie (Mix)" ), "DisplayLabel: Classic and Mix" );
	Check( tzt::DisplayLabel( ZombieType::Count, buf, sizeof( buf )) == 0 && buf[0] == 0 && tzt::DisplayLabel( ZombieType::Mix, nullptr, 8 ) == 0 && tzt::DisplayLabel( ZombieType::Mix, buf, 0 ) == 0, "DisplayLabel: Count and a bad buffer give 0" );
	char tiny[6];
	tzt::DisplayLabel( ZombieType::Survivor, tiny, sizeof( tiny ));
	Check( tiny[5] == 0 && !strncmp( tiny, "Zombi", 5 ), "DisplayLabel: a small buffer is truncated and terminated" );
}

void TestRoundKindFor( void )
{
	Check( tzt::RoundKindFor( ZombieType::Classic, 0.9f ) == RoundKind::Classic && tzt::RoundKindFor( ZombieType::Classic, 0.0f ) == RoundKind::Classic, "RoundKindFor: Classic is always Classic" );
	Check( tzt::RoundKindFor( ZombieType::Survivor, 0.0f ) == RoundKind::Survivor && tzt::RoundKindFor( ZombieType::Survivor, 0.99f ) == RoundKind::Survivor, "RoundKindFor: Survivor is always Survivor" );
	Check( tzt::RoundKindFor( ZombieType::Mix, 0.0f ) == RoundKind::Classic && tzt::RoundKindFor( ZombieType::Mix, 0.33f ) == RoundKind::Classic, "RoundKindFor: Mix below 1/3 is Classic (P15cs.5)" );
	Check( tzt::RoundKindFor( ZombieType::Mix, 0.34f ) == RoundKind::Survivor && tzt::RoundKindFor( ZombieType::Mix, 0.66f ) == RoundKind::Survivor, "RoundKindFor: Mix from 1/3 to 2/3 is Survivor" );
	Check( tzt::RoundKindFor( ZombieType::Mix, 0.67f ) == RoundKind::Nemesis && tzt::RoundKindFor( ZombieType::Mix, 0.99f ) == RoundKind::Nemesis, "RoundKindFor: Mix from 2/3 is Nemesis" );
	Check( tzt::RoundKindFor( ZombieType::Mix, std::numeric_limits<float>::quiet_NaN()) == RoundKind::Classic, "RoundKindFor: a NaN roll is Classic" );
	Check( tzt::RoundKindFor( ZombieType::Count, 0.9f ) == RoundKind::Classic, "RoundKindFor: Count is Classic" );
	int survivors = 0, nemeses = 0, classics = 0;
	unsigned seed = 12345u;
	for( int i = 0; i < 1000; i++ )
	{
		seed = seed * 1664525u + 1013904223u;
		const float roll = (float)( seed >> 8 ) / 16777216.0f;
		const RoundKind k = tzt::RoundKindFor( ZombieType::Mix, roll );
		survivors += k == RoundKind::Survivor ? 1 : 0;
		nemeses += k == RoundKind::Nemesis ? 1 : 0;
		classics += k == RoundKind::Classic ? 1 : 0;
	}
	Check( survivors >= 300 && survivors <= 370 && nemeses >= 300 && nemeses <= 370 && classics >= 300 && classics <= 370, "RoundKindFor: 1000 Mix rolls give each of the three kinds 30 to 37 %" );
	Check( !strcmp( tzt::RoundKindWord( RoundKind::Classic ), "classic" ) && !strcmp( tzt::RoundKindWord( RoundKind::Survivor ), "survivor" ), "RoundKindWord" );
	Check( !strcmp( tzt::RoundAnnounce( RoundKind::Classic ), "Classic round" ) && !strcmp( tzt::RoundAnnounce( RoundKind::Survivor ), "Survivor round" ), "RoundAnnounce" );
}

void TestSurvivorCount( void )
{
	Check( sr::SurvivorCount( 0 ) == 0 && sr::SurvivorCount( 1 ) == 0, "SurvivorCount: 0 and 1 living give 0" );
	Check( sr::SurvivorCount( 2 ) == 1 && sr::SurvivorCount( 8 ) == 1, "SurvivorCount: 2 and 8 give 1" );
	Check( sr::SurvivorCount( 9 ) == 2 && sr::SurvivorCount( 15 ) == 2, "SurvivorCount: 9 and 15 give 2" );
	Check( sr::SurvivorCount( 16 ) == 3 && sr::SurvivorCount( 29 ) == 3, "SurvivorCount: 16 and 29 give 3" );
	Check( sr::SurvivorCount( 30 ) == 4 && sr::SurvivorCount( 32 ) == 4, "SurvivorCount: 30 and 32 give 4" );
	bool same = true;
	for( int n = 0; n <= 40; n++ )
		same = same && sr::SurvivorCount( n ) == tf_zombie_rules::FirstZombieCount( n );
	Check( same, "SurvivorCount equals the first-zombie count for 0 to 40 players" );
}

void TestPickSurvivors( void )
{
	const int cand[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	const float rolls[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int out[4] = { 0, 0, 0, 0 };
	Check( sr::PickSurvivors( cand, 8, 1, nullptr, 0, rolls, out ) == 1 && out[0] == 1, "PickSurvivors: one survivor from 8" );
	int prev[1] = { 1 };
	Check( sr::PickSurvivors( cand, 8, 1, prev, 1, rolls, out ) == 1 && out[0] != 1, "PickSurvivors: the previous round's survivor is skipped while enough others remain" );
	const int two[2] = { 3, 4 };
	int prev2[1] = { 3 };
	Check( sr::PickSurvivors( two, 2, 1, prev2, 1, rolls, out ) == 1 && out[0] == 4, "PickSurvivors: 2 players give 1 survivor and the previous one stays out" );
	int prev3[2] = { 3, 4 };
	Check( sr::PickSurvivors( two, 2, 1, prev3, 2, rolls, out ) == 1 && ( out[0] == 3 || out[0] == 4 ), "PickSurvivors: the previous survivors are used when too few others remain" );
	const float spread[4] = { 0.1f, 0.5f, 0.9f, 0.3f };
	const int n = sr::PickSurvivors( cand, 8, 4, nullptr, 0, spread, out );
	bool unique = n == 4;
	for( int i = 0; i < n; i++ )
		for( int j = i + 1; j < n; j++ )
			unique = unique && out[i] != out[j];
	Check( unique, "PickSurvivors: four survivors, no repeats" );
	Check( sr::PickSurvivors( cand, 0, 1, nullptr, 0, rolls, out ) == 0 && sr::PickSurvivors( nullptr, 3, 1, nullptr, 0, rolls, out ) == 0, "PickSurvivors: no candidates or a null list give 0" );
}

void TestSurvivorDecide( void )
{
	using tf_zombie_rules::ZombieCounts;
	// ZombieCounts { humans, humansAlive, zombies, zombiesAlive, selected }
	Check( Is( sr::Decide( ZombieCounts{ 1, 0, 8, 8, true }, false ), Winner::Rebel, Why::SurvivorsKilled ), "Decide: picked and no survivor alive -> Zombie / survivors-killed" );
	Check( Is( sr::Decide( ZombieCounts{ 2, 1, 7, 0, true }, false ), Winner::SpecialForce, Why::ZombiesEliminated ), "Decide: picked and no zombie alive -> Human / zombies-eliminated" );
	Check( Is( sr::Decide( ZombieCounts{ 2, 1, 7, 3, true }, true ), Winner::SpecialForce, Why::TimeUp ), "Decide: the clock out with a survivor alive -> Human / time-up" );
	Check( sr::Decide( ZombieCounts{ 2, 1, 7, 3, true }, false ).winner == Winner::None, "Decide: both sides alive and time left -> no decision" );
	Check( Is( sr::Decide( ZombieCounts{ 1, 0, 0, 0, true }, false ), Winner::Rebel, Why::SurvivorsKilled ), "Decide: nobody alive after the pick -> the survivors count first" );
	bool same = true;
	const bool flags[2] = { false, true };
	for( int h = 0; h <= 2; h++ )
		for( int ha = 0; ha <= h; ha++ )
			for( int z = 0; z <= 2; z++ )
				for( int za = 0; za <= z; za++ )
					for( int c = 0; c < 2; c++ )
					{
						const ZombieCounts zc = { h, ha, z, za, false };
						const tf_round_rules::Decision a = sr::Decide( zc, flags[c] ), b = tf_zombie_rules::DecideZombie( zc, flags[c] );
						same = same && a.winner == b.winner && a.why == b.why;
					}
	Check( same, "Decide: before the pick every row equals DecideZombie" );
	Check( !strcmp( tf_round_rules::WhyName( Why::SurvivorsKilled ), "survivors-killed" ), "WhyName( SurvivorsKilled ) is survivors-killed" );
	Check( (int)Why::SurvivorsKilled > (int)Why::HostagesDead, "SurvivorsKilled is appended after the older reasons" );
}

void TestSurvivorDamageRules( void )
{
	const int Z = tf_zombie_rules::kZombieTeam, H = tf_zombie_rules::kHumanTeam;
	Check( !sr::InfectsOnHit( RoundKind::Survivor, true, true, true ), "InfectsOnHit: a Survivor round never infects" );
	Check( sr::InfectsOnHit( RoundKind::Classic, true, true, true ) && !sr::InfectsOnHit( RoundKind::Classic, false, true, true ) && !sr::InfectsOnHit( RoundKind::Classic, true, false, true ) && !sr::InfectsOnHit( RoundKind::Classic, true, true, false ), "InfectsOnHit: Classic answers as tf_zombie_rules" );
	Check( sr::SidesMayHurt( RoundKind::Survivor, Z, H, false ), "SidesMayHurt: in a Survivor round a zombie may hurt a human" );
	Check( !sr::SidesMayHurt( RoundKind::Survivor, Z, Z, false ) && !sr::SidesMayHurt( RoundKind::Survivor, H, H, false ), "SidesMayHurt: the same side never hurts" );
	Check( sr::SidesMayHurt( RoundKind::Survivor, H, Z, false ) && sr::SidesMayHurt( RoundKind::Survivor, Z, Z, true ), "SidesMayHurt: a human may hurt a zombie, self damage is allowed" );
	bool same = true;
	for( int a = 0; a <= 3; a++ )
		for( int v = 0; v <= 3; v++ )
			for( int s = 0; s < 2; s++ )
				same = same && sr::SidesMayHurt( RoundKind::Classic, a, v, s != 0 ) == tf_zombie_rules::SidesMayHurt( a, v, s != 0 );
	Check( same, "SidesMayHurt: Classic answers equal tf_zombie_rules for every team pair" );
}

void TestKeptReserve( void )
{
	Check( sr::KeptReserve( 60, 30, true ) == 60, "KeptReserve: an unlimited reserve keeps the current value when a reload would lower it" );
	Check( sr::KeptReserve( 60, 30, false ) == 30, "KeptReserve: a limited reserve goes down" );
	Check( sr::KeptReserve( 60, 90, true ) == 90, "KeptReserve: an unlimited reserve may still go up (a pick-up)" );
	Check( sr::KeptReserve( 0, 0, true ) == 0, "KeptReserve: 0 stays 0 (the floor is the server's)" );
	Check( sr::UnlimitedReserve( "1" ) && !sr::UnlimitedReserve( "0" ) && !sr::UnlimitedReserve( "" ) && !sr::UnlimitedReserve( nullptr ) && !sr::UnlimitedReserve( "11" ) && !sr::UnlimitedReserve( "1s" ), "UnlimitedReserve: only the value 1" );
	Check( sr::ReserveFloor( 31 ) == 31 && sr::ReserveFloor( 0 ) == 1 && sr::ReserveFloor( -4 ) == 1 && sr::ReserveFloor( 1 ) == 1, "ReserveFloor: max( full load, 1 )" );
	Check( !strcmp( sr::kUnlimitedPhysKey, "tfsv" ), "the unlimited-reserve physics key is tfsv" );
}

void TestSurvivorTexts( void )
{
	char buf[64];
	Check( sr::CentreText( 1, 7, RoundKind::Survivor, buf, sizeof( buf )) > 0 && !strcmp( buf, "Survivors are chosen in 7" ), "CentreText: the Survivor countdown reads 'Survivors are chosen in N'" );
	Check( sr::CentreText( 1, 7, RoundKind::Classic, buf, sizeof( buf )) > 0 && !strcmp( buf, "Zombies appear in 7" ), "CentreText: the Classic countdown is unchanged" );
	Check( sr::CentreText( 2, 0, RoundKind::Survivor, buf, sizeof( buf )) > 0 && !strcmp( buf, "Waiting for players" ), "CentreText: the wait text is the same in both kinds" );
	Check( sr::CentreText( 3, 0, RoundKind::Survivor, buf, sizeof( buf )) == 0 && buf[0] == 0, "CentreText: no text after the pick" );
	Check( sr::CentreText( 1, 0, RoundKind::Survivor, buf, sizeof( buf )) == 0, "CentreText: no text with 0 seconds left" );
	Check( sr::CentreText( 1, 7, RoundKind::Survivor, nullptr, 8 ) == 0, "CentreText: a null buffer gives 0" );
	Check( !strcmp( sr::MixLine( true, 1, RoundKind::Survivor ), "Survivor round" ) && !strcmp( sr::MixLine( true, 2, RoundKind::Classic ), "Classic round" ), "MixLine: a Mix match names the round during the countdown and the wait" );
	Check( sr::MixLine( false, 1, RoundKind::Survivor ) == nullptr && sr::MixLine( true, 3, RoundKind::Survivor ) == nullptr && sr::MixLine( true, 0, RoundKind::Classic ) == nullptr, "MixLine: nothing outside a Mix match or outside phase 1 and 2" );
	Check( !strcmp( sr::PickText( RoundKind::Survivor, true, true ), "You are a ZOMBIE" ) && !strcmp( sr::PickText( RoundKind::Survivor, false, true ), "You are a SURVIVOR" ), "PickText: ZOMBIE or SURVIVOR in a Survivor round" );
	Check( sr::PickText( RoundKind::Classic, true, true ) == nullptr && sr::PickText( RoundKind::Survivor, false, false ) == nullptr, "PickText: nothing in a Classic round or for a player who is not alive" );
	Check( !strcmp( sr::SideLabel( 1, RoundKind::Survivor ), "Zombie" ) && !strcmp( sr::SideLabel( 2, RoundKind::Survivor ), "Survivor" ) && !strcmp( sr::SideLabel( 2, RoundKind::Classic ), "Human" ) && !strcmp( sr::SideLabel( 1, RoundKind::Classic ), "Zombie" ) && !strcmp( sr::SideLabel( 0, RoundKind::Survivor ), "" ), "SideLabel: Zombie, Survivor (Classic: Human), '' for no side" );
	Check( !strcmp( sr::KillIcon( true ), "zombie_infect" ) && sr::KillIcon( false ) == nullptr, "KillIcon: the zombie hand for a zombie's kill, else nothing" );
	Check( sr::kPickTextSeconds == 3.0f, "the pick text lasts 3 s" );
}

void SurvivorSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestZombieTypeWords();
	TestRoundKindFor();
	TestSurvivorCount();
	TestPickSurvivors();
	TestSurvivorDecide();
	TestSurvivorDamageRules();
	TestKeptReserve();
	TestSurvivorTexts();
	gEngfuncs.Con_Printf( "tf_survivor_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Survivor_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_survivor_selftest", SurvivorSelfTest_f );
}

#endif // TF_DEV_TESTS
