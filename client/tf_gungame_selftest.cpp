/*
tf_gungame_selftest.cpp - tf_gungame_selftest console command (Tactical Force P15cz.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure Gun game rules (game_shared/tf_gungame_rules.h, tf_deathmatch_type.h) and the time-out rules of Team Deathmatch and Free For All they rely on (R3, G9).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_deathmatch_type.h"
#include "tf_gungame_rules.h"
#include "tf_loadout_choice.h"
#include "tf_tdm_rules.h"
#include "tf_ffa_rules.h"
#include "tf_round_rules.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_magazines.h"
#include <math.h>
#include <string.h>
#include <limits>

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

namespace dt = tf_deathmatch_type;
namespace gg = tf_gungame_rules;
using dt::DeathmatchType;

void TestDeathmatchTypeWords( void )
{
	DeathmatchType t;
	Check( !strcmp( dt::Word( DeathmatchType::Default ), "default" ) && !strcmp( dt::Word( DeathmatchType::GunGame ), "gungame" ) && !*dt::Word( DeathmatchType::Count ), "DeathmatchType words" );
	Check( !strcmp( dt::Label( DeathmatchType::Default ), "Default" ) && !strcmp( dt::Label( DeathmatchType::GunGame ), "Gun game" ) && !*dt::Label( DeathmatchType::Count ), "DeathmatchType labels" );
	Check( dt::FromWord( "gungame", t ) && t == DeathmatchType::GunGame && dt::FromWord( "Gun game", t ) && t == DeathmatchType::GunGame && dt::FromWord( " GUNGAME ", t ) && t == DeathmatchType::GunGame
		&& dt::FromWord( "default", t ) && t == DeathmatchType::Default && dt::FromWord( "Default", t ) && t == DeathmatchType::Default, "FromWord: words and labels, letter case and spaces ignored" );
	bool ok = true;
	t = DeathmatchType::GunGame;
	ok = ok && !dt::FromWord( "", t ) && t == DeathmatchType::Default;
	t = DeathmatchType::GunGame;
	ok = ok && !dt::FromWord( nullptr, t ) && t == DeathmatchType::Default;
	t = DeathmatchType::GunGame;
	ok = ok && !dt::FromWord( "x", t ) && t == DeathmatchType::Default;
	t = DeathmatchType::GunGame;
	ok = ok && !dt::FromWord( "a-very-long-word-that-is-not-a-type", t ) && t == DeathmatchType::Default;
	Check( ok, "FromWord: empty, nullptr, an unknown and a too long text are false and leave Default" );
	Check( dt::FromSaved( "gungame" ) == DeathmatchType::GunGame && dt::FromSaved( nullptr ) == DeathmatchType::Default && dt::FromSaved( "bogus" ) == DeathmatchType::Default, "FromSaved: the saved word, else Default" );
	using tf_game_mode::Mode;
	bool applies = dt::AppliesTo( Mode::TeamDeathmatch ) && dt::AppliesTo( Mode::FreeForAll );
	for( Mode m : { Mode::Classic, Mode::BombDefuse, Mode::Elimination, Mode::VipAssassination, Mode::Zombie, Mode::HostageRescue } )
		applies = applies && !dt::AppliesTo( m );
	Check( applies, "AppliesTo: Team Deathmatch and Free For All only" );
}

// P15cz.3: Random
void TestDeathmatchTypeRandom( void )
{
	DeathmatchType t;
	Check( !strcmp( dt::Word( DeathmatchType::Random ), "random" ) && !strcmp( dt::Label( DeathmatchType::Random ), "Random" ) && (int)DeathmatchType::Random == 2 && (int)DeathmatchType::Count == 3, "Random: the word, the label, value 2" );
	Check( dt::FromWord( "random", t ) && t == DeathmatchType::Random && dt::FromWord( " RANDOM ", t ) && t == DeathmatchType::Random && dt::FromSaved( "Random" ) == DeathmatchType::Random, "Random: FromWord and FromSaved" );
	Check( dt::Resolve( DeathmatchType::Random, 0.0f ) == DeathmatchType::Default && dt::Resolve( DeathmatchType::Random, 0.49f ) == DeathmatchType::Default && dt::Resolve( DeathmatchType::Random, 0.5f ) == DeathmatchType::GunGame && dt::Resolve( DeathmatchType::Random, 0.99f ) == DeathmatchType::GunGame, "Resolve( Random ): below 0.5 Default, from 0.5 Gun game" );
	Check( dt::Resolve( DeathmatchType::Random, std::numeric_limits<float>::quiet_NaN()) == DeathmatchType::Default, "Resolve( Random ): a NaN roll is Default" );
	Check( dt::Resolve( DeathmatchType::Default, 0.9f ) == DeathmatchType::Default && dt::Resolve( DeathmatchType::GunGame, 0.1f ) == DeathmatchType::GunGame && dt::Resolve( DeathmatchType::Count, 0.9f ) == DeathmatchType::Default, "Resolve: Default and Gun game resolve to themselves, Count to Default" );
	int n[2] = { 0, 0 };
	for( int i = 0; i < 2000; i++ )
		n[(int)dt::Resolve( DeathmatchType::Random, ( i * 0.6180339887f ) - (int)( i * 0.6180339887f ))]++;
	Check( n[0] >= 900 && n[0] <= 1100 && n[1] >= 900 && n[1] <= 1100, "Resolve( Random ): 2000 rolls of a fixed sequence give 45 to 55 percent each" );
	char buf[48];
	Check( dt::DisplayLabel( "Team Deathmatch", DeathmatchType::GunGame, buf, sizeof( buf )) == 26 && !strcmp( buf, "Team Deathmatch (Gun game)" ), "DisplayLabel: Team Deathmatch (Gun game)" );
	Check( dt::DisplayLabel( "Free for all", DeathmatchType::Random, buf, sizeof( buf )) > 0 && !strcmp( buf, "Free for all (Random)" ), "DisplayLabel: Free for all (Random)" );
	Check( dt::DisplayLabel( "x", DeathmatchType::Count, buf, sizeof( buf )) == 0 && !buf[0] && dt::DisplayLabel( nullptr, DeathmatchType::Default, buf, sizeof( buf )) == 0 && dt::DisplayLabel( "x", DeathmatchType::Default, nullptr, 0 ) == 0 && dt::DisplayLabel( "Team Deathmatch", DeathmatchType::GunGame, buf, 8 ) == 0 && !buf[0], "DisplayLabel: Count, a null name, a null or small buffer give nothing" );
}

void TestGunGamePoolCoversCatalogue( void )
{
	int pool[gg::kMaxPool];
	const int n = gg::BuildPool( pool, gg::kMaxPool );
	int expect[gg::kMaxPool], en = 0;
	for( int i = 0; i < tf_loadout_choice::Count(); i++ )
	{
		const tf_loadout_choice::Choice &c = tf_loadout_choice::At( i );
		if( c.slot != tf_loadout_choice::Slot::Primary && c.slot != tf_loadout_choice::Slot::Secondary )
			continue;
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( c.classname );
		if( e && gg::PoolClass( e->weaponClass ) && en < gg::kMaxPool )
			expect[en++] = e->weaponId;
	}
	bool same = n == en && n > 0;
	for( int i = 0; same && i < n; i++ )
		same = pool[i] == expect[i];
	Check( same, "BuildPool: every Primary and Secondary gun row of the catalogue, in catalogue order" );
	bool noBad = true, magazines = true;
	for( int i = 0; i < n; i++ )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( pool[i] );
		noBad = noBad && e && e->weaponClass != tf_weapon_registry::WeaponClass::Shield && e->weaponClass != tf_weapon_registry::WeaponClass::Melee
			&& e->weaponClass != tf_weapon_registry::WeaponClass::Grenade && e->weaponClass != tf_weapon_registry::WeaponClass::Equipment && e->weaponClass != tf_weapon_registry::WeaponClass::Tool;
		magazines = magazines && e && tf_magazines::Find( e->classname );
	}
	Check( noBad, "BuildPool: never the shield, the knife, a grenade, the C4 or a tool" );
	Check( magazines, "BuildPool: every pool gun has a tf_magazines row (its carry limit needs it)" );
	bool absent = true;
	for( const char *name : { "weapon_ballisticshield", "weapon_knife", "weapon_m61", "weapon_flashbang", "weapon_c4" } )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( name );
		for( int i = 0; e && i < n; i++ )
			absent = absent && pool[i] != e->weaponId;
	}
	Check( absent, "BuildPool: the shield, knife, frag, flashbang and C4 are not in the pool" );
	int small[3];
	Check( gg::BuildPool( small, 3 ) == 3 && gg::BuildPool( nullptr, gg::kMaxPool ) == n, "BuildPool: the count is capped by max; a null out array only counts" );
	Check( gg::PoolSlot( tf_loadout_choice::Slot::Primary ) && gg::PoolSlot( tf_loadout_choice::Slot::Secondary ) && !gg::PoolSlot( tf_loadout_choice::Slot::Melee )
		&& !gg::PoolSlot( tf_loadout_choice::Slot::Explosive ) && !gg::PoolSlot( tf_loadout_choice::Slot::Flash ) && !gg::PoolSlot( tf_loadout_choice::Slot::Armor ), "PoolSlot: Primary and Secondary only" );
	using tf_weapon_registry::WeaponClass;
	Check( gg::PoolClass( WeaponClass::Pistol ) && gg::PoolClass( WeaponClass::Shotgun ) && gg::PoolClass( WeaponClass::Rifle ) && gg::PoolClass( WeaponClass::MarksmanRifle )
		&& gg::PoolClass( WeaponClass::SniperRifle ) && gg::PoolClass( WeaponClass::SubmachineGun ) && !gg::PoolClass( WeaponClass::Shield ) && !gg::PoolClass( WeaponClass::Melee )
		&& !gg::PoolClass( WeaponClass::Grenade ) && !gg::PoolClass( WeaponClass::Equipment ) && !gg::PoolClass( WeaponClass::Tool ), "PoolClass: the six gun classes only" );
}

void TestGunGameDraw( void )
{
	int pool[gg::kMaxPool];
	const int n = gg::BuildPool( pool, gg::kMaxPool );
	bool repeated = false, forced = false, seen[gg::kMaxPool] = {};
	int last = pool[0];
	for( int i = 0; i < 2000; i++ )
	{
		const float roll = (float)( ( i * 7919 ) % 10000 ) / 10000.0f;
		const int id = gg::Draw( pool, n, last, roll, forced );
		repeated = repeated || id == last || forced;
		for( int k = 0; k < n; k++ )
			if( pool[k] == id )
				seen[k] = true;
		last = id;
	}
	bool all = true;
	for( int k = 0; k < n; k++ )
		all = all && seen[k];
	Check( !repeated, "Draw: 2000 chained draws never repeat the last gun" );
	Check( all, "Draw: every pool gun appears" );
	int a[3] = { 10, 20, 30 };
	bool allFirst = gg::Draw( a, 3, 99, 0.0f, forced ) == 10 && !forced, allLast = gg::Draw( a, 3, 99, 0.999f, forced ) == 30 && !forced;
	Check( allFirst && allLast, "Draw: a last gun outside the pool draws uniformly over all n" );
	Check( gg::Draw( a, 3, 10, 0.0f, forced ) == 20 && gg::Draw( a, 3, 10, 0.99f, forced ) == 30 && gg::Draw( a, 3, 30, 0.99f, forced ) == 20 && gg::Draw( a, 3, 30, 0.0f, forced ) == 10, "Draw: the last gun is excluded at both ends" );
	int one[1] = { 42 };
	Check( gg::Draw( one, 1, 42, 0.5f, forced ) == 42 && forced, "Draw: a one-gun pool returns it with repeatForced" );
	Check( gg::Draw( one, 1, 7, 0.5f, forced ) == 42 && !forced, "Draw: a one-gun pool and another last gun is no repeat" );
	Check( gg::Draw( a, 0, 1, 0.5f, forced ) == -1 && gg::Draw( nullptr, 3, 1, 0.5f, forced ) == -1 && gg::Draw( a, -1, 1, 0.5f, forced ) == -1, "Draw: an empty pool gives -1" );
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( gg::Draw( a, 3, 99, nan, forced ) == 10 && gg::Draw( a, 3, 99, -1.0f, forced ) == 10 && gg::Draw( a, 3, 99, 1.0f, forced ) == 30 && gg::Draw( a, 3, 99, 7.0f, forced ) == 30, "Draw: NaN, negative, 1.0 and above stay in range" );
}

void TestGunGameJudge( void )
{
	gg::KillIn in = { true, true, false, true, 0, 100, false };
	gg::KillVerdict v = gg::Judge( in );
	Check( v.counts && v.reroll && !v.entersKnifeStage && !v.wins && v.why == gg::KillWhy::Counted, "Judge: a kill far below the limit counts and rerolls" );
	in.scoreBefore = 97;
	v = gg::Judge( in );
	Check( v.counts && v.reroll && !v.entersKnifeStage, "Judge: the kill to limit - 2 still rerolls" );
	in.scoreBefore = 98;
	v = gg::Judge( in );
	Check( v.counts && v.entersKnifeStage && !v.reroll && !v.wins, "Judge: the kill reaching limit - 1 enters the knife stage and does not reroll" );
	in.scoreBefore = 99;
	v = gg::Judge( in );
	Check( !v.counts && v.why == gg::KillWhy::NotKnifeAtStage && !v.reroll && !v.wins, "Judge: at limit - 1 a gun kill does not count (R1)" );
	in.knifeKill = true;
	v = gg::Judge( in );
	Check( v.counts && v.wins && !v.entersKnifeStage && !v.reroll && v.why == gg::KillWhy::Counted, "Judge: at limit - 1 a knife kill wins" );
	in.scoreBefore = 0;
	v = gg::Judge( in );
	Check( v.counts && v.reroll, "Judge: a knife kill far below the limit counts and rerolls like any kill" );
	in.knifeKill = false;
	in.live = false;
	v = gg::Judge( in );
	Check( !v.counts && v.why == gg::KillWhy::NotLive, "Judge: a kill outside the live match counts nothing" );
	in.live = true;
	in.killerIsOtherPlayer = false;
	v = gg::Judge( in );
	Check( !v.counts && v.why == gg::KillWhy::SelfOrWorld, "Judge: a suicide or world kill counts nothing" );
	in.killerIsOtherPlayer = true;
	in.teamKill = true;
	v = gg::Judge( in );
	Check( !v.counts && v.why == gg::KillWhy::TeamKill, "Judge: a team kill counts nothing" );
	in.teamKill = false;
	in.scorerAssigned = false;
	v = gg::Judge( in );
	Check( !v.counts && v.why == gg::KillWhy::Unassigned, "Judge: a scorer with no side counts nothing" );
	in.scorerAssigned = true;
	in.limit = 1;
	in.scoreBefore = 0;
	v = gg::Judge( in );
	Check( v.counts && v.entersKnifeStage && !v.wins, "Judge: limit 1 is clamped to 2 (the first kill enters the knife stage)" );
	in.limit = 0;
	in.scoreBefore = 1;
	in.knifeKill = true;
	v = gg::Judge( in );
	Check( v.counts && v.wins, "Judge: limit 0 is clamped to 2 (a knife kill at 1 wins)" );
	const char *names[] = { "counted", "not-live", "self-or-world", "team-kill", "unassigned", "not-knife-at-stage" };
	bool nm = true;
	for( int i = 0; i < 6; i++ )
		nm = nm && !strcmp( gg::KillWhyName( (gg::KillWhy)i ), names[i] );
	Check( nm && !*gg::KillWhyName( (gg::KillWhy)99 ), "KillWhyName: every value and an unknown one" );
}

void TestGunGameKnifeStage( void )
{
	Check( gg::KnifeStageScore( 100 ) == 99 && gg::KnifeStageScore( 30 ) == 29 && gg::KnifeStageScore( 2 ) == 1 && gg::KnifeStageScore( 1 ) == 1 && gg::KnifeStageScore( 0 ) == 1 && gg::KnifeStageScore( -5 ) == 1, "KnifeStageScore: limit - 1, clamped to 1 for limits below 2" );
	Check( !gg::InKnifeStage( 0, 100 ) && !gg::InKnifeStage( 98, 100 ) && gg::InKnifeStage( 99, 100 ) && gg::InKnifeStage( 100, 100 ) && gg::InKnifeStage( 150, 100 ), "InKnifeStage: at limit - 1 and above only" );
	Check( gg::InKnifeStage( 1, 0 ) && !gg::InKnifeStage( 0, 1 ), "InKnifeStage: a limit below 2 is clamped" );
}

void TestGunGameTimeout( void )
{
	namespace tdm = tf_tdm_rules;
	using tf_teams::Team;
	using tf_round_rules::Winner;
	tdm::Decision d = tdm::Decide( tdm::MatchScore{ 10, 10, Team::SpecialForce }, 100, true );
	Check( d.winner == Winner::SpecialForce && d.why == tdm::Why::TimeFirstKill, "TDM time-out: equal scores go to the team of the first counting kill (R3)" );
	d = tdm::Decide( tdm::MatchScore{ 0, 0, Team::Unassigned }, 100, true );
	Check( d.winner == Winner::Draw && d.why == tdm::Why::TimeDraw, "TDM time-out: no kill at all is the plain draw" );
	d = tdm::Decide( tdm::MatchScore{ 12, 9, Team::SpecialForce }, 100, true );
	Check( d.winner == Winner::Rebel && d.why == tdm::Why::TimeScore, "TDM time-out: the higher score wins" );
	d = tdm::Decide( tdm::MatchScore{ 99, 5, Team::Rebel }, 100, false );
	Check( d.winner == Winner::None, "TDM: a team at limit - 1 has not won (only a knife kill reaches the limit)" );
	namespace ffa = tf_ffa_rules;
	ffa::PlayerScore s[2] = { { 1, 7, 9 }, { 2, 7, 4 } };
	ffa::Decision f = ffa::Decide( s, 2, 30, true );
	Check( f.winner == Winner::Player && f.slot == 2 && f.why == ffa::Why::TimeFirstReach, "FFA time-out: equal frags go to the player who reached them first (G9)" );
	s[0].frags = 8;
	f = ffa::Decide( s, 2, 30, true );
	Check( f.winner == Winner::Player && f.slot == 1 && f.why == ffa::Why::TimeScore, "FFA time-out: the higher score wins" );
	s[0].frags = 29;
	f = ffa::Decide( s, 2, 30, false );
	Check( f.winner == Winner::None, "FFA: a player at limit - 1 has not won" );
}

void TestGunGamePickupRefused( void )
{
	const char *refused[] = { "weaponbox", "armoury_entity", "weapon_ak47", "weapon_knife", "weapon_", "item_kevlar", "item_assaultsuit", "item_battery" };
	const char *allowed[] = { "item_healthkit", "ammo_556nato", "", "weapo", "weaponbox2", "item_kevlar2", "item_antidote", "armoury" };
	bool r = true, a = true;
	for( const char *w : refused )
		r = r && gg::PickupRefused( w );
	for( const char *w : allowed )
		a = a && !gg::PickupRefused( w );
	Check( r, "PickupRefused: weaponbox, armoury_entity, every weapon_*, the three armour items are refused" );
	Check( a, "PickupRefused: health kit, ammo entities, empty and look-alike names are allowed" );
	Check( !gg::PickupRefused( nullptr ), "PickupRefused: nullptr is allowed" );
}

void TestGunGameTexts( void )	// P15cz.5
{
	char b[64];
	int n = gg::RollText( "AUG A3", b, sizeof( b ));
	Check( n == 18 && !strcmp( b, "New weapon: AUG A3" ), "RollText: New weapon: <display name>" );
	Check( gg::RollText( nullptr, b, sizeof( b )) == 0 && !*b && gg::RollText( "", b, sizeof( b )) == 0 && !*b, "RollText: nullptr and an empty name give an empty text" );
	char small[8];
	n = gg::RollText( "AUG A3", small, sizeof( small ));
	Check( n == 7 && small[7] == 0 && !strcmp( small, "New wea" ), "RollText: a small buffer is cut and ends with a terminator" );
	Check( gg::RollText( "AUG A3", nullptr, 10 ) == 0 && gg::RollText( "AUG A3", b, 0 ) == 0, "RollText: no buffer, size 0" );
	Check( !strcmp( gg::KnifeText(), "Knife only: one kill to win" ), "KnifeText: the centre line" );
	n = gg::KnifeNote( "Rebel", b, sizeof( b ));
	Check( !strcmp( b, "Rebel is on the knife" ) && n == 21, "KnifeNote: <subject> is on the knife" );
	Check( gg::KnifeNote( nullptr, b, sizeof( b )) == 0 && !*b && gg::KnifeNote( "", b, sizeof( b )) == 0, "KnifeNote: nullptr and empty give an empty text" );
	gg::KnifeNote( "Special Force", small, sizeof( small ));
	Check( small[7] == 0 && strlen( small ) == 7, "KnifeNote: a small buffer is cut" );
}

void GunGameSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestDeathmatchTypeWords();
	TestDeathmatchTypeRandom();	// P15cz.3
	TestGunGamePoolCoversCatalogue();
	TestGunGameDraw();
	TestGunGameJudge();
	TestGunGameKnifeStage();
	TestGunGameTimeout();
	TestGunGamePickupRefused();
	TestGunGameTexts();	// P15cz.5
	gEngfuncs.Con_Printf( "tf_gungame_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_GunGame_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_gungame_selftest", GunGameSelfTest_f );
}

#endif // TF_DEV_TESTS
