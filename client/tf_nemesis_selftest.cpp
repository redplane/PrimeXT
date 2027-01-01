/*
tf_nemesis_selftest.cpp - tf_nemesis_selftest console command (Tactical Force P15cs.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the Nemesis round: the Zombie type and round kind (game_shared/tf_zombie_type.h), the Nemesis class row (tf_zombie_class.h), the heal cap (tf_zombie_rules.h), the pure rules
(tf_nemesis_rules.h and the dispatchers of tf_survivor_rules.h), the 80 % shove (tf_knockback.h) and the five-cell health field (hud_panels.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_zombie_type.h"
#include "tf_nemesis_rules.h"
#include "tf_survivor_rules.h"
#include "tf_zombie_rules.h"
#include "tf_zombie_class.h"
#include "tf_round_rules.h"
#include "tf_knockback.h"
#include "tf_map_vote.h"
#include "hud_panels.h"
#include "weapons/tf_speed.h"
#include <limits>
#include <math.h>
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
namespace nr = tf_nemesis_rules;
namespace sr = tf_survivor_rules;
namespace zc = tf_zombie_class;
namespace zr = tf_zombie_rules;

bool Is( const tf_round_rules::Decision &d, Winner w, Why y ) { return d.winner == w && d.why == y; }
bool NearF( float a, float b, float eps = 0.05f ) { return fabsf( a - b ) <= eps; }

void TestNemesisType( void )
{
	Check( !strcmp( tzt::Word( ZombieType::Nemesis ), "nemesis" ) && !strcmp( tzt::Label( ZombieType::Nemesis ), "Nemesis" ), "ZombieType: the word nemesis and the label Nemesis" );
	Check( (int)ZombieType::Classic == 0 && (int)ZombieType::Survivor == 1 && (int)ZombieType::Nemesis == 2 && (int)ZombieType::Mix == 3 && (int)ZombieType::Count == 4, "ZombieType: Classic 0, Survivor 1, Nemesis 2, Mix 3, four in all" );
	Check( !strcmp( tzt::Word( ZombieType::Mix ), "mix" ) && !strcmp( tzt::Word( ZombieType::Count ), "" ) && !strcmp( tzt::Label( ZombieType::Count ), "" ), "ZombieType: Mix keeps its word, Count has none" );
	ZombieType t = ZombieType::Classic;
	Check( tzt::FromWord( "Nemesis", t ) && t == ZombieType::Nemesis && tzt::FromWord( " NEMESIS ", t ) && t == ZombieType::Nemesis && tzt::FromSaved( "nemesis" ) == ZombieType::Nemesis, "FromWord / FromSaved: nemesis, letter case and spaces ignored" );
	Check( tzt::FromWord( "mix", t ) && t == ZombieType::Mix, "FromWord( mix ) is Mix" );
	char buf[32];
	Check( tzt::DisplayLabel( ZombieType::Nemesis, buf, sizeof( buf )) == 16 && !strcmp( buf, "Zombie (Nemesis)" ), "DisplayLabel( Nemesis ) = 'Zombie (Nemesis)'" );
	Check( tzt::RoundKindFor( ZombieType::Nemesis, 0.0f ) == RoundKind::Nemesis && tzt::RoundKindFor( ZombieType::Nemesis, 0.99f ) == RoundKind::Nemesis && tzt::RoundKindFor( ZombieType::Nemesis, std::numeric_limits<float>::quiet_NaN()) == RoundKind::Nemesis, "RoundKindFor: Nemesis is always a Nemesis round" );
	Check( tzt::RoundKindFor( ZombieType::Mix, 0.2f ) == RoundKind::Classic && tzt::RoundKindFor( ZombieType::Mix, 0.5f ) == RoundKind::Survivor && tzt::RoundKindFor( ZombieType::Mix, 0.7f ) == RoundKind::Nemesis, "RoundKindFor: Mix rolls Classic / Survivor / Nemesis in thirds (P15cs.5)" );
	Check( !strcmp( tzt::RoundKindWord( RoundKind::Nemesis ), "nemesis" ) && !strcmp( tzt::RoundAnnounce( RoundKind::Nemesis ), "Nemesis round" ) && !strcmp( tzt::RoundKindWord( RoundKind::Survivor ), "survivor" ) && !strcmp( tzt::RoundAnnounce( RoundKind::Classic ), "Classic round" ), "RoundKindWord / RoundAnnounce: nemesis, Nemesis round" );
	Check( tf_map_vote::kZombieKinds == (int)ZombieType::Count && tf_map_vote::kZombieKinds == 4 && tf_map_vote::kMaxPlayStageOptions == tf_map_vote::kMaxPlayOptions + 4 + 2 * tf_map_vote::kDeathmatchKinds + tf_map_vote::kMaxOrderRows * tf_map_vote::kGunGameOrders, "the vote offers one kind tile per type (4)" );
}

void TestNemesisClassRow( void )
{
	int n = 0;
	const zc::Def *t = zc::Table( n );
	const zc::Def *nem = zc::Find( zc::ClassId::Nemesis ), *cl = zc::Find( zc::ClassId::Classic );
	Check( n == 2 && (int)zc::ClassId::Count == 2 && nem == &t[1] && cl == &t[0], "class table: Classic then Nemesis" );
	Check( nem && !strcmp( nem->name, "Nemesis" ) && !strcmp( nem->code, "zombie-classic" ) && !strcmp( nem->modelKey, "zombie" ) && !strcmp( nem->handModel, cl->handModel ), "Nemesis row: the Classic zombie's code, player model and hand" );
	Check( nem->health == 10000 && nem->firstBonusPerPlayer == 0 && nem->firstHealthMax == 10000, "Nemesis row: 10000 HP, no first-zombie bonus" );
	Check( NearF( nem->runSpeed, 250.0f ) && NearF( nem->walkSpeed, 68.75f ) && NearF( nem->crouchFactor, tf_speed::kGhostCrouchFactor ), "Nemesis row: run 250, walk 68.75, crouch +10 %" );
	Check( nem->heal.delay == 3.0f && nem->heal.period == 3.0f && nem->heal.amount == 300 && nem->heal.capPercent == 75 && cl->heal.capPercent == 50, "Nemesis row: heal 300 every 3 s up to 75 % (Classic 50 %)" );
	Check( nem->skill.kind == zc::SkillKind::Sprint && NearF( nem->skill.speed, 275.0f ) && nem->skill.duration == 10.0f && nem->skill.cooldown == 20.0f && nem->skill.healthCost == 0, "Nemesis row: the free sprint, 275 u/s, 10 s, 20 s cooldown" );
	Check( !strcmp( nem->physKey, "2" ) && !strcmp( nem->physKeySkill, "2s" ) && !strcmp( cl->physKey, "1" ), "Nemesis row: physics key 2 / 2s" );
	Check( nem->handDamageScale == 2.0f && NearF( nem->shoveScale, 0.8f ) && !nem->staggers && !nem->infects && NearF( nem->skillGravity, 0.8f ), "Nemesis row: double hand, 80 % shove, no stagger, no infection, gravity 0.8 in the skill" );
	Check( cl->handDamageScale == 1.0f && cl->shoveScale == 1.0f && cl->staggers && cl->infects && cl->skillGravity == 1.0f, "Classic row: the new fields are neutral" );
	bool skill = true;
	const zc::Def *a = zc::FromPhysKey( "2", skill );
	Check( a == nem && !skill, "FromPhysKey( 2 ) is the Nemesis, not in the skill" );
	a = zc::FromPhysKey( "2s", skill );
	Check( a == nem && skill, "FromPhysKey( 2s ) is the Nemesis in the skill" );
	a = zc::FromPhysKey( "1s", skill );
	Check( a == cl && skill && zc::FromPhysKey( "3", skill ) == nullptr && zc::FromPhysKey( "0", skill ) == nullptr && zc::FromPhysKey( nullptr, skill ) == nullptr, "FromPhysKey: Classic keys unchanged, 3, 0 and nullptr are none" );
	Check( !strcmp( zc::HandModelFor( "2" ), cl->handModel ) && !strcmp( zc::HandModelFor( "2s" ), cl->handModel ) && zc::HandModelFor( "0" ) == nullptr, "HandModelFor( 2 ) is the Classic hand model" );
	Check( NearF( zc::GravityFactorFromPhysKey( "2s" ), 0.8f ) && zc::GravityFactorFromPhysKey( "2" ) == 1.0f && zc::GravityFactorFromPhysKey( "1s" ) == 1.0f && zc::GravityFactorFromPhysKey( nullptr ) == 1.0f && zc::GravityFactorFromPhysKey( "" ) == 1.0f && zc::GravityFactorFromPhysKey( "0" ) == 1.0f, "GravityFactorFromPhysKey: 0.8 only for 2s" );
	const tf_speed::SpeedFactors fs = tf_speed::FactorsFromKeys( "0", "2s", "0" ), fr = tf_speed::FactorsFromKeys( "0", "2", "0" );
	Check( NearF( fs.run * tf_speed::kBaseMaxSpeed, 275.0f ) && NearF( fr.run * tf_speed::kBaseMaxSpeed, 250.0f ) && fr.crouch == nem->crouchFactor, "FactorsFromKeys: 2 runs 250, 2s runs 275, crouch +10 %" );
	Check( nem->health <= zr::kMaxWireHealth && nem->firstHealthMax <= zr::kMaxWireHealth && cl->firstHealthMax <= zr::kMaxWireHealth, "class table: every health fits the wire" );
}

void TestNemesisHealCap( void )
{
	Check( zr::HealCap( 10000, 75 ) == 7500 && zr::HealCap( 2500 ) == 1250 && zr::HealCap( 2500, 50 ) == 1250 && zr::HealCap( 8000 ) == 4000, "HealCap: 10000 at 75 % is 7500, Classic 2500 is 1250" );
	Check( zr::HealCap( 0, 75 ) == 0 && zr::HealCap( -5, 75 ) == 0 && zr::HealCap( 10000, 0 ) == 0 && zr::HealCap( 10000, -3 ) == 0 && zr::HealCap( 10000, 150 ) == 10000 && zr::HealCap( 10000, 100 ) == 10000, "HealCap: no start health or a non-positive share gives 0, a share above 100 is 100" );
	const zc::HealRow nem = zc::Find( zc::ClassId::Nemesis )->heal, cl = zc::Find( zc::ClassId::Classic )->heal;
	{
		zr::HealClock c;
		int a = zr::HealStep( c, 0.0f, -1.0f, true, 7300, 10000, nem );	// the quiet stretch starts
		int b = zr::HealStep( c, 3.0f, -1.0f, true, 7300, 10000, nem );
		Check( a == 0 && b == 200, "HealStep: 7300 heals 200 and stops at 7500 (a step never passes the cap)" );
	}
	{
		zr::HealClock c;
		zr::HealStep( c, 0.0f, -1.0f, true, 7500, 10000, nem );
		Check( zr::HealStep( c, 3.0f, -1.0f, true, 7500, 10000, nem ) == 0 && zr::HealStep( c, 6.0f, -1.0f, true, 7500, 10000, nem ) == 0, "HealStep: exactly 7500 does not heal" );
		Check( zr::HealStep( c, 9.0f, -1.0f, true, 9000, 10000, nem ) == 0, "HealStep: above 7500 he never heals" );
	}
	{
		zr::HealClock c;
		zr::HealStep( c, 0.0f, -1.0f, true, 2000, 10000, nem );
		Check( zr::HealStep( c, 3.0f, -1.0f, true, 2000, 10000, nem ) == 300 && zr::HealStep( c, 4.0f, -1.0f, true, 2300, 10000, nem ) == 0 && zr::HealStep( c, 6.0f, -1.0f, true, 2300, 10000, nem ) == 300, "HealStep: 300 every 3 s from 2000" );
	}
	{
		zr::HealClock c;
		zr::HealStep( c, 0.0f, -1.0f, true, 1000, 2500, cl );
		Check( zr::HealStep( c, 3.0f, -1.0f, true, 1200, 2500, cl ) == 50 && zr::HealStep( c, 6.0f, -1.0f, true, 1250, 2500, cl ) == 0, "HealStep: a Classic zombie still stops at half (1250)" );
	}
	{
		const zc::HealRow old = { 3.0f, 3.0f, 300 };	// a row written before the cap field: 0 means 50 %
		zr::HealClock c;
		zr::HealStep( c, 0.0f, -1.0f, true, 1000, 2500, old );
		Check( zr::HealStep( c, 3.0f, -1.0f, true, 1200, 2500, old ) == 50, "HealStep: a row with capPercent 0 keeps the 50 % cap" );
	}
	Check( zr::IsLowHealth( 1999, 10000 ) && !zr::IsLowHealth( 2000, 10000 ) && zr::IsLowHealth( 1, 10000 ) && !zr::IsLowHealth( 0, 10000 ), "IsLowHealth: a nemesis blinks below 2000 (20 %)" );
	Check( zr::ClampHealth( 10000 ) == 10000 && zr::ClampHealth( 16383 ) == 16383 && zr::ClampHealth( 16384 ) == 16383, "ClampHealth: 10000 fits the 15-bit wire" );
}

void TestNemesisCountPick( void )
{
	Check( nr::NemesisCount( 0 ) == 0 && nr::NemesisCount( 1 ) == 0, "NemesisCount: 0 and 1 living give 0" );
	Check( nr::NemesisCount( 2 ) == 1 && nr::NemesisCount( 8 ) == 1 && nr::NemesisCount( 9 ) == 2 && nr::NemesisCount( 15 ) == 2, "NemesisCount: 2-8 give 1, 9-15 give 2" );
	Check( nr::NemesisCount( 16 ) == 3 && nr::NemesisCount( 29 ) == 3 && nr::NemesisCount( 30 ) == 4 && nr::NemesisCount( 32 ) == 4 && nr::NemesisCount( 99 ) == 4, "NemesisCount: 16-29 give 3, 30 and more give 4" );
	int cand[10] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
	const float rolls[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int out[4];
	Check( nr::PickNemeses( cand, 10, 2, nullptr, 0, rolls, out ) == 2 && out[0] != out[1], "PickNemeses: two different players" );
	const int prev[2] = { 1, 2 };
	bool skipped = true;
	for( int i = 0; i < 20; i++ )
	{
		const float r[4] = { i / 20.0f, ( 19 - i ) / 20.0f, 0.5f, 0.5f };
		const int k = nr::PickNemeses( cand, 10, 2, prev, 2, r, out );
		skipped = skipped && k == 2 && out[0] != 1 && out[0] != 2 && out[1] != 1 && out[1] != 2 && out[0] != out[1];
	}
	Check( skipped, "PickNemeses: last round's nemeses are skipped while enough others remain" );
	int two[2] = { 1, 2 };
	const int k = nr::PickNemeses( two, 2, 1, two, 2, rolls, out );
	Check( k == 1 && ( out[0] == 1 || out[0] == 2 ), "PickNemeses: a previous nemesis is picked again only when too few others remain" );
	Check( nr::PickNemeses( nullptr, 3, 1, nullptr, 0, rolls, out ) == 0 && nr::PickNemeses( cand, 0, 1, nullptr, 0, rolls, out ) == 0 && nr::PickNemeses( cand, 10, 0, nullptr, 0, rolls, out ) == 0, "PickNemeses: no candidates or no count give 0" );
}

void TestNemesisDecide( void )
{
	using zr::ZombieCounts;
	Check( Is( nr::Decide( ZombieCounts{ 0, 0, 0, 0, false }, false ), Winner::None, Why::None ), "Decide: nobody on the Human side and nobody picked: no round to decide" );
	Check( Is( nr::Decide( ZombieCounts{ 4, 4, 0, 0, false }, true ), Winner::SpecialForce, Why::TimeUp ) && Is( nr::Decide( ZombieCounts{ 4, 4, 0, 0, false }, false ), Winner::None, Why::None ), "Decide: before the pick the Classic rows (clock out: Human)" );
	Check( Is( nr::Decide( ZombieCounts{ 3, 0, 1, 1, true }, false ), Winner::Rebel, Why::HumansKilled ), "Decide: picked and no human alive: Nemesis side wins, humans-killed" );
	Check( Is( nr::Decide( ZombieCounts{ 3, 2, 1, 0, true }, false ), Winner::SpecialForce, Why::ZombiesEliminated ), "Decide: picked and no nemesis alive: Humans win, zombies-eliminated" );
	Check( Is( nr::Decide( ZombieCounts{ 3, 2, 1, 1, true }, true ), Winner::SpecialForce, Why::TimeUp ), "Decide: the clock out with a human alive: Humans win, time-up" );
	Check( Is( nr::Decide( ZombieCounts{ 3, 2, 1, 1, true }, false ), Winner::None, Why::None ), "Decide: both sides alive and time left: no result" );
	Check( Is( nr::Decide( ZombieCounts{ 3, 0, 1, 0, true }, false ), Winner::Rebel, Why::HumansKilled ), "Decide: nobody alive on either side: the humans-killed row first" );
	Check( !strcmp( tf_round_rules::WhyName( Why::HumansKilled ), "humans-killed" ) && !strcmp( tf_round_rules::WhyName( Why::SurvivorsKilled ), "survivors-killed" ), "WhyName: humans-killed" );
}

void TestNemesisDamage( void )
{
	Check( !nr::InfectsOnHit() && !sr::InfectsOnHit( RoundKind::Nemesis, true, true, true ) && !sr::InfectsOnHit( RoundKind::Survivor, true, true, true ) && sr::InfectsOnHit( RoundKind::Classic, true, true, true ), "InfectsOnHit: a nemesis never infects; Classic still does" );
	Check( nr::SidesMayHurt( 1, 2, false ) && nr::SidesMayHurt( 2, 1, false ) && !nr::SidesMayHurt( 1, 1, false ) && !nr::SidesMayHurt( 2, 2, false ) && nr::SidesMayHurt( 1, 1, true ) && nr::SidesMayHurt( 0, 2, false ), "SidesMayHurt: a nemesis on a human and a human on a nemesis hurt, the same side never (several nemeses never hurt each other), self and no side as the default" );
	bool same = true;
	for( int a = 0; a <= 2; a++ )
		for( int v = 0; v <= 2; v++ )
			for( int self = 0; self < 2; self++ )
				same = same && sr::SidesMayHurt( RoundKind::Nemesis, a, v, self != 0 ) == nr::SidesMayHurt( a, v, self != 0 );
	Check( same, "SidesMayHurt: the tf_survivor_rules dispatcher gives the Nemesis answers" );
	Check( !sr::SidesMayHurt( RoundKind::Classic, 1, 2, false ) && sr::SidesMayHurt( RoundKind::Survivor, 1, 2, false ), "SidesMayHurt: Classic still blocks a zombie's hand, Survivor allows it" );
}

void TestNemesisShove( void )
{
	using tf_damage_kind::Kind;
	tf_knockback::ShoveIn in = { Kind::Bullet, 30.0f, 0, 0, 1.0f, 0, 10.0f, -1.0f };
	tf_knockback::ShoveOut o = tf_knockback::ZombieShove( in );
	Check( o.shoved && NearF( o.push, 265.7f, 0.1f ) && NearF( o.staggerUntil, 10.3125f ), "ZombieShove: the defaults are the zombie shove (265.7 u/s, 0.3125 s stagger)" );
	in.strength = 0.8f;	// P15cw.1: the nemesis row
	in.stagger = false;
	o = tf_knockback::ZombieShove( in );
	Check( o.shoved && NearF( o.push, 212.6f, 0.1f ) && NearF( o.vx, 212.6f, 0.1f ) && o.staggerUntil == 0.0f, "ZombieShove: strength 0.8 gives a bullet of 30 212.6 u/s and a nemesis is not staggered" );
	in.kind = Kind::Explosion;
	in.damage = 100.0f;
	o = tf_knockback::ZombieShove( in );
	Check( o.shoved && NearF( o.push, 283.5f, 0.1f ), "ZombieShove: strength 0.8 gives an explosion of 100 283.5 u/s" );
	in.kind = Kind::Melee;
	in.damage = 1.0f;
	o = tf_knockback::ZombieShove( in );
	Check( o.shoved && NearF( o.push, 265.7f * 0.25f * 0.8f, 0.1f ), "ZombieShove: the quarter floor is scaled too (53.1 u/s at 1 damage)" );
	in.kind = Kind::Bullet;
	in.damage = 30.0f;
	in.vx = 500.0f;
	o = tf_knockback::ZombieShove( in );
	Check( o.vx <= 212.6f + 0.1f, "ZombieShove: his speed away from the attacker never passes the 80 % cap" );
	in.vx = 0.0f;
	in.kind = Kind::Concussion;
	Check( !tf_knockback::ZombieShove( in ).shoved, "ZombieShove: a flashbang shoves nobody" );
	in.kind = Kind::Bullet;
	in.lastShoveAt = 9.5f;
	Check( !tf_knockback::ZombieShove( in ).shoved, "ZombieShove: the 0.75 s interval still applies" );
	in.lastShoveAt = 9.0f;
	Check( tf_knockback::ZombieShove( in ).shoved, "ZombieShove: after 1 s the next shove works" );
	in.lastShoveAt = -1.0f;
	in.strength = 0.0f;
	Check( !tf_knockback::ZombieShove( in ).shoved, "ZombieShove: strength 0 shoves nothing" );
	in.strength = -1.0f;
	Check( !tf_knockback::ZombieShove( in ).shoved, "ZombieShove: a negative strength shoves nothing" );
	in.strength = std::numeric_limits<float>::quiet_NaN();
	Check( !tf_knockback::ZombieShove( in ).shoved, "ZombieShove: a NaN strength shoves nothing" );
}

void TestNemesisTexts( void )
{
	char buf[48];
	Check( nr::CentreText( 1, 7, buf, sizeof( buf )) == 20 && !strcmp( buf, "Nemesis appears in 7" ), "CentreText: 'Nemesis appears in 7'" );
	Check( nr::CentreText( 2, 0, buf, sizeof( buf )) > 0 && !strcmp( buf, "Waiting for players" ), "CentreText: wait text as Classic" );
	Check( nr::CentreText( 1, 0, buf, sizeof( buf )) == 0 && buf[0] == 0 && nr::CentreText( 0, 5, buf, sizeof( buf )) == 0 && nr::CentreText( 3, 5, buf, sizeof( buf )) == 0, "CentreText: nothing for phase 0 or 3, or a countdown of 0" );
	Check( nr::CentreText( 1, 5, nullptr, 8 ) == 0 && nr::CentreText( 1, 5, buf, 0 ) == 0, "CentreText: a bad buffer gives 0" );
	Check( sr::CentreText( 1, 9, RoundKind::Nemesis, buf, sizeof( buf )) > 0 && !strcmp( buf, "Nemesis appears in 9" ) && sr::CentreText( 1, 9, RoundKind::Classic, buf, sizeof( buf )) > 0 && !strcmp( buf, "Zombies appear in 9" ) && sr::CentreText( 1, 9, RoundKind::Survivor, buf, sizeof( buf )) > 0 && !strcmp( buf, "Survivors are chosen in 9" ), "CentreText: the dispatcher names each kind" );
	Check( !strcmp( nr::PickText( true, true ), "You are the NEMESIS" ) && !strcmp( nr::PickText( false, true ), "The Nemesis has appeared" ) && nr::PickText( true, false ) == nullptr && nr::PickText( false, false ) == nullptr, "PickText: NEMESIS for a living nemesis, 'has appeared' for a living human, nothing for a dead player" );
	Check( !strcmp( sr::PickText( RoundKind::Nemesis, true, true ), "You are the NEMESIS" ) && sr::PickText( RoundKind::Classic, true, true ) == nullptr && !strcmp( sr::PickText( RoundKind::Survivor, false, true ), "You are a SURVIVOR" ), "PickText: the dispatcher" );
	Check( nr::kPickTextSeconds == 3.0f, "the pick text lasts 3 s" );
	Check( !strcmp( nr::SideLabel( 1 ), "Nemesis" ) && !strcmp( nr::SideLabel( 2 ), "Human" ) && !strcmp( nr::SideLabel( 0 ), "" ) && !strcmp( nr::SideLabel( 7 ), "" ), "SideLabel: Nemesis, Human, '' for no side" );
	Check( !strcmp( sr::SideLabel( 1, RoundKind::Nemesis ), "Nemesis" ) && !strcmp( sr::SideLabel( 2, RoundKind::Nemesis ), "Human" ) && !strcmp( sr::SideLabel( 1, RoundKind::Classic ), "Zombie" ), "SideLabel: the dispatcher" );
	char tag[64];
	Check( nr::TagName( "Rex", true, tag, sizeof( tag )) == 11 && !strcmp( tag, "Nemesis Rex" ), "TagName: 'Nemesis Rex' for a nemesis" );
	Check( nr::TagName( "Rex", false, tag, sizeof( tag )) == 3 && !strcmp( tag, "Rex" ), "TagName: the plain name for anybody else" );
	Check( nr::TagName( nullptr, true, tag, sizeof( tag )) == 8 && !strcmp( tag, "Nemesis " ) && nr::TagName( nullptr, false, tag, sizeof( tag )) == 0 && tag[0] == 0, "TagName: a null name is empty" );
	char tiny[6];
	nr::TagName( "Rexington", true, tiny, sizeof( tiny ));
	Check( tiny[5] == 0 && !strncmp( tiny, "Nemes", 5 ) && nr::TagName( "x", true, nullptr, 8 ) == 0 && nr::TagName( "x", true, tag, 0 ) == 0, "TagName: a small buffer is cut and terminated, a bad one gives 0" );
	Check( sr::MixLine( true, 1, RoundKind::Nemesis ) && !strcmp( sr::MixLine( true, 1, RoundKind::Nemesis ), "Nemesis round" ) && sr::MixLine( false, 1, RoundKind::Nemesis ) == nullptr, "MixLine: 'Nemesis round' in a Mix match" );
}

// P15cs.2: the gravity factor of the key and the apex of a fixed-speed jump
void TestNemesisGravity( void )
{
	Check( NearF( zc::GravityFactorFromPhysKey( "2s" ), 0.8f ), "GravityFactorFromPhysKey( 2s ) is 0.8" );
	const char *others[] = { "2", "1", "1s", "0", "", nullptr, "x", "3s", "22s" };
	bool all = true;
	for( const char *k : others )
		all = all && zc::GravityFactorFromPhysKey( k ) == 1.0f;
	Check( all, "GravityFactorFromPhysKey: 2, 1, 1s, 0, empty, nullptr, x, 3s, 22s are 1" );
	const float v = 268.3f, gs[] = { 800.0f, 600.0f };
	for( float g : gs )
	{
		const float normal = v * v / ( 2.0f * g ), lighter = v * v / ( 2.0f * 0.8f * g );
		Check( fabsf( lighter / normal - 1.25f ) < 0.001f, g == 800.0f ? "jump apex at gravity 800: 1.25 x with the sprint" : "jump apex at gravity 600: 1.25 x with the sprint" );
	}
}

void TestHealthCells( void )
{
	using namespace hud_panels;
	Check( HealthCellsFor( 100 ) == 4 && HealthCellsFor( 9999 ) == 4 && HealthCellsFor( 10000 ) == 5 && HealthCellsFor( -1 ) == 4 && HealthCellsFor( 16383 ) == 5, "HealthCellsFor: 4 up to 9999, 5 above" );
	Check( DigitsWide( 0 ) == 1 && DigitsWide( 9 ) == 1 && DigitsWide( 10 ) == 2 && DigitsWide( 999 ) == 3 && DigitsWide( 1000 ) == 4 && DigitsWide( 9999 ) == 4 && DigitsWide( 10000 ) == 5 && DigitsWide( 16383 ) == 5 && DigitsWide( 99999 ) == 5 && DigitsWide( 123456 ) == 5 && DigitsWide( -4 ) == 1, "DigitsWide: 1 to 5 digits" );
	const int res[6][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 } };
	bool sameAs4 = true, five = true, same_h = true, inBox = true, noOverlap = true;
	for( int i = 0; i < 6; i++ )
	{
		Metrics m;
		m.screenW = res[i][0];
		m.screenH = res[i][1];
		m.hudScale = 1.0f;
		const HealthLayout a = LayoutHealth( m ), b = LayoutHealth( m, kHealthCells ), c = LayoutHealth( m, 5 );
		sameAs4 = sameAs4 && a.hpField.x == b.hpField.x && a.hpField.w == b.hpField.w && a.digitW == b.digitW && a.digitH == b.digitH && a.acField.w == kHealthCells * a.digitW;
		five = five && c.hpField.w == 5 * c.digitW && c.acField.w == 5 * c.digitW && c.digitW <= a.digitW && c.digitW >= 2;
		same_h = same_h && c.digitH == a.digitH;
		const Rect *parts[4] = { &c.acIcon, &c.hpIcon, &c.acField, &c.hpField };
		for( int q = 0; q < 4; q++ )
			inBox = inBox && parts[q]->x >= c.box.x && parts[q]->y >= c.box.y && parts[q]->x + parts[q]->w <= c.box.x + c.box.w && parts[q]->y + parts[q]->h <= c.box.y + c.box.h;
		noOverlap = noOverlap && c.hpIcon.x + c.hpIcon.w <= c.hpField.x && c.acIcon.x + c.acIcon.w <= c.acField.x;
	}
	Check( sameAs4, "LayoutHealth: 4 cells (the default) is the old layout" );
	Check( five && same_h, "LayoutHealth: 5 cells give five-digit fields with the same digit height and a digit width that is not wider" );
	Check( inBox && noOverlap, "LayoutHealth: with 5 cells every icon and field is inside the box and clear of its icon" );
	Check( LayoutHealth( Metrics{ 1920, 1080, 1.0f }, 3 ).hpField.w == kHealthCells * LayoutHealth( Metrics{ 1920, 1080, 1.0f }, 3 ).digitW, "LayoutHealth: fewer than 4 cells counts as 4" );
}

void NemesisSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNemesisType();
	TestNemesisClassRow();
	TestNemesisHealCap();
	TestNemesisCountPick();
	TestNemesisDecide();
	TestNemesisDamage();
	TestNemesisShove();
	TestNemesisTexts();
	TestNemesisGravity();
	TestHealthCells();
	gEngfuncs.Con_Printf( "tf_nemesis_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Nemesis_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_nemesis_selftest", NemesisSelfTest_f );
}

#endif // TF_DEV_TESTS
