/*
tf_zombie_selftest.cpp - tf_zombie_selftest console command (Tactical Force P15ci.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure Zombie rules (game_shared/tf_zombie_rules.h) and what P15ci.1 added to the game mode, Create server, vote and handshake rules.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_zombie_rules.h"
#include "tf_create_server.h"
#include "tf_game_mode.h"
#include "tf_map_vote.h"
#include "tf_handshake.h"
#include "tf_server_list.h"
#include "tf_teams.h"
#include "tf_round_rules.h"
#include "tf_score_panel.h"
#include "tf_vip_rules.h"
#include "tf_team_choice.h"
#include "tf_spectate_rules.h"
#include "tf_loadout_choice.h"
#include "bot/tf_bot_shieldcarry.h"
#include "tf_zombie_class.h"
#include "weapons/tf_speed.h"
#include "tf_zombie_hud.h"
#include <math.h>
#include <limits>
#include <string.h>
#include <string>
#include <vector>

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

namespace cs = tf_create_server;
using tf_game_mode::Mode;
using tf_round_rules::Winner;
using tf_round_rules::Why;

bool Is( const tf_round_rules::Decision &d, Winner w, Why y ) { return d.winner == w && d.why == y; }

void TestMapAllowsZombie( void )
{
	const char *const maps[] = { "de_dust2_cz", "CS_office", "as_oilrig", "zm_x", "ZM_Fort", "DE_Nuke", "fy_iceworld", "aim_map", "crossfire", "tf_arena", "", nullptr };
	const bool want[] = { true, true, true, true, true, true, false, false, false, false, false, false };
	bool ok = true, agree = true;
	for( int i = 0; i < 12; i++ )
	{
		ok = ok && tf_zombie_rules::MapAllowsZombie( maps[i] ) == want[i];
		agree = agree && tf_zombie_rules::MapAllowsZombie( maps[i] ) == cs::MapFits( cs::GamePlay::Zombie, maps[i] );
	}
	Check( ok, "MapAllowsZombie: de_ cs_ as_ zm_ (any case) yes; fy_ aim_ others empty nullptr no" );
	Check( agree, "MapAllowsZombie agrees with MapFits( Zombie ) over 12 names" );
	Check( !cs::MapFits( cs::GamePlay::Default, "zm_x" ) && !cs::MapFits( cs::GamePlay::Ghost, "zm_x" ) && !cs::MapFits( cs::GamePlay::TeamDeathmatch, "zm_x" ) && !cs::MapFits( cs::GamePlay::FreeForAll, "zm_x" ),
		"a zm_ map fits only Zombie (Default, TDM, FFA and Ghost keep their own map rules)" );
	Check( cs::MapFits( cs::GamePlay::Zombie, "as_oilrig" ) && !cs::MapFits( cs::GamePlay::Zombie, "fy_pool_day" ), "MapFits( Zombie ): as_ yes, fy_ no" );
}

void TestSideName( void )
{
	Check( !strcmp( tf_zombie_rules::SideName( 1 ), "Zombie" ) && !strcmp( tf_zombie_rules::SideName( 2 ), "Human" ) && !strcmp( tf_zombie_rules::SideName( 0 ), "" ) && !strcmp( tf_zombie_rules::SideName( 3 ), "" ) && !strcmp( tf_zombie_rules::SideName( -1 ), "" ),
		"SideName: 1 Zombie, 2 Human, anything else empty" );
	Check( tf_zombie_rules::kZombieTeam == (int)tf_teams::Team::Rebel && tf_zombie_rules::kHumanTeam == (int)tf_teams::Team::SpecialForce, "the sides ride on the Rebel and Special Force team numbers" );
	Check( tf_teams::FromDisplayName( "Zombie" ) == tf_teams::Team::Rebel && tf_teams::FromDisplayName( "human" ) == tf_teams::Team::SpecialForce && tf_teams::FromDisplayName( "Humans" ) == tf_teams::Team::Unassigned,
		"FromDisplayName: Zombie is the Rebel slot, Human (any case) the Special Force slot, exact" );
	Check( tf_teams::ShowTeamRow( true, "Zombie", 0 ) && tf_teams::ShowTeamRow( true, "Human", 0 ), "ShowTeamRow: both sides always show in a round game" );
}

void TestDecideZombie( void )
{
	using tf_zombie_rules::ZombieCounts;
	using tf_zombie_rules::DecideZombie;
	Check( Is( DecideZombie( { 0, 0, 0, 0, false }, false ), Winner::None, Why::None ) && Is( DecideZombie( { 0, 0, 0, 0, false }, true ), Winner::None, Why::None ), "decide: nobody on the Human side and nobody picked -> none (clock or not)" );
	Check( Is( DecideZombie( { 4, 4, 0, 0, false }, false ), Winner::None, Why::None ), "decide: not selected, the clock running -> none" );
	Check( Is( DecideZombie( { 4, 4, 0, 0, false }, true ), Winner::SpecialForce, Why::TimeUp ), "decide: not selected, the clock out with humans alive -> Human / time-up" );
	Check( Is( DecideZombie( { 4, 1, 2, 2, true }, true ), Winner::SpecialForce, Why::TimeUp ) && Is( DecideZombie( { 4, 1, 2, 2, true }, false ), Winner::None, Why::None ), "decide: selected, both sides alive: the clock out is a Human win, otherwise none" );
	Check( Is( DecideZombie( { 4, 0, 3, 3, true }, false ), Winner::Rebel, Why::HumansInfected ), "decide: selected and no human alive -> Zombie / humans-infected" );
	Check( Is( DecideZombie( { 4, 2, 3, 0, true }, false ), Winner::SpecialForce, Why::ZombiesEliminated ), "decide: selected and no zombie alive -> Human / zombies-eliminated" );
	Check( Is( DecideZombie( { 4, 0, 3, 3, true }, true ), Winner::Rebel, Why::HumansInfected ), "decide: the clock out with no human alive and zombies picked -> the Zombie side first" );
	Check( Is( DecideZombie( { 4, 0, 0, 0, false }, true ), Winner::Draw, Why::TimeUp ) && Is( DecideZombie( { 4, 0, 0, 0, false }, false ), Winner::None, Why::None ), "decide: nobody picked and every human dead: the clock ends it as a draw (never a hung round)" );
	Check( !strcmp( tf_round_rules::WhyName( Why::HumansInfected ), "humans-infected" ) && !strcmp( tf_round_rules::WhyName( Why::ZombiesEliminated ), "zombies-eliminated" ) && !strcmp( tf_round_rules::WhyName( Why::VipNotEscaped ), "vip-not-escaped" ),
		"WhyName: the two new reasons, the old ones unchanged" );
}

void TestFilterHumanLoadout( void )
{
	using namespace tf_loadout_choice;
	Loadout l = {};
	l.slot[(int)Slot::Primary] = FindByClassname( "weapon_ballisticshield" );
	l.count[(int)Slot::Primary] = 1;
	l.slot[(int)Slot::Secondary] = FindByClassname( "weapon_hkusp" );
	l.count[(int)Slot::Secondary] = 1;
	l.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
	l.count[(int)Slot::Melee] = 1;
	const bool had = l.slot[(int)Slot::Primary] && l.slot[(int)Slot::Secondary] && l.slot[(int)Slot::Melee];
	Check( had && tf_zombie_rules::FilterHumanLoadout( l ) == 1 && !l.slot[(int)Slot::Primary] && l.count[(int)Slot::Primary] == 0 && l.slot[(int)Slot::Secondary] && l.slot[(int)Slot::Melee],
		"FilterHumanLoadout: a shield Primary is cleared (slot and count), the other slots stay" );
	Loadout g = {};
	g.slot[(int)Slot::Primary] = FindByClassname( "weapon_ak47" );
	g.count[(int)Slot::Primary] = 1;
	Check( tf_zombie_rules::FilterHumanLoadout( g ) == 0 && g.slot[(int)Slot::Primary], "FilterHumanLoadout: a gun Primary is kept" );
	Loadout e = {};
	Check( tf_zombie_rules::FilterHumanLoadout( e ) == 0, "FilterHumanLoadout: an empty loadout is unchanged" );
}

void TestGameMode( void )
{
	using namespace tf_game_mode;
	bool known = false;
	Mode m;
	Check( IsZombieSetting( "zombie" ) && IsZombieSetting( " ZOMBIE " ) && IsZombieSetting( "Zombie\t" ) && !IsZombieSetting( "zombies" ) && !IsZombieSetting( "" ) && !IsZombieSetting( nullptr ) && !IsZombieSetting( "ghost" ), "IsZombieSetting: the word zombie, spaces and case ignored" );
	Check( (int)Mode::Zombie == 6 && !strcmp( Name( Mode::Zombie ), "zombie" ) && !strcmp( Name( (Mode)7 ), "" ), "Mode::Zombie is wire value 6, named zombie" );
	Resolution r = Resolve( "zombie", "de_dust2_cz", true );
	Check( r.mode == Mode::Zombie && r.source == Source::Setting && !r.spDowngraded && !r.zombieRefused && !r.ghost && r.missing == Missing::None, "Resolve( zombie, de_ map, mp ) -> Zombie" );
	Check( Resolve( " Zombie ", "AS_oilrig", true ).mode == Mode::Zombie && Resolve( "zombie", "cs_office", true ).mode == Mode::Zombie && Resolve( "zombie", "zm_x", true ).mode == Mode::Zombie, "Resolve: as_ cs_ zm_ maps and a spaced, cased setting fit" );
	r = Resolve( "zombie", "fy_pool_day", true );
	Check( r.mode == Mode::Elimination && r.zombieRefused && r.source == Source::Setting && !r.spDowngraded, "Resolve( zombie, fy_ map, mp ) -> the map's Default mode, zombieRefused" );
	r = Resolve( "zombie", "crossfire", true );
	Check( r.mode == Mode::Classic && r.zombieRefused, "Resolve( zombie, an unprefixed map, mp ) -> classic, zombieRefused" );
	r = Resolve( "zombie", "de_dust2_cz", false );
	Check( r.mode == Mode::Classic && r.spDowngraded && r.requested == Mode::Zombie && !r.zombieRefused, "Resolve( zombie, single-player ) -> Classic, spDowngraded, requested Zombie" );
	Check( Resolve( "", "zm_x", true ).mode == Mode::Classic && Resolve( "", "de_x", true ).mode == Mode::BombDefuse && Resolve( "ghost", "de_x", true ).ghost && !Resolve( "ghost", "zm_x", true ).ghost, "no prefix and no other setting plays Zombie (zm_ alone is classic); Ghost unchanged" );
	Check( FromSetting( "zombie", m, known ) == true && m == Mode::Classic && !known, "FromSetting( zombie ) is not a plain mode word (Resolve handles it before)" );
	Check( HasTeams( Mode::Zombie ) && PlaysTeamRounds( Mode::Zombie ) && !KeepsBombSites( Mode::Zombie ), "Zombie: has teams, plays team rounds, keeps no bomb site" );
	Check( tf_score_panel::PanelFor( 6, 2, true, false ) == tf_score_panel::Panel::Teams && tf_score_panel::PanelFor( 6, 2, false, false ) == tf_score_panel::Panel::None && tf_score_panel::MiddleNumber( 6, 9 ) == 9, "the top-centre score of a Zombie match is the team frames" );
	Check( tf_spectate_rules::Applies( Mode::Zombie ), "spectating: a Zombie round has the team-round spectate rules" );
}

void TestCreateServer( void )
{
	Check( !strcmp( cs::ModeName( cs::Mode::Zombie ), "Zombie" ) && !strcmp( cs::ModeSetting( cs::Mode::Zombie ), "zombie" ) && !strcmp( cs::ModeSetting( cs::Mode::Ghost ), "ghost" ), "Create server: Mode::Zombie name Zombie, setting zombie" );
	cs::Mode mm;
	Check( cs::ModeFromSaved( "Zombie", mm ) && mm == cs::Mode::Zombie, "ModeFromSaved( Zombie )" );
	cs::GamePlay g;
	Check( cs::GamePlayFromSaved( "zombie", g ) && g == cs::GamePlay::Zombie && cs::GamePlayFromSaved( "ZOMBIE", g ) && g == cs::GamePlay::Zombie && cs::GamePlayFromSaved( "Ghost", g ) && g == cs::GamePlay::Ghost, "GamePlayFromSaved: zombie, any case" );
	Check( cs::IsRoundBased( cs::GamePlay::Zombie ) && cs::ModeFor( cs::GamePlay::Zombie ) == cs::Mode::Zombie && cs::RoundsActive( cs::Mode::Zombie, "de_x" ) && cs::RoundsActive( cs::Mode::Zombie, "zm_x" ) && !cs::RoundsActive( cs::Mode::Zombie, "fy_x" ),
		"Zombie is round based; its Rounds rows are active on a fitting map only" );
	Check( cs::DefaultRoundSeconds( cs::GamePlay::Zombie ) == 180 && cs::kDefaultZombieRoundSeconds == 180 && cs::DefaultRoundSeconds( cs::GamePlay::Default ) == 150 && cs::DefaultRoundSeconds( cs::GamePlay::Ghost ) == 150 && !strcmp( cs::FormatRoundTime( 180 ).c_str(), "3:00" ),
		"DefaultRoundSeconds: Zombie 3:00, every other play 2:30" );
	cs::GameForm f = { "room", cs::GamePlay::Zombie, "de_dust2_cz", 9, 8, "", "3:00", 0, 10, false, 1 };
	cs::GamePlan p;
	Check( cs::PlanGame( f, true, p ) == cs::StartCheck::Ok && p.settings[0].name == "tf_mode" && p.settings[0].value == "zombie" && p.roundSeconds == 180 && p.settings[1].name == "tf_rounds_target" && p.settings[2].name == "mp_roundtime" && p.settings[2].value == "3",
		"PlanGame( Zombie ) sends tf_mode zombie, the rounds target and a 3 minute round" );
	f.roundTime = "2:00";
	Check( cs::PlanGame( f, true, p ) == cs::StartCheck::Ok && p.roundSeconds == 120 && p.settings[2].value == "2", "PlanGame( Zombie ): a typed time wins" );
	f.roundTime = "9:99";
	Check( cs::PlanGame( f, true, p ) == cs::StartCheck::BadRoundTime, "PlanGame( Zombie ): a bad time is refused" );
	f.roundTime = "3:00"; f.map = "fy_pool_day";
	Check( cs::PlanGame( f, true, p ) == cs::StartCheck::MapNotForPlay, "PlanGame( Zombie ) on an fy_ map -> MapNotForPlay" );
	char entry[64];
	Check( cs::MapEntry( "zm_x", entry, sizeof( entry )) > 0 && !strcmp( entry, "zm_x: deathmatch" ), "MapEntry( zm_ ) unchanged (Default plays deathmatch there)" );
	Check( tf_team_choice::RowActiveForCreate( cs::GamePlay::Zombie ) && !tf_team_choice::RowActiveForCreate( cs::GamePlay::FreeForAll ), "the team row (the look) is active for Zombie" );
	Check( tf_team_choice::RowActiveForJoin( true, tf_handshake::GameplayFor( Mode::Zombie )), "the join team row (the look) is active for a Zombie server (listed as team rounds)" );
}

void TestVote( void )
{
	using tf_create_server::GamePlay;
	Check( tf_map_vote::CurrentPlay( "zombie" ) == GamePlay::Zombie && tf_map_vote::CurrentPlay( "ZOMBIE" ) == GamePlay::Zombie && tf_map_vote::CurrentPlay( " zombie " ) == GamePlay::Zombie && tf_map_vote::CurrentPlay( "zombies" ) == GamePlay::Default,
		"current play: zombie (any case, spaces ignored) -> Zombie" );
	Check( tf_map_vote::kMaxPlayOptions == 5, "vote: five play options at most" );
	std::vector<GamePlay> p = tf_map_vote::PlayOptions( { "fy_x", "aim_y" } );
	Check( p.size() == 1 && p[0] == GamePlay::Default, "plays: only fy_ and aim_ maps -> Default only, Zombie not offered" );
	p = tf_map_vote::PlayOptions( { "zm_x" } );
	Check( p.size() == 1 && p[0] == GamePlay::Zombie, "plays: only a zm_ map -> Zombie alone" );
	p = tf_map_vote::PlayOptions( { "de_x", "zm_x" } );
	Check( p.size() == 5 && p.back() == GamePlay::Zombie, "plays: a de_ map offers all five, Zombie last" );
	const std::vector<std::string> inst = { "fy_pool_day", "de_dust2", "cs_office", "as_oilrig", "aim_x", "zm_a" };
	const std::vector<std::string> z = tf_map_vote::PickMaps( GamePlay::Zombie, inst, "as_oilrig", 1 );
	bool only = z.size() == 4 && z[0] == "as_oilrig";
	for( const std::string &m : z ) only = only && ( m == "de_dust2" || m == "cs_office" || m == "as_oilrig" || m == "zm_a" );
	const std::vector<std::string> z2 = tf_map_vote::PickMaps( GamePlay::Zombie, inst, "fy_pool_day", 1 );
	Check( only && z2.size() == 4 && z2[0] != "fy_pool_day", "pick: Zombie offers de_ cs_ as_ zm_ maps, a fitting current map first, an fy_ current map not offered" );
}

void TestHandshake( void )
{
	using namespace tf_handshake;
	static const char *const kFull = "\\sv_tf_handshake\\1\\sv_tf_version\\1.2.3\\sv_tf_client_min\\1.0.0\\sv_tf_client_below\\2.0.0\\sv_tf_gameplay\\Team rounds\\sv_tf_id\\0123456789abcdef";
	Answer a;
	Check( ParseAnswer( kFull, a ) && !a.zombie && !strcmp( DisplayName( a ), "Team rounds" ), "ParseAnswer: no sv_tf_zombie key (an older server): zombie false" );
	const std::string one = std::string( kFull ) + "\\sv_tf_zombie\\1";
	Check( ParseAnswer( one.c_str(), a ) && a.zombie && !a.ghost && !strcmp( DisplayName( a ), "Zombie" ) && a.gameplay == Gameplay::TeamRounds, "ParseAnswer: sv_tf_zombie 1 -> zombie, DisplayName Zombie, game play Team rounds" );
	const std::string zero = std::string( kFull ) + "\\sv_tf_zombie\\0", x = std::string( kFull ) + "\\sv_tf_zombie\\x", empty = std::string( kFull ) + "\\sv_tf_zombie\\";
	Check( ParseAnswer( zero.c_str(), a ) && !a.zombie && ParseAnswer( x.c_str(), a ) && !a.zombie && ParseAnswer( empty.c_str(), a ) && !a.zombie, "ParseAnswer: sv_tf_zombie 0, x or empty -> zombie false" );
	Check( !strcmp( kZombieKey, "sv_tf_zombie" ) && kFormat == 1, "the key name; the format stays 1" );
	Check( GameplayFor( Mode::Zombie ) == Gameplay::TeamRounds && !strcmp( GameplayName( GameplayFor( Mode::Zombie )), "Team rounds" ), "GameplayFor( Zombie ) is Team rounds (an older menu still lists the server)" );
	Answer g;
	memset( &g, 0, sizeof( g ));
	g.ghost = true;
	Check( !strcmp( DisplayName( g ), "Ghost" ), "DisplayName: Ghost unchanged" );
	tf_server_list::Row r{};
	r.state = tf_server_list::RowState::Ok;
	ParseAnswer( one.c_str(), r.answer );
	Check( tf_server_list::Model::Passes( r, "Zombie" ) && !tf_server_list::Model::Passes( r, "Team rounds" ) && tf_server_list::Model::Passes( r, "All" ), "server list filter: a Zombie server passes Zombie and All, not Team rounds" );
	Answer now = r.answer;
	now.zombie = false;
	char txt[96];
	Check( tf_server_list::ChangeText( r, now, txt, sizeof( txt )) > 0, "server list: a server that stopped playing Zombie reports a change" );
}

void TestShields( void )
{
	using namespace tf_bot;
	Check( !ShieldBotsAllowed( ShieldMapRule::Normal, false, false, true ) && ShieldBotsAllowed( ShieldMapRule::Normal, false, false, false ) && ShieldBotsAllowed( ShieldMapRule::Normal, false ), "ShieldBotsAllowed: a Zombie match -> none; the old forms unchanged" );
	Check( !strcmp( tf_vip_rules::BanContextForMode( 6 ), tf_vip_rules::kBanZombie ) && !strcmp( tf_vip_rules::BanContextForMode( 5 ), tf_vip_rules::kBanVip ) && !strcmp( tf_vip_rules::BanContextForMode( 0 ), "" ), "BanContextForMode: 6 zombie, 5 vip" );
	const tf_loadout_choice::Choice *shield = tf_loadout_choice::FindByClassname( "weapon_ballisticshield" );
	const tf_loadout_choice::Choice *awp = tf_loadout_choice::FindByClassname( "weapon_awp" );
	const tf_loadout_choice::Choice *ak = tf_loadout_choice::FindByClassname( "weapon_ak47" );
	Check( shield && awp && ak && tf_vip_rules::BannedChoiceIn( "zombie", *shield ) && !tf_vip_rules::BannedChoiceIn( "zombie", *awp ) && !tf_vip_rules::BannedChoiceIn( "zombie", *ak )
		&& tf_vip_rules::BannedChoiceIn( "vip", *shield ) && tf_vip_rules::BannedChoiceIn( "vip", *awp ) && !tf_vip_rules::BannedChoiceIn( "", *shield ) && !tf_vip_rules::BannedChoiceIn( nullptr, *shield ),
		"BannedChoiceIn: Zombie bans the shield only, the VIP context bans as before, no context bans nothing" );
	bool listed = tf_vip_rules::kShieldClassCount > 0;
	for( int i = 0; i < tf_vip_rules::kShieldClassCount; i++ )
	{
		bool in = false;
		for( int b = 0; b < tf_vip_rules::kBannedPrimaryCount; b++ )
			in = in || !strcmp( tf_vip_rules::kShieldClasses[i], tf_vip_rules::kBannedPrimaries[b] );
		listed = listed && in;
	}
	Check( listed, "every shield class of the Zombie ban is also in the VIP ban list" );
}

bool NearF( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

// P15ci.2: the class table
void TestClassTable( void )
{
	using namespace tf_zombie_class;
	int n = 0;
	const Def *t = Table( n );
	Check( n == 1 && (int)ClassId::Count == 1 && t, "class table: one row" );
	const Def *c = Find( ClassId::Classic );
	Check( c == &t[0] && c->id == ClassId::Classic && !strcmp( c->name, "Classic" ) && !strcmp( c->code, "zombie-classic" ) && !strcmp( c->modelKey, "zombie" ), "class table: the row is Classic, code zombie-classic, model key zombie" );
	Check( c->health == 2500 && c->firstBonusPerPlayer == 1000 && c->firstHealthMax == 8000, "class table: health 2500, first-zombie bonus 1000 per player capped at 8000 (Z13)" );
	Check( c->health <= tf_zombie_rules::kMaxWireHealth && c->firstHealthMax <= tf_zombie_rules::kMaxWireHealth, "class table: every health fits the wire" );
	Check( NearF( c->runSpeed, 250.0f ) && NearF( c->walkSpeed, 68.75f ) && NearF( c->crouchFactor, tf_speed::kGhostCrouchFactor ), "class table: run 250, walk 68.75, crouch the ghost's +10 % (Z22)" );
	Check( NearF( tf_speed::kMinCrouchSpeed * c->crouchFactor, 54.03f, 0.05f ), "class table: the crouch is 54.03 u/s" );
	Check( c->heal.delay == 3.0f && c->heal.period == 3.0f && c->heal.amount == 300, "class table: heal 300 HP every 3 s after 3 s still and unhurt (Z23)" );
	Check( c->skill.kind == SkillKind::Sprint && NearF( c->skill.speed, 275.0f ) && c->skill.duration == 10.0f && c->skill.cooldown == 20.0f && c->skill.healthCost == 500, "class table: the skill row (P15ci.4 uses it): Sprint 275 u/s, 10 s, 20 s cooldown, 500 HP" );
	Check( !strcmp( c->handModel, "models/weapons/zombie-classic/v_zombie-classic.mdl" ) && !strcmp( c->physKey, "1" ) && !strcmp( c->physKeySkill, "1s" ), "class table: the hand model and the physics keys" );
	bool sounds = c->handWall && c->handStab && c->handDeploy && c->regainSound;
	for( int i = 0; i < 2; i++ ) sounds = sounds && c->handSlash[i] && strlen( c->handSlash[i] ) < 64;
	for( int i = 0; i < 4; i++ ) sounds = sounds && c->handHit[i] && strlen( c->handHit[i] ) < 64;
	for( int i = 0; i < 5; i++ ) sounds = sounds && c->pain[i] && c->death[i] && strlen( c->pain[i] ) < 64 && strlen( c->death[i] ) < 64;
	Check( sounds && strlen( c->handWall ) < 64 && strlen( c->handStab ) < 64 && strlen( c->handDeploy ) < 64 && strlen( c->regainSound ) < 64, "class table: every sound path is set and under the engine's 64 characters" );
	bool unique = true;
	for( int i = 0; i < n; i++ )
		for( int j = i + 1; j < n; j++ )
			unique = unique && strcmp( t[i].code, t[j].code ) && strcmp( t[i].physKey, t[j].physKey );
	Check( unique, "class table: codes and keys are unique" );
	Check( !Find( (ClassId)1 ) && !Find( ClassId::Count ) && !Find( (ClassId)255 ), "class table: Find out of range gives nullptr" );
}

void TestFromPhysKey( void )
{
	using namespace tf_zombie_class;
	bool s = true;
	const Def *a = FromPhysKey( "1", s );
	Check( a && a->id == ClassId::Classic && !s, "FromPhysKey \"1\" is Classic, not in skill" );
	const Def *b = FromPhysKey( "1s", s );
	Check( b == a && s, "FromPhysKey \"1s\" is Classic in skill" );
	bool allNull = true;
	for( const char *v : { (const char *)nullptr, "", "0", "x", "11", "1S", "s" } )
	{
		s = true;
		allNull = allNull && !FromPhysKey( v, s ) && !s;
	}
	Check( allNull, "FromPhysKey nullptr, \"\", \"0\", \"x\", \"11\", \"1S\", \"s\" give nullptr and not in skill" );
	Check( !strcmp( HandModelFor( "1" ), a->handModel ) && !strcmp( HandModelFor( "1s" ), a->handModel ) && !HandModelFor( "0" ) && !HandModelFor( nullptr ), "HandModelFor: the hand of a zombie key, nullptr for anything else" );
}

void TestClampHealth( void )
{
	using tf_zombie_rules::ClampHealth;
	Check( ClampHealth( 0 ) == 1 && ClampHealth( -5 ) == 1 && ClampHealth( 1 ) == 1 && ClampHealth( 2500 ) == 2500 && ClampHealth( 8191 ) == 8191 && ClampHealth( 8192 ) == 8191 && ClampHealth( 9000 ) == 8191 && ClampHealth( 2000000000 ) == 8191,
		"ClampHealth: 0, -5 -> 1; 1, 2500, 8191 kept; 8192, 9000, 2e9 -> 8191" );
	using tf_zombie_rules::StockHealthByte;
	Check( StockHealthByte( -1 ) == 0 && StockHealthByte( 0 ) == 0 && StockHealthByte( 100 ) == 100 && StockHealthByte( 255 ) == 255 && StockHealthByte( 256 ) == 255 && StockHealthByte( 2500 ) == 255, "StockHealthByte: never negative, never above 255 (nothing wraps)" );
	Check( tf_zombie_rules::kMaxWireHealth == 8191 && tf_zombie_rules::kMaxWireHealth == ( 1 << 13 ) - 1, "kMaxWireHealth is the 14 signed bits of delta.lst" );
	Check( tf_zombie_hud::DisplayHealth( 255 ) == 255 && tf_zombie_hud::DisplayArmour( 100 ) == 100 && !tf_zombie_hud::IsZombie(), "zombie HUD: a client that is told nothing shows the stock health and armour" );
}

void TestHealStep( void )
{
	using namespace tf_zombie_rules;
	const tf_zombie_class::HealRow row = { 3.0f, 3.0f, 300 };
	{	// still and unhurt for 3 s: +300 at the first tick, the next only 3 s later
		HealClock c;
		int sum = 0;
		bool early = false, first = false;
		float firstAt = -1.0f, secondAt = -1.0f;
		int health = 1000;
		for( float t = 10.0f; t <= 17.0f; t += 0.05f )
		{
			const int add = HealStep( c, t, -1.0f, true, health, 2500, row );
			if( add > 0 )
			{
				if( firstAt < 0 ) firstAt = t; else if( secondAt < 0 ) secondAt = t;
				health += add;
				sum += add;
			}
			early = early || ( t < 12.9f && add > 0 );
			first = first || add == 300;
		}
		Check( !early && first && firstAt >= 12.95f && firstAt <= 13.1f && secondAt >= 15.95f && secondAt <= 16.1f && sum == 600, "HealStep: nothing for the first 3 s, +300 at 3 s, the next +300 3 s later" );
	}
	{	// hurt within 3 s: 0; hurt restarts the stretch
		HealClock c;
		HealStep( c, 10.0f, -1.0f, true, 1000, 2500, row );
		const int a = HealStep( c, 13.0f, 12.0f, true, 1000, 2500, row );
		const int b = HealStep( c, 14.9f, 12.0f, true, 1000, 2500, row );
		const int d = HealStep( c, 15.0f, 12.0f, true, 1000, 2500, row );
		Check( a == 0 && b == 0 && d == 300, "HealStep: hurt at 12 s: nothing at 13 s, nothing at 14.9 s, +300 at 15 s (3 s after the hit)" );
	}
	{	// moving: 0 and the stretch starts again
		HealClock c;
		HealStep( c, 10.0f, -1.0f, true, 1000, 2500, row );
		Check( HealStep( c, 12.5f, -1.0f, false, 1000, 2500, row ) == 0 && HealStep( c, 13.5f, -1.0f, true, 1000, 2500, row ) == 0 && HealStep( c, 16.4f, -1.0f, true, 1000, 2500, row ) == 0 && HealStep( c, 16.5f, -1.0f, true, 1000, 2500, row ) == 300,
			"HealStep: moving at 12.5 s: the 3 s start again from the next still frame (13.5 s -> 16.5 s)" );
	}
	{	// capped at max; at max 0
		HealClock c;
		HealStep( c, 10.0f, -1.0f, true, 2400, 2500, row );
		Check( HealStep( c, 13.0f, -1.0f, true, 2400, 2500, row ) == 100 && HealStep( c, 16.0f, -1.0f, true, 2500, 2500, row ) == 0 && HealStep( c, 20.0f, -1.0f, true, 2600, 2500, row ) == 0, "HealStep: capped at his start health (+100 from 2400 of 2500), 0 at or above it" );
	}
	{	// dead, NaN time, clock reset
		HealClock c;
		HealStep( c, 10.0f, -1.0f, true, 1000, 2500, row );
		const float nan = std::numeric_limits<float>::quiet_NaN();
		Check( HealStep( c, 14.0f, -1.0f, true, 0, 2500, row ) == 0 && c.quietSince < 0.0f, "HealStep: a dead zombie heals nothing and the clock resets" );
		HealStep( c, 20.0f, -1.0f, true, 1000, 2500, row );
		const float q = c.quietSince;
		Check( HealStep( c, nan, -1.0f, true, 1000, 2500, row ) == 0 && c.quietSince == q, "HealStep: a NaN time gives 0 and leaves the clock alone" );
	}
	Check( MaxSpeedCvarRaise( false, 100.0f ) == 0.0f && MaxSpeedCvarRaise( true, 320.0f ) == 0.0f && MaxSpeedCvarRaise( true, 275.0f ) == 0.0f && NearF( MaxSpeedCvarRaise( true, 250.0f ), 275.0f ) && NearF( MaxSpeedCvarRaise( true, 100.0f ), 275.0f ),
		"MaxSpeedCvarRaise: only in a match and only below 275 (the skill speed)" );
}

void TestZombieSpeed( void )
{
	using namespace tf_speed;
	const SpeedFactors z = FactorsFromKeys( "", "1" );
	Check( NearF( z.run * kBaseMaxSpeed, 250.0f, 0.01f ) && NearF( z.crouch, kGhostCrouchFactor ), "FactorsFromKeys( \"\", \"1\" ): run 250 u/s, crouch the ghost's factor" );
	Check( NearF( FactorsFromKeys( "0", "1s" ).run * kBaseMaxSpeed, 275.0f, 0.01f ) && NearF( FactorsFromKeys( nullptr, "1s" ).crouch, kGhostCrouchFactor ), "FactorsFromKeys: \"1s\" runs 275 u/s" );
	bool plain = true;
	for( const char *v : { (const char *)nullptr, "", "0", "x", "2" } )
	{
		const SpeedFactors f = FactorsFromKeys( "0", v );
		plain = plain && f.run == 1.0f && f.crouch == 1.0f;
	}
	Check( plain, "FactorsFromKeys: plain keys (nullptr, \"\", \"0\", \"x\", \"2\") leave the factors at 1" );
	const SpeedFactors g = FactorsFromKeys( "1", "1" );
	Check( NearF( g.run * kBaseMaxSpeed, kGhostRunSpeed, 0.01f ), "FactorsFromKeys: the ghost key wins (a player is never both)" );
	const SpeedFactors ghostOnly = FactorsFromKey( "1" );
	Check( FactorsFromKeys( "1", nullptr ).run == ghostOnly.run && FactorsFromKeys( "0", "0" ).run == 1.0f, "FactorsFromKeys: the ghost-only answers are unchanged" );
	// the knife has no weight penalty: the factor on the top speed gives exactly 250; crouched 54.03; walk 68.75; both below the run threshold
	const float top = EffectiveMaxSpeed( true, false, true, 0.0f, false, z.run );
	Check( NearF( top, 250.0f, 0.01f ), "EffectiveMaxSpeed with the knife and the zombie run factor is 250 u/s" );
	Check( NearF( top * CrouchMoveScale( top, z ), 54.03f, 0.05f ) && top * CrouchMoveScale( top, z ) < kRunThreshold && kMinMaxSpeed < kRunThreshold, "a crouched zombie runs at 54.03 u/s and a walking one at 68.75 u/s: both silent" );
	const float skillTop = EffectiveMaxSpeed( true, false, true, 0.0f, false, FactorsFromKeys( "0", "1s" ).run );
	Check( NearF( skillTop, 275.0f, 0.01f ) && NearF( top * CrouchMoveScale( top, z ), skillTop * CrouchMoveScale( skillTop, FactorsFromKeys( "0", "1s" )), 0.05f ), "the skill's 275 u/s run keeps the same 54.03 u/s crouch" );
	Check( EffectiveMaxSpeed( true, false, true, 0.0f, true, z.run ) == kFrozenSpeed && EffectiveMaxSpeed( false, false, true, 0.0f, false, z.run ) == 0.0f, "a frozen zombie keeps the 1 u/s freeze and a dead one 0" );
	Check( !FootstepHeard( false, 68.75f ) && !FootstepHeard( false, 54.03f ) && FootstepHeard( false, 250.0f ), "footsteps: the walk and the crouch are silent, the 250 run is heard" );
}

void ZombieSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestMapAllowsZombie();
	TestSideName();
	TestDecideZombie();
	TestFilterHumanLoadout();
	TestGameMode();
	TestCreateServer();
	TestVote();
	TestHandshake();
	TestShields();
	TestClassTable();
	TestFromPhysKey();
	TestClampHealth();
	TestHealStep();
	TestZombieSpeed();
	gEngfuncs.Con_Printf( "tf_zombie_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Zombie_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_zombie_selftest", ZombieSelfTest_f );
}

#endif // TF_DEV_TESTS
