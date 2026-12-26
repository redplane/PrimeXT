/*
tf_hostage_selftest.cpp - tf_hostage_selftest console command (Tactical Force P15cm.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS / FAIL per case and a summary line.
Exercises game_shared/tf_hostage_rules.h (zones, the map filter, the killer's team, the characteristic and its model), tf_round_rules::DecideHostage (every row), the hostage rescue
mode resolution (tf_game_mode) and the Create Server / handshake / score panel / spectate mappings of mode 7.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_hostage_rules.h"
#include "tf_round_rules.h"
#include "tf_game_mode.h"
#include "tf_create_server.h"
#include "tf_handshake.h"
#include "tf_score_panel.h"
#include "tf_spectate_rules.h"
#include "tf_name_tags.h"
#include <string.h>

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

using namespace tf_hostage_rules;

void TestHostageZones( void )
{
	const float mn[3] = { 0, 0, 0 }, mx[3] = { 100, 200, 50 };
	const Zone b = BrushZone( mn, mx );
	const float in[3] = { 50, 100, 25 }, edge[3] = { 100, 200, 50 }, out[3] = { 100.1f, 100, 25 }, below[3] = { 50, 100, -0.1f };
	Check( b.kind == ZoneKind::Brush && Inside( b, in ) && Inside( b, edge ) && !Inside( b, out ) && !Inside( b, below ), "P15cm.1 BrushZone: inside, on the edge (inside), outside, below" );

	const float o[3] = { 1000, -500, 64 };
	const Zone p = PointZone( o );
	const float p1[3] = { 1063.9f, -500, 64 }, p2[3] = { 1064.1f, -500, 64 }, p3[3] = { 1000, -500, 127.9f }, p4[3] = { 1000, -500, 128.1f }, p5[3] = { 936.1f, -563.9f, 0.1f };
	Check( p.kind == ZoneKind::Point && Inside( p, p1 ) && !Inside( p, p2 ) && Inside( p, p3 ) && !Inside( p, p4 ) && Inside( p, p5 ), "P15cm.1 PointZone: a 128 u box (63.9 in, 64.1 out, the height, a corner)" );

	const float s[3] = { 0, 0, 0 };
	const Zone sp = SpawnZone( s );
	const float s1[3] = { 157.4f, 0, 0 }, s2[3] = { 157.6f, 0, 0 }, s3[3] = { 0, 0, 71.9f }, s4[3] = { 0, 0, 72.1f }, s5[3] = { 120, 120, 0 };
	Check( sp.kind == ZoneKind::SpawnFallback && Inside( sp, s1 ) && !Inside( sp, s2 ) && Inside( sp, s3 ) && !Inside( sp, s4 ), "P15cm.1 SpawnZone: 4 m radius (157.4 in, 157.6 out) and the height band" );
	Check( !Inside( sp, s5 ), "P15cm.1 SpawnZone: a round zone: the box corner (120, 120) is 169.7 u away, outside" );

	Zone out6[8];
	const Zone given[2] = { b, p };
	const float spawns[3][3] = { { 0, 0, 0 }, { 500, 0, 0 }, { 0, 500, 0 } };
	int n = BuildZones( given, 2, spawns, 3, out6, 8 );
	Check( n == 2 && out6[0].kind == ZoneKind::Brush && out6[1].kind == ZoneKind::Point, "P15cm.1 BuildZones: brush and point zones given -> exactly those, no fallback" );
	n = BuildZones( nullptr, 0, spawns, 3, out6, 8 );
	Check( n == 3 && out6[0].kind == ZoneKind::SpawnFallback && out6[2].kind == ZoneKind::SpawnFallback, "P15cm.1 BuildZones: none given and 3 spawns -> 3 fallbacks (H29)" );
	Check( BuildZones( nullptr, 0, spawns, 0, out6, 8 ) == 0 && BuildZones( nullptr, 0, nullptr, 3, out6, 8 ) == 0, "P15cm.1 BuildZones: none given and no spawn -> 0" );
	Check( BuildZones( nullptr, 0, spawns, 3, out6, 2 ) == 2 && BuildZones( given, 2, spawns, 3, out6, 1 ) == 1 && BuildZones( given, 2, spawns, 3, nullptr, 8 ) == 0 && BuildZones( given, 2, spawns, 3, out6, 0 ) == 0,
		"P15cm.1 BuildZones: the cap is respected, no output buffer -> 0" );
	n = BuildZones( nullptr, 0, spawns, 3, out6, 8 );
	const float near2[3] = { 500, 100, 10 }, none[3] = { 5000, 5000, 5000 };
	Check( InsideAny( out6, n, near2 ) && !InsideAny( out6, n, none ) && !InsideAny( nullptr, 3, near2 ) && !InsideAny( out6, 0, near2 ), "P15cm.1 InsideAny: any zone, none, null, zero count" );
}

void TestHostageFilter( void )
{
	Check( IsHostageClass( "hostage_entity" ) && IsHostageClass( "FUNC_HOSTAGE_RESCUE" ) && IsHostageClass( "Info_Hostage_Rescue" ), "P15cm.1 IsHostageClass: the three classes, any case" );
	Check( !IsHostageClass( "hostage_entityx" ) && !IsHostageClass( "hostage" ) && !IsHostageClass( "" ) && !IsHostageClass( nullptr ) && !IsHostageClass( "monster_scientist" ), "P15cm.1 IsHostageClass: a longer name, empty, nullptr, a scientist are not" );
	Check( ShouldRemove( "hostage_entity", "cs_office", false ) && ShouldRemove( "func_hostage_rescue", "de_x", false ) && ShouldRemove( "info_hostage_rescue", nullptr, false ), "P15cm.1 ShouldRemove: a hostage class outside hostage rescue is refused" );
	Check( !ShouldRemove( "hostage_entity", "cs_office", true ) && !ShouldRemove( "func_hostage_rescue", "cs_office", true ) && !ShouldRemove( "weapon_ak47", "cs_office", false ) && !ShouldRemove( nullptr, "x", false ),
		"P15cm.1 ShouldRemove: kept in hostage rescue; other classes are not its business" );
	Check( IsScientistOnCsMap( "monster_scientist", "cs_office" ) && IsScientistOnCsMap( "MONSTER_SCIENTIST", "CS_Italy" ) && !IsScientistOnCsMap( "monster_scientist", "de_dust2" ) && !IsScientistOnCsMap( "monster_scientist", nullptr )
		&& !IsScientistOnCsMap( "monster_barney", "cs_office" ) && !IsScientistOnCsMap( nullptr, "cs_office" ), "P15cm.1 IsScientistOnCsMap: only a scientist on a cs_ map" );
	Check( ReplaceScientist( "monster_scientist", "cs_office", true ) && !ReplaceScientist( "monster_scientist", "cs_office", false ) && !ReplaceScientist( "monster_scientist", "de_x", true ),
		"P15cm.1 ReplaceScientist: only a cs_ scientist in hostage rescue becomes a hostage (H4); elsewhere the HL filter removes it" );
}

void TestHostageKiller( void )
{
	using tf_round_rules::HostageKiller;
	Check( KillerOf( 1 ) == HostageKiller::Rebel && KillerOf( 2 ) == HostageKiller::SpecialForce && KillerOf( 0 ) == HostageKiller::None && KillerOf( 3 ) == HostageKiller::None && KillerOf( -1 ) == HostageKiller::None,
		"P15cm.1 KillerOf: Rebel, Special Force; unassigned, spectator, -1 are the world" );
}

void TestHostageTrait( void )
{
	Trait t = Trait::Neutral;
	Check( TraitFromName( "coward", t ) && t == Trait::Coward && TraitFromName( "BRAVE", t ) && t == Trait::Brave && TraitFromName( "Neutral", t ) && t == Trait::Neutral, "P15cm.1 TraitFromName: the three names, any case" );
	t = Trait::Brave;
	Check( !TraitFromName( "random", t ) && !TraitFromName( "", t ) && !TraitFromName( nullptr, t ) && !TraitFromName( "cowardly", t ) && t == Trait::Brave, "P15cm.1 TraitFromName: random, empty, nullptr, a longer word -> false, out untouched" );
	Check( !strcmp( TraitName( Trait::Coward ), "coward" ) && !strcmp( TraitName( Trait::Neutral ), "neutral" ) && !strcmp( TraitName( Trait::Brave ), "brave" ) && TraitName( Trait::Count )[0] == 0, "P15cm.1 TraitName: exact strings, out of range empty" );
	bool same = true;
	for( int i = 0; i < (int)Trait::Count; i++ )
		same = same && ModelFor( (Trait)i ) != nullptr && !strcmp( ModelFor( (Trait)i ), kFallbackModel );
	Check( same && ModelFor( Trait::Count ) != nullptr, "P15cm.1 ModelFor (H14, human 2026-12-26): one mapping function, every characteristic shares the hostage model today, never null" );
}

void TestDecideHostage( void )
{
	using namespace tf_round_rules;
	auto is = []( const Decision &d, Winner w, Why y ) { return d.winner == w && d.why == y; };
	const Counts alive = { 3, 3, 0, 3, 3, 0 };	// rebels, rebelsAlive, rebelsDead, sf, sfAlive, sfDead
	const Counts none = {};
	const HostageKiller N = HostageKiller::None, R = HostageKiller::Rebel, S = HostageKiller::SpecialForce;
	const HostageCounts four = { 4, 4, 0, 0, N };	// total, alive, rescued, dead, last killer

	Check( is( DecideHostage( none, four, true, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage: nobody on a team -> no decision (also with the clock out)" );
	const Counts onlySf = { 0, 0, 0, 2, 2, 0 };
	Check( is( DecideHostage( onlySf, four, false, false ), Winner::None, Why::None ) && is( DecideHostage( onlySf, four, true, false ), Winner::None, Why::None ), "P15cm.1 DecideHostage: the one-team rule off and a team with no player -> no decision" );
	Check( is( DecideHostage( onlySf, four, true, true ), Winner::Rebel, Why::HostagesNotRescued ), "P15cm.1 DecideHostage: the one-team rule on, the clock out with hostages alive -> Rebel / hostages-not-rescued" );

	// total 0: a map with no hostage is an elimination round (H1)
	const HostageCounts noHostage = { 0, 0, 0, 0, N };
	const Counts rebelsDead = { 3, 0, 3, 3, 3, 0 }, sfDead = { 3, 3, 0, 3, 0, 3 };
	Check( is( DecideHostage( rebelsDead, noHostage, false, true ), Winner::SpecialForce, Why::RebelsEliminated ) && is( DecideHostage( sfDead, noHostage, false, true ), Winner::Rebel, Why::SfEliminated )
		&& is( DecideHostage( alive, noHostage, true, true ), Winner::Draw, Why::TimeUp ) && is( DecideHostage( alive, noHostage, false, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage: no hostage on the map -> the elimination answers (H1)" );

	// (a) every hostage dead: the last killer's team loses
	const HostageCounts deadR = { 4, 0, 0, 4, R }, deadS = { 4, 0, 0, 4, S }, deadW = { 4, 0, 0, 4, N };
	Check( is( DecideHostage( alive, deadR, false, true ), Winner::SpecialForce, Why::LastHostageKilled ), "P15cm.1 DecideHostage (a): the last hostage killed by a Rebel -> Special Force wins (the Rebels lose)" );
	Check( is( DecideHostage( alive, deadS, false, true ), Winner::Rebel, Why::LastHostageKilled ), "P15cm.1 DecideHostage (a): the last hostage killed by Special Force -> Rebels win" );
	Check( is( DecideHostage( alive, deadW, false, true ), Winner::Draw, Why::HostagesDead ), "P15cm.1 DecideHostage (a): the last hostage killed by the world -> draw / hostages-dead" );
	Check( is( DecideHostage( rebelsDead, deadR, false, true ), Winner::SpecialForce, Why::LastHostageKilled ) && is( DecideHostage( sfDead, deadR, false, true ), Winner::SpecialForce, Why::LastHostageKilled ),
		"P15cm.1 DecideHostage: (a) is decided before (c) and (d): the hostage rule wins in the same frame" );
	Check( is( DecideHostage( alive, deadR, true, true ), Winner::SpecialForce, Why::LastHostageKilled ), "P15cm.1 DecideHostage: (a) with the clock out in the same frame is still (a)" );
	const HostageCounts mixed = { 4, 0, 2, 2, R };	// 2 rescued, 2 dead: every hostage is decided, not every one is dead
	Check( is( DecideHostage( alive, mixed, false, true ), Winner::SpecialForce, Why::HostagesRescued ), "P15cm.1 DecideHostage (b): 2 rescued and 2 dead (the last killed by a Rebel) -> Special Force / hostages-rescued, not (a)" );

	// (b) every living hostage rescued, at least one rescued
	const HostageCounts rescuedAll = { 4, 0, 4, 0, N }, rescuedSome = { 4, 0, 1, 3, S };
	Check( is( DecideHostage( alive, rescuedAll, false, true ), Winner::SpecialForce, Why::HostagesRescued ) && is( DecideHostage( alive, rescuedSome, false, true ), Winner::SpecialForce, Why::HostagesRescued ),
		"P15cm.1 DecideHostage (b): every hostage rescued, or one rescued and the others dead -> Special Force / hostages-rescued while the Rebels live" );
	Check( is( DecideHostage( rebelsDead, rescuedAll, false, true ), Winner::SpecialForce, Why::HostagesRescued ) && is( DecideHostage( sfDead, rescuedAll, false, true ), Winner::SpecialForce, Why::HostagesRescued ),
		"P15cm.1 DecideHostage (b): the rescue is decided before (c) and (d), also when Special Force is wiped out in the same frame" );
	const HostageCounts oneAlive = { 4, 1, 3, 0, N };
	Check( is( DecideHostage( alive, oneAlive, false, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage (b): a hostage still alive -> the round goes on" );

	// (c), (d): the elimination rows while hostages live
	Check( is( DecideHostage( rebelsDead, four, false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "P15cm.1 DecideHostage (c): every Rebel dead, hostages alive -> Special Force / rebels-eliminated" );
	Check( is( DecideHostage( sfDead, four, false, true ), Winner::Rebel, Why::SfEliminated ), "P15cm.1 DecideHostage (d): every Special Force dead, hostages alive -> Rebel / sf-eliminated" );
	const Counts allDead = { 3, 0, 3, 3, 0, 3 };
	Check( is( DecideHostage( allDead, four, false, true ), Winner::Draw, Why::AllDead ), "P15cm.1 DecideHostage: both teams dead, hostages alive -> draw / all-dead" );

	// (e) the clock: any living hostage not rescued at time 0 means the Rebels win, whatever share was rescued (human 2026-12-26)
	Check( is( DecideHostage( alive, four, true, true ), Winner::Rebel, Why::HostagesNotRescued ) && is( DecideHostage( alive, four, false, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage (e): the clock out with 4 hostages alive -> Rebel / hostages-not-rescued; before the clock nothing" );
	Check( is( DecideHostage( alive, oneAlive, true, true ), Winner::Rebel, Why::HostagesNotRescued ), "P15cm.1 DecideHostage (e): 3 of 4 rescued and one alive at time 0 -> still Rebel (no majority rule)" );
	// the clock out with no hostage alive and not all decided cannot happen: with nobody alive, every hostage was rescued (b) or killed (a), and those end the round before the clock matters. Never a draw.
	bool neverDraw = true;
	for( int rescued = 0; rescued <= 4; rescued++ )
		for( int k = 0; k < 3; k++ )
		{
			const HostageCounts h = { 4, 0, rescued, 4 - rescued, k == 0 ? N : ( k == 1 ? R : S ) };
			const Decision d = DecideHostage( alive, h, true, true );
			neverDraw = neverDraw && ( ( d.winner == Winner::Draw ) == ( rescued == 0 && k == 0 ));	// only the world killing every hostage (a) is a draw
		}
	Check( neverDraw, "P15cm.1 DecideHostage: the clock out with no hostage alive is decided by (a) or (b), never a time-up draw (only the world killing every hostage draws)" );
	Check( is( DecideHostage( alive, { 4, 0, 2, 2, N }, true, true ), Winner::SpecialForce, Why::HostagesRescued ) && is( DecideHostage( alive, { 4, 0, 0, 4, S }, true, true ), Winner::Rebel, Why::LastHostageKilled ),
		"P15cm.1 DecideHostage: 2 rescued and 2 dead at time 0 -> Special Force (b); all dead by Special Force at time 0 -> Rebel (a)" );

	Check( !strcmp( WhyName( Why::HostagesRescued ), "hostages-rescued" ) && !strcmp( WhyName( Why::HostagesNotRescued ), "hostages-not-rescued" ) && !strcmp( WhyName( Why::LastHostageKilled ), "last-hostage-killed" )
		&& !strcmp( WhyName( Why::HostagesDead ), "hostages-dead" ) && WhyName( (Why)40 )[0] == 0, "P15cm.1 WhyName: the four hostage reasons, past the end is empty" );
	// the older deciders never return a hostage reason
	bool never = true;
	for( int a = 0; a < 4; a++ )
		for( int b = 0; b < 4; b++ )
			for( int k = 0; k < 2; k++ )
			{
				const Counts c = { 2, a % 3, 2 - a % 3, 2, b % 3, 2 - b % 3 };
				const BombState bs = { false, false, false };
				const Decision d[2] = { DecideElimination( c, k != 0, true ), Decide( c, bs, k != 0, true ) };
				for( const Decision &x : d )
					never = never && x.why != Why::HostagesRescued && x.why != Why::HostagesNotRescued && x.why != Why::LastHostageKilled && x.why != Why::HostagesDead;
			}
	Check( never, "P15cm.1 the elimination and bomb deciders never return a hostage reason" );
}

void TestHostageMode( void )
{
	using namespace tf_game_mode;
	Mode m = Mode::Classic;
	bool known = false;
	bool ok = FromSetting( "hostage", m, known ) && known && m == Mode::HostageRescue;
	m = Mode::Classic; known = false;
	ok = ok && FromSetting( " HR ", m, known ) && known && m == Mode::HostageRescue;
	m = Mode::Classic; known = false;
	ok = ok && FromSetting( "Rescue", m, known ) && known && m == Mode::HostageRescue;
	Check( ok, "P15cm.1 FromSetting: hostage, HR, Rescue -> HostageRescue (known, spaces and case ignored)" );
	Missing missing = Missing::Escape;
	Check( FromMapName( "cs_office", missing ) == Mode::HostageRescue && missing == Missing::None && FromMapName( "CS_Italy", missing ) == Mode::HostageRescue, "P15cm.1 FromMapName: cs_ -> HostageRescue, nothing missing" );
	Resolution r = Resolve( "", "cs_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Prefix && r.missing == Missing::None && !r.spDowngraded && !r.ghost, "P15cm.1 Resolve: undefined on cs_x -> HostageRescue / prefix" );
	r = Resolve( "auto", "cs_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Prefix, "P15cm.1 Resolve: auto on cs_x -> HostageRescue / prefix" );
	r = Resolve( "hostage", "de_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Setting, "P15cm.1 Resolve: tf_mode hostage on de_x -> HostageRescue / setting (H1)" );
	r = Resolve( "rescue", "fy_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Setting, "P15cm.1 Resolve: tf_mode rescue on fy_x -> HostageRescue / setting" );
	r = Resolve( "ghost", "cs_x", true );
	Check( r.mode == Mode::HostageRescue && r.ghost && !r.ghostRefused, "P15cm.1 Resolve: Ghost on cs_x -> HostageRescue with the Rebels as ghosts (H2)" );
	r = Resolve( "", "cs_x", false );
	Check( r.mode == Mode::Classic && r.spDowngraded && r.requested == Mode::HostageRescue, "P15cm.1 Resolve: single-player cs_x -> Classic, downgraded, requested HostageRescue (H3)" );
	r = Resolve( "hostage", "de_x", false );
	Check( r.mode == Mode::Classic && r.spDowngraded && r.requested == Mode::HostageRescue, "P15cm.1 Resolve: single-player tf_mode hostage -> Classic, downgraded" );
	r = Resolve( "tdm", "cs_x", true );
	Check( r.mode == Mode::TeamDeathmatch, "P15cm.1 Resolve: Team Deathmatch on cs_x stays Team Deathmatch (the hostages are removed there)" );
	r = Resolve( "zombie", "cs_x", true, true );
	Check( r.mode == Mode::Zombie, "P15cm.1 Resolve: Zombie on cs_x stays Zombie" );
	Check( !strcmp( Name( Mode::HostageRescue ), "hostage-rescue" ) && (int)Mode::HostageRescue == 7, "P15cm.1 Name: hostage-rescue, wire value 7" );
	Check( HasTeams( Mode::HostageRescue ) && PlaysTeamRounds( Mode::HostageRescue ) && KeepsHostages( Mode::HostageRescue ) && !KeepsBombSites( Mode::HostageRescue ), "P15cm.1 HasTeams, PlaysTeamRounds, KeepsHostages of HostageRescue" );
	bool others = !KeepsHostages( Mode::Classic ) && !KeepsHostages( Mode::BombDefuse ) && !KeepsHostages( Mode::TeamDeathmatch ) && !KeepsHostages( Mode::FreeForAll ) && !KeepsHostages( Mode::Elimination )
		&& !KeepsHostages( Mode::VipAssassination ) && !KeepsHostages( Mode::Zombie ) && !KeepsHostages( (Mode)9 );
	Check( others, "P15cm.1 KeepsHostages: no other mode" );

	Check( tf_create_server::DefaultPlayFor( "cs_office" ) == tf_create_server::DefaultPlay::TeamRounds, "P15cm.1 DefaultPlayFor: cs_ is still listed as team rounds (H2)" );
	Check( tf_handshake::GameplayFor( Mode::HostageRescue ) == tf_handshake::Gameplay::TeamRounds, "P15cm.1 GameplayFor: HostageRescue -> team rounds, no new handshake key" );
	Check( tf_score_panel::PanelFor( 7, 1, true, false ) == tf_score_panel::Panel::Teams && tf_score_panel::PanelFor( 7, 2, true, false ) == tf_score_panel::Panel::Teams && tf_score_panel::PanelFor( 7, 0, true, false ) == tf_score_panel::Panel::None
		&& tf_score_panel::PanelFor( 7, 2, false, false ) == tf_score_panel::Panel::None && tf_score_panel::MiddleNumber( 7, 9 ) == 9, "P15cm.1 PanelFor mode 7: the team frames as the other team rounds, nothing in single-player; the best-of number shows" );
	Check( tf_spectate_rules::Applies( Mode::HostageRescue ), "P15cm.1 spectate Applies: HostageRescue" );
	Check( tf_name_tags::HudAllows( true, false, false, false, false, 0.0f, 7, 8 ) && !tf_name_tags::HudAllows( true, false, false, false, false, 0.0f, 8, 8 ), "P15cm.1 name tags: shown in mode 7 (a team mode), an unknown mode 8 still off" );
}
}

static void HostageSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestHostageZones();
	TestHostageFilter();
	TestHostageKiller();
	TestHostageTrait();
	TestDecideHostage();
	TestHostageMode();
	gEngfuncs.Con_Printf( "tf_hostage_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_Hostage_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_hostage_selftest", HostageSelfTest_f );
}

#endif // TF_DEV_TESTS
