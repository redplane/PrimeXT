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
#include "tf_zombie_assets.h"
#include "weapons/tf_speed.h"
#include "tf_zombie_hud.h"
#include "tf_scaled_text.h"
#include "tf_mission_result.h"
#include "tf_damage_kind.h"
#include "tf_knockback.h"
#include "weapons/tf_magazines.h"
#include "tf_weather_light.h"
#include "tf_sprint_fx.h"	// P15cr.1
#include "tf_sprint_fx_client.h"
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
	Check( (int)Mode::Zombie == 6 && !strcmp( Name( Mode::Zombie ), "zombie" ) && !strcmp( Name( (Mode)9 ), "" ), "Mode::Zombie is wire value 6, named zombie" );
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
	Check( cs::PlanGame( f, true, p ) == cs::StartCheck::Ok && p.settings[0].name == "tf_mode" && p.settings[0].value == "zombie" && p.roundSeconds == 180 && p.settings[1].name == "tf_rounds_target" && p.settings[2].name == "mp_roundtime" && p.settings[2].value == "0",
		"PlanGame( Zombie ) sends tf_mode zombie, the rounds target and the mode default round (0 = 3 minutes, P15cm.7)" );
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
	Check( n == 2 && (int)ClassId::Count == 2 && t, "class table: two rows (Classic, Nemesis: P15cs.1)" );
	const Def *c = Find( ClassId::Classic );
	Check( c == &t[0] && c->id == ClassId::Classic && !strcmp( c->name, "Classic" ) && !strcmp( c->code, "zombie-classic" ) && !strcmp( c->modelKey, "zombie" ), "class table: the row is Classic, code zombie-classic, model key zombie" );
	Check( c->health == 2500 && c->firstBonusPerPlayer == 1000 && c->firstHealthMax == 8000, "class table: health 2500, first-zombie bonus 1000 per player capped at 8000 (Z13)" );
	Check( c->health <= tf_zombie_rules::kMaxWireHealth && c->firstHealthMax <= tf_zombie_rules::kMaxWireHealth, "class table: every health fits the wire" );
	Check( NearF( c->runSpeed, 250.0f ) && NearF( c->walkSpeed, 68.75f ) && NearF( c->crouchFactor, tf_speed::kGhostCrouchFactor ), "class table: run 250, walk 68.75, crouch the ghost's +10 % (Z22)" );
	Check( NearF( tf_speed::kMinCrouchSpeed * c->crouchFactor, 54.03f, 0.05f ), "class table: the crouch is 54.03 u/s" );
	Check( c->heal.delay == 3.0f && c->heal.period == 3.0f && c->heal.amount == 300, "class table: heal 300 HP every 3 s after 3 s still and unhurt (Z23)" );
	Check( c->skill.kind == SkillKind::Sprint && NearF( c->skill.speed, 275.0f ) && c->skill.duration == 10.0f && c->skill.cooldown == 20.0f && c->skill.healthCost == 0, "class table: the skill row (P15ci.4 uses it): Sprint 275 u/s, 10 s, 20 s cooldown, 0 HP (P15cr.1: free)" );
	Check( !strcmp( c->handModel, "models/weapons/zombie-classic/v_zombie-classic.mdl" ) && !strcmp( c->physKey, "1" ) && !strcmp( c->physKeySkill, "1s" ), "class table: the hand model and the physics keys" );
	bool sounds = c->handWall && c->handStab && c->handDeploy && c->regainSound;
	for( int i = 0; i < 2; i++ ) sounds = sounds && c->handSlash[i] && strlen( c->handSlash[i] ) < 64;
	for( int i = 0; i < 4; i++ ) sounds = sounds && c->handHit[i] && strlen( c->handHit[i] ) < 64;
	for( int i = 0; i < 5; i++ ) sounds = sounds && c->pain[i] && c->death[i] && strlen( c->pain[i] ) < 64 && strlen( c->death[i] ) < 64;
	Check( sounds && strlen( c->handWall ) < 64 && strlen( c->handStab ) < 64 && strlen( c->handDeploy ) < 64 && strlen( c->regainSound ) < 64, "class table: every sound path is set and under the engine's 64 characters" );
	bool unique = true;
	for( int i = 0; i < n; i++ )
		for( int j = i + 1; j < n; j++ )
			unique = unique && strcmp( t[i].physKey, t[j].physKey ) && strcmp( t[i].physKeySkill, t[j].physKeySkill );
	Check( unique, "class table: the physics keys are unique (P15cs.1: the Nemesis shares the Classic code, model and hand, so the codes are not)" );
	Check( !Find( (ClassId)2 ) && !Find( ClassId::Count ) && !Find( (ClassId)255 ), "class table: Find out of range gives nullptr" );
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
	Check( ClampHealth( 0 ) == 1 && ClampHealth( -5 ) == 1 && ClampHealth( 1 ) == 1 && ClampHealth( 2500 ) == 2500 && ClampHealth( 10000 ) == 10000 && ClampHealth( 16383 ) == 16383 && ClampHealth( 16384 ) == 16383 && ClampHealth( 20000 ) == 16383 && ClampHealth( 2000000000 ) == 16383,
		"ClampHealth: 0, -5 -> 1; 1, 2500, 10000, 16383 kept; 16384, 20000, 2e9 -> 16383 (P15cs.1: 15 signed bits)" );
	using tf_zombie_rules::StockHealthByte;
	Check( StockHealthByte( -1 ) == 0 && StockHealthByte( 0 ) == 0 && StockHealthByte( 100 ) == 100 && StockHealthByte( 255 ) == 255 && StockHealthByte( 256 ) == 255 && StockHealthByte( 2500 ) == 255, "StockHealthByte: never negative, never above 255 (nothing wraps)" );
	Check( tf_zombie_rules::kMaxWireHealth == 16383 && tf_zombie_rules::kMaxWireHealth == ( 1 << 14 ) - 1, "kMaxWireHealth is the 15 signed bits of delta.lst (P15cs.1)" );
	{	// P15ci.5: a client that is told nothing: the live state is saved, cleared for the check and put back (a zombie host does not change the result)
		const tf_zombie_hud::State saved = tf_zombie_hud::Save();
		tf_zombie_hud::Reset();
		Check( tf_zombie_hud::DisplayHealth( 255 ) == 255 && tf_zombie_hud::DisplayArmour( 100 ) == 100 && !tf_zombie_hud::IsZombie(), "zombie HUD: a client that is told nothing shows the stock health and armour" );
		tf_zombie_hud::Restore( saved );
		Check( tf_zombie_hud::Save().health == saved.health && tf_zombie_hud::Save().phase == saved.phase && tf_zombie_hud::Save().skillState == saved.skillState, "zombie HUD: the live state is put back after the check" );
	}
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
		int health = 600;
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
		HealStep( c, 10.0f, -1.0f, true, 900, 2500, row );
		const int a = HealStep( c, 13.0f, 12.0f, true, 900, 2500, row );
		const int b = HealStep( c, 14.9f, 12.0f, true, 900, 2500, row );
		const int d = HealStep( c, 15.0f, 12.0f, true, 900, 2500, row );
		Check( a == 0 && b == 0 && d == 300, "HealStep: hurt at 12 s: nothing at 13 s, nothing at 14.9 s, +300 at 15 s (3 s after the hit)" );
	}
	{	// moving: 0 and the stretch starts again
		HealClock c;
		HealStep( c, 10.0f, -1.0f, true, 900, 2500, row );
		Check( HealStep( c, 12.5f, -1.0f, false, 900, 2500, row ) == 0 && HealStep( c, 13.5f, -1.0f, true, 900, 2500, row ) == 0 && HealStep( c, 16.4f, -1.0f, true, 900, 2500, row ) == 0 && HealStep( c, 16.5f, -1.0f, true, 900, 2500, row ) == 300,
			"HealStep: moving at 12.5 s: the 3 s start again from the next still frame (13.5 s -> 16.5 s)" );
	}
	{	// capped at max; at max 0
		HealClock c;
		HealStep( c, 10.0f, -1.0f, true, 1100, 2500, row );
		const int a = HealStep( c, 13.0f, -1.0f, true, 1100, 2500, row ), b = HealStep( c, 16.0f, -1.0f, true, 1250, 2500, row );
		Check( a == 150 && b == 0, "HealStep (P15cr.1): from 1100 of 2500 +150 at the first tick (to the cap 1250), then 0" );
		HealClock c2;
		HealStep( c2, 10.0f, -1.0f, true, 1000, 2500, row );
		Check( HealStep( c2, 13.0f, -1.0f, true, 1000, 2500, row ) == 250, "HealStep (P15cr.1): from 1000 of 2500 +250 (the cap, not +300)" );
		HealClock c3;
		HealStep( c3, 10.0f, -1.0f, true, 1300, 2500, row );
		Check( HealStep( c3, 13.0f, -1.0f, true, 1300, 2500, row ) == 0 && HealStep( c3, 20.0f, -1.0f, true, 2500, 2500, row ) == 0 && HealStep( c3, 30.0f, -1.0f, true, 1250, 2500, row ) == 0 && HealStep( c3, 40.0f, -1.0f, true, 2600, 2500, row ) == 0, "HealStep (P15cr.1): at 1250, 1300, 2500 and above of 2500: never heals" );
		HealClock c4;
		HealStep( c4, 10.0f, -1.0f, true, 2400, 5000, row );
		Check( HealStep( c4, 13.0f, -1.0f, true, 2400, 5000, row ) == 100, "HealStep (P15cr.1): a first zombie 2400 of 5000 gets +100 (to 2500)" );
	}
	{	// dead, NaN time, clock reset
		HealClock c;
		HealStep( c, 10.0f, -1.0f, true, 900, 2500, row );
		const float nan = std::numeric_limits<float>::quiet_NaN();
		Check( HealStep( c, 14.0f, -1.0f, true, 0, 2500, row ) == 0 && c.quietSince < 0.0f, "HealStep: a dead zombie heals nothing and the clock resets" );
		HealStep( c, 20.0f, -1.0f, true, 900, 2500, row );
		const float q = c.quietSince;
		Check( HealStep( c, nan, -1.0f, true, 900, 2500, row ) == 0 && c.quietSince == q, "HealStep: a NaN time gives 0 and leaves the clock alone" );
	}
	Check( MaxSpeedCvarRaise( false, 100.0f ) == 0.0f && MaxSpeedCvarRaise( true, 320.0f ) == 0.0f && MaxSpeedCvarRaise( true, 275.0f ) == 0.0f && NearF( MaxSpeedCvarRaise( true, 250.0f ), 275.0f ) && NearF( MaxSpeedCvarRaise( true, 100.0f ), 275.0f ),
		"MaxSpeedCvarRaise: only in a match and only below 275 (the skill speed)" );
}

void TestHealCap( void )
{
	using namespace tf_zombie_rules;
	Check( kHealCapPercent == 50 && HealCap( 2500 ) == 1250 && HealCap( 5000 ) == 2500 && HealCap( 8000 ) == 4000 && HealCap( 3001 ) == 1500 && HealCap( 0 ) == 0 && HealCap( -5 ) == 0 && HealCap( 1 ) == 0, "HealCap (P15cr.1): 2500 -> 1250, 5000 -> 2500, 8000 -> 4000, 3001 -> 1500, 0 and -5 -> 0" );
}

void TestSprintFx( void )
{
	using namespace tf_sprint_fx;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	{	// on at 10: 0 at the change, 0.5 at 0.15 s, 1 from 0.3 s
		Ramp r;
		Note( r, true, 10.0f );
		Check( NearF( Level( r, 10.0f ), 0.0f ) && NearF( Level( r, 10.15f ), 0.5f, 0.01f ) && NearF( Level( r, 10.3f ), 1.0f ) && NearF( Level( r, 20.0f ), 1.0f ) && NearF( FovAdd( r, 10.0f ), 0.0f ) && NearF( FovAdd( r, 11.0f ), 15.0f ), "SprintFx: on: level 0, 0.5 at 0.15 s, 1 from 0.3 s; the FOV add 0 then 15" );
		// off at 12: 1 -> 0.4 at 0.3 s, 0 from 0.5 s
		Note( r, false, 12.0f );
		Check( NearF( Level( r, 12.0f ), 1.0f ) && NearF( Level( r, 12.3f ), 0.4f, 0.01f ) && NearF( Level( r, 12.5f ), 0.0f ) && NearF( Level( r, 13.0f ), 0.0f ) && NearF( FovAdd( r, 13.0f ), 0.0f ), "SprintFx: off: 1 -> 0.4 at 0.3 s, 0 from 0.5 s, the view is exactly the player's after it" );
		const float before = Level( r, 20.0f );
		Note( r, false, 21.0f );
		Check( before == Level( r, 21.0f ) && !r.on, "SprintFx: the same value again changes nothing" );
	}
	{	// a flip mid-ramp is continuous
		Ramp r;
		Note( r, true, 5.0f );
		Note( r, false, 5.1f );	// level 1/3
		float worst = 0.0f;
		for( float t = 5.0f; t < 6.0f; t += 0.001f )
		{
			const float d = fabsf( Level( r, t + 0.001f ) - Level( r, t ));
			if( d > worst ) worst = d;
		}
		Check( worst < 0.05f && NearF( Level( r, 5.1f ), 0.3333f, 0.01f ), "SprintFx: a flip mid-ramp keeps the level (no jump above 0.05 between two 1 ms samples)" );
		Ramp q;
		Note( q, true, 1.0f );
		Note( q, false, 1.2f );
		Note( q, true, 1.3f );	// level 0.667 - 0.1/0.5 = 0.4667
		Check( NearF( Level( q, 1.3f ), 0.4667f, 0.01f ) && NearF( Level( q, 1.4f ), 0.8f, 0.01f ), "SprintFx: on -> off -> on: continuous from the current level" );
	}
	{	// NaN
		Ramp r;
		Note( r, true, nan );
		Check( !r.on && Level( r, nan ) == 0.0f && FovAdd( r, nan ) == 0.0f, "SprintFx: a NaN time is ignored and gives level 0" );
		Note( r, true, 1.0f );
		Check( Level( r, nan ) == 0.0f, "SprintFx: Level at a NaN time is 0" );
	}
	{	// streaks: always in the band, alpha 0 at level 0, <= 0.35, never in the centre
		bool band = true, alphaOk = true, zero = true, moved = false;
		for( int i = 0; i < kStreakCount; i++ )
			for( int k = 0; k < 50; k++ )
			{
				const float now = 3.0f + k * 0.0137f;
				const Streak s = StreakAt( i, now, 1.0f, 16.0f / 9.0f );
				const float r0 = sqrtf( powf(( s.x0 - 0.5f ) / 0.5f, 2.0f ) + powf(( s.y0 - 0.5f ) / 0.5f, 2.0f )), r1 = sqrtf( powf(( s.x1 - 0.5f ) / 0.5f, 2.0f ) + powf(( s.y1 - 0.5f ) / 0.5f, 2.0f ));
				if( r0 < kBandInner - 0.001f || r0 > kBandOuter + 0.001f || r1 < kBandInner - 0.001f || r1 > kBandOuter + 0.001f ) band = false;
				if( s.alpha < 0.0f || s.alpha > kStreakAlpha + 0.0001f ) alphaOk = false;
				if( StreakAt( i, now, 0.0f, 1.0f ).alpha != 0.0f ) zero = false;
				if( StreakAt( i, now + 0.1f, 1.0f, 1.0f ).x1 != s.x1 ) moved = true;
			}
		Check( band && alphaOk && zero && moved, "SprintFx: 24 streaks x 50 times: inside radius 0.42..0.75, alpha 0 at level 0 and at most 0.35, and they move" );
		Check( StreakAt( -1, 1.0f, 1.0f, 1.0f ).alpha == 0.0f && StreakAt( kStreakCount, 1.0f, 1.0f, 1.0f ).alpha == 0.0f && StreakAt( 0, nan, 1.0f, 1.0f ).alpha == 0.0f, "SprintFx: an index out of range or a NaN time gives no streak" );
	}
}

void TestSkillClock( void )
{
	using namespace tf_zombie_class;
	const SkillRow row = Find( ClassId::Classic )->skill;	// Sprint, 10 s, 20 s, 0 HP (P15cr.1)
	const float nan = std::numeric_limits<float>::quiet_NaN();
	{	// Ready -> Started at 501 HP, Active until +10
		SkillClock c;
		Check( c.state == SkillState::Ready && SkillTimeLeft( c, 0.0f ) == 0.0f, "SkillClock: a new clock is Ready, 0 s left" );
		Check( SkillTry( c, 100.0f, 501, row ) == SkillResult::Started && c.state == SkillState::Active && NearF( c.until, 110.0f ), "SkillTry: Ready and 501 HP starts, Active until +10 s" );
		Check( SkillActiveAt( c, 109.9f ) && !SkillActiveAt( c, 110.0f ) && NearF( SkillTimeLeft( c, 104.0f ), 6.0f ), "SkillActiveAt / SkillTimeLeft: Active up to the end, 6 s left at +4" );
		Check( SkillTry( c, 105.0f, 5000, row ) == SkillResult::NotReady && c.state == SkillState::Active && NearF( c.until, 110.0f ), "SkillTry: a press while Active is NotReady and changes nothing" );
		SkillTick( c, 109.99f, row );
		Check( c.state == SkillState::Active, "SkillTick: still Active just before the end" );
		SkillTick( c, 110.0f, row );
		Check( c.state == SkillState::Cooldown && NearF( c.until, 130.0f ), "SkillTick: Active -> Cooldown at +10, until +30" );
		Check( SkillTry( c, 115.0f, 5000, row ) == SkillResult::NotReady && c.state == SkillState::Cooldown && NearF( SkillTimeLeft( c, 115.0f ), 15.0f ), "SkillTry: a press in the cooldown is NotReady, 15 s left" );
		SkillTick( c, 129.99f, row );
		Check( c.state == SkillState::Cooldown, "SkillTick: still Cooldown just before +30" );
		SkillTick( c, 130.0f, row );
		Check( c.state == SkillState::Ready && SkillTimeLeft( c, 130.0f ) == 0.0f, "SkillTick: Cooldown -> Ready at +30 (10 s sprint + 20 s cooldown)" );
	}
	{	// a late tick walks through both states: the cooldown counts from the end of the sprint, not from the tick
		SkillClock c;
		SkillTry( c, 0.0f, 1000, row );
		SkillTick( c, 40.0f, row );
		Check( c.state == SkillState::Ready, "SkillTick: one tick long after both ends goes straight to Ready" );
		SkillTry( c, 0.0f, 1000, row );
		SkillTick( c, 12.0f, row );
		Check( c.state == SkillState::Cooldown && NearF( c.until, 30.0f ), "SkillTick: a tick at +12 leaves the cooldown ending at +30, not +32" );
	}
	{	// the press itself ticks the clock: a press at +30 on a clock nobody ticked starts again
		SkillClock c;
		SkillTry( c, 0.0f, 1000, row );
		Check( SkillTry( c, 30.5f, 1000, row ) == SkillResult::Started && NearF( c.until, 40.5f ), "SkillTry: a press after the whole cooldown (clock never ticked) starts again" );
	}
	{	// P15cr.1: the Classic sprint is free: any health starts it
		const int hp[3] = { 1, 500, 2500 };
		for( int k = 0; k < 3; k++ )
		{
			SkillClock c;
			Check( SkillTry( c, 1.0f, hp[k], row ) == SkillResult::Started && c.state == SkillState::Active, "SkillTry (P15cr.1): the free sprint starts at 1, 500 and 2500 HP" );
		}
	}
	{	// the generic rule stays for a row with a cost: strictly above the cost
		SkillRow paid = row;
		paid.healthCost = 500;
		SkillClock c;
		Check( SkillTry( c, 1.0f, 500, paid ) == SkillResult::NoHealth && c.state == SkillState::Ready, "SkillTry: a row with cost 500: 500 HP is refused (NoHealth), the clock stays Ready" );
		Check( SkillTry( c, 1.0f, 10, paid ) == SkillResult::NoHealth && SkillTry( c, 1.0f, 0, paid ) == SkillResult::NoHealth && SkillTry( c, 1.0f, -5, paid ) == SkillResult::NoHealth && c.state == SkillState::Ready, "SkillTry: a row with a cost: 10, 0 and negative HP are refused" );
		Check( SkillTry( c, 1.0f, 501, paid ) == SkillResult::Started, "SkillTry: a row with cost 500: 501 HP starts" );
	}
	{	// NotReady comes before NoHealth (a cooldown with low health is NotReady)
		SkillClock c;
		SkillTry( c, 0.0f, 1000, row );
		SkillRow paid = row;
		paid.healthCost = 500;
		Check( SkillTry( c, 1.0f, 10, paid ) == SkillResult::NotReady, "SkillTry: Active with 10 HP on a row with a cost is NotReady (the clock is asked first)" );
	}
	{	// NaN keeps the state
		SkillClock c;
		Check( SkillTry( c, nan, 1000, row ) == SkillResult::NotReady && c.state == SkillState::Ready, "SkillTry: a NaN time is NotReady and starts nothing" );
		SkillTry( c, 0.0f, 1000, row );
		SkillTick( c, nan, row );
		Check( c.state == SkillState::Active && NearF( c.until, 10.0f ) && !SkillActiveAt( c, nan ), "SkillTick: a NaN time keeps Active; SkillActiveAt(NaN) is false" );
		SkillTick( c, 10.0f, row );
		SkillTick( c, nan, row );
		Check( c.state == SkillState::Cooldown, "SkillTick: a NaN time keeps Cooldown" );
	}
	{	// Reset from each state
		SkillClock a, b;
		SkillTry( a, 0.0f, 1000, row );
		SkillTry( b, 0.0f, 1000, row );
		SkillTick( b, 10.0f, row );
		SkillReset( a );
		SkillReset( b );
		SkillClock r;
		SkillReset( r );
		Check( a.state == SkillState::Ready && b.state == SkillState::Ready && r.state == SkillState::Ready && a.until == 0.0f && b.until == 0.0f, "SkillReset: from Active, Cooldown and Ready back to Ready" );
		Check( SkillTry( b, 11.0f, 1000, row ) == SkillResult::Started, "SkillReset: the cooldown is gone, a press starts at once" );
	}
	{	// no skill
		SkillClock c;
		SkillRow none = row;
		none.kind = SkillKind::None;
		Check( SkillTry( c, 0.0f, 100000, none ) == SkillResult::NoSkill && c.state == SkillState::Ready, "SkillTry: SkillKind::None is NoSkill" );
	}
}

void TestSkillText( void )
{
	using namespace tf_zombie_class;
	char b[48];
	SkillText( 1, 73, b, sizeof( b ));
	Check( !strcmp( b, "SPRINT 7.3" ), "SkillText: Active 7.3 s -> SPRINT 7.3" );
	SkillText( 1, 100, b, sizeof( b ));
	Check( !strcmp( b, "SPRINT 10.0" ), "SkillText: Active 10 s -> SPRINT 10.0" );
	SkillText( 1, 5, b, sizeof( b ));
	Check( !strcmp( b, "SPRINT 0.5" ), "SkillText: Active 0.5 s -> SPRINT 0.5" );
	SkillText( 2, 120, b, sizeof( b ));
	Check( !strcmp( b, "READY IN 12" ), "SkillText: Cooldown 12.0 s -> READY IN 12" );
	SkillText( 2, 121, b, sizeof( b ));
	Check( !strcmp( b, "READY IN 13" ), "SkillText: Cooldown 12.1 s rounds up -> READY IN 13" );
	SkillText( 0, 0, b, sizeof( b ));
	Check( !strcmp( b, "READY" ), "SkillText: Ready -> READY" );
	SkillText( 2, -5, b, sizeof( b ));
	Check( !strcmp( b, "READY IN 0" ), "SkillText: a negative time counts as 0" );
	Check( SkillText( 1, 50, nullptr, 10 ) == 0 && SkillText( 1, 50, b, 0 ) == 0, "SkillText: no buffer, no write" );
	char small[6];
	Check( SkillText( 1, 73, small, sizeof( small )) == 5 && !strcmp( small, "SPRIN" ), "SkillText: a small buffer is cut and terminated" );
	Check( !strcmp( SkillCueText( 1 ), "SKILL NOT READY" ) && !strcmp( SkillCueText( 2 ), "NOT ENOUGH HEALTH" ) && !SkillCueText( 0 ) && !SkillCueText( 3 ), "SkillCueText: cue 1 not ready, 2 not enough health, others none" );
	const Def *c = Find( ClassId::Classic );
	Check( c->skillSound && !strcmp( c->skillSound, "zombie/classic/skill.wav" ) && strlen( c->skillSound ) < 64, "class table: the skill sound is zombie/classic/skill.wav" );
	Check( tf_zombie_hud::SkillState() == 0 && tf_zombie_hud::SkillLeft() == 0.0f, "tf_zombie_hud: no skill state before any message" );
}

void TestZombieSpeed( void )
{
	using namespace tf_speed;
	const SpeedFactors z = FactorsFromKeys( "", "1" );
	Check( NearF( z.run * kBaseMaxSpeed, 250.0f, 0.01f ) && NearF( z.crouch, kGhostCrouchFactor ), "FactorsFromKeys( \"\", \"1\" ): run 250 u/s, crouch the ghost's factor" );
	Check( NearF( FactorsFromKeys( "0", "1s" ).run * kBaseMaxSpeed, 275.0f, 0.01f ) && NearF( FactorsFromKeys( nullptr, "1s" ).crouch, kGhostCrouchFactor ), "FactorsFromKeys: \"1s\" runs 275 u/s" );
	bool plain = true;
	for( const char *v : { (const char *)nullptr, "", "0", "x", "3" } )
	{
		const SpeedFactors f = FactorsFromKeys( "0", v );
		plain = plain && f.run == 1.0f && f.crouch == 1.0f;
	}
	Check( plain, "FactorsFromKeys: plain keys (nullptr, \"\", \"0\", \"x\", \"3\") leave the factors at 1" );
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

// ---- P15ci.3 ----
void TestCountdownSound( void )
{
	using namespace tf_zombie_rules;
	bool none = true, paths = true;
	for( int n = 20; n >= 11; n-- )
		none = none && CountdownSoundFor( n ) == nullptr;
	for( int n = 10; n >= 1; n-- )
	{
		char want[64];
		snprintf( want, sizeof( want ), "zombie/countdown/%d.wav", n );
		const char *got = CountdownSoundFor( n );
		paths = paths && got && !strcmp( got, want );
	}
	Check( none, "CountdownSoundFor: 20 to 11 have no sound" );
	Check( paths, "CountdownSoundFor: 10 to 1 are zombie/countdown/<n>.wav" );
	Check( CountdownSoundFor( 0 ) == nullptr && CountdownSoundFor( -1 ) == nullptr && CountdownSoundFor( 1000 ) == nullptr, "CountdownSoundFor: 0, -1 and 1000 have none" );
	int playing = 0;
	for( int n = kCountdownSeconds; n >= 0; n-- )
		playing += CountdownSoundFor( n ) ? 1 : 0;
	Check( playing == 10 && kCountdownSoundFrom == 10 && kCountdownSeconds == 20, "the countdown is 20 s and exactly 10 of its seconds play a sound (10 to 1)" );
}

void TestRoundSounds( void )
{
	using namespace tf_zombie_rules;
	bool ok = true;
	for( int i = 0; i < kInfectedSoundCount; i++ ) ok = ok && InfectedSound( i ) && strlen( InfectedSound( i )) < 60;
	for( int i = 0; i < kAppearSoundCount; i++ ) ok = ok && AppearSound( i ) && strlen( AppearSound( i )) < 60;
	Check( ok && !InfectedSound( -1 ) && !InfectedSound( kInfectedSoundCount ) && !AppearSound( -1 ) && !AppearSound( kAppearSoundCount ), "the infected (4) and appear (5) sounds: set, short paths, nullptr out of range" );
	Check( strcmp( WinSound( true ), WinSound( false )) != 0 && !strcmp( WinSound( true ), "zombie/win_zombie.wav" ) && !strcmp( WinSound( false ), "zombie/win_human.wav" ), "WinSound: one file per side" );
	Check( (int)tf_mission_result::Result::ZombieWin == 3 && (int)tf_mission_result::Result::HumanWin == 4 && (int)tf_mission_result::Result::Failed == 2, "the winner images are the wire values 3 (zombie_win) and 4 (human_win), after the P15h ones" );
}

void TestFirstZombieCount( void )
{
	using tf_zombie_rules::FirstZombieCount;
	const int in[] = { -1, 0, 1, 2, 8, 9, 15, 16, 29, 30, 32 };
	const int want[] = { 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4 };
	bool ok = true;
	for( size_t i = 0; i < sizeof( in ) / sizeof( in[0] ); i++ )
		ok = ok && FirstZombieCount( in[i] ) == want[i];
	Check( ok, "FirstZombieCount: -1, 0, 1 -> 0; 2, 8 -> 1; 9, 15 -> 2; 16, 29 -> 3; 30, 32 -> 4" );
}

void TestPickFirstZombies( void )
{
	using tf_zombie_rules::PickFirstZombies;
	const int cand[] = { 1, 2, 3, 4, 5, 6 };
	const float rolls[] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int out[4] = {};
	// no repeats, always from the candidates
	{
		bool ok = true;
		for( int a = 0; a < 6; a++ )
			for( int b = 0; b < 5; b++ )
			{
				const float r[] = { a / 6.0f + 0.01f, b / 5.0f + 0.01f, 0.5f, 0.5f };
				const int n = PickFirstZombies( cand, 6, 3, nullptr, 0, r, out );
				ok = ok && n == 3 && out[0] != out[1] && out[0] != out[2] && out[1] != out[2];
				for( int k = 0; k < n; k++ )
					ok = ok && out[k] >= 1 && out[k] <= 6;
			}
		Check( ok, "PickFirstZombies: 3 distinct picks from the candidates, for every pair of rolls" );
	}
	// the previous round's first zombies are skipped while enough others remain
	{
		const int prev[] = { 1, 2 };
		bool ok = true;
		for( int a = 0; a < 10; a++ )
		{
			const float r[] = { a / 10.0f, ( 9 - a ) / 10.0f, 0.3f, 0.3f };
			const int n = PickFirstZombies( cand, 6, 2, prev, 2, r, out );
			ok = ok && n == 2 && out[0] > 2 && out[1] > 2;
		}
		Check( ok, "PickFirstZombies: the previous first zombies (1, 2) are skipped while 4 others remain" );
	}
	// the pool of others is too small: it is used up, then the previous ones fill in
	{
		const int prev[] = { 1, 2, 3, 4 };
		const int n = PickFirstZombies( cand, 6, 4, prev, 4, rolls, out );
		int others = 0;
		for( int k = 0; k < n; k++ ) others += ( out[k] == 5 || out[k] == 6 ) ? 1 : 0;
		Check( n == 4 && others == 2 && out[0] > 4 && out[1] > 4, "PickFirstZombies: 2 others first (5, 6), then 2 of the previous ones when 4 are needed" );
	}
	{
		const int prev[] = { 1, 2, 3 };
		const int three[] = { 1, 2, 3 };
		const int n = PickFirstZombies( three, 3, 2, prev, 3, rolls, out );
		Check( n == 2 && out[0] != out[1], "PickFirstZombies: every candidate was first last round: it still picks (2 distinct)" );
	}
	// clamps
	Check( PickFirstZombies( cand, 6, 9, nullptr, 0, rolls, out ) == 4, "PickFirstZombies: a count above 4 is clamped to 4" );
	Check( PickFirstZombies( cand, 2, 3, nullptr, 0, rolls, out ) == 2, "PickFirstZombies: a count above the candidates is clamped to them" );
	Check( PickFirstZombies( cand, 0, 1, nullptr, 0, rolls, out ) == 0 && PickFirstZombies( cand, 6, 0, nullptr, 0, rolls, out ) == 0 && PickFirstZombies( nullptr, 6, 1, nullptr, 0, rolls, out ) == 0, "PickFirstZombies: nothing to pick, count 0 or no candidates -> 0" );
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float bad[] = { nan, 5.0f, -1.0f, 2.0f };
	const int n = PickFirstZombies( cand, 6, 3, nullptr, 0, bad, out );
	bool inRange = n == 3 && out[0] != out[1] && out[1] != out[2] && out[0] != out[2];
	for( int k = 0; k < n; k++ ) inRange = inRange && out[k] >= 1 && out[k] <= 6;
	Check( inRange, "PickFirstZombies: a NaN, negative or above-1 roll still picks distinct candidates" );
	// a fair spread: 6000 rolls over 6 candidates, each about a sixth
	int hist[7] = {};
	for( int k = 0; k < 6000; k++ )
	{
		const float r[] = { ( k % 1000 ) / 1000.0f + 0.0005f, 0.0f, 0.0f, 0.0f };
		PickFirstZombies( cand, 6, 1, nullptr, 0, r, out );
		hist[out[0]]++;
	}
	bool even = true;
	for( int c = 1; c <= 6; c++ ) even = even && hist[c] > 900 && hist[c] < 1100;
	Check( even, "PickFirstZombies: an even roll gives every candidate about a sixth of the picks" );
}

void TestFirstZombieHealth( void )
{
	using tf_zombie_rules::FirstZombieHealth;
	const tf_zombie_class::Def *d = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	const int base = d->health, bonus = d->firstBonusPerPlayer, cap = d->firstHealthMax;
	Check( FirstZombieHealth( base, bonus, cap, 2, 0 ) == 3500, "FirstZombieHealth: 2 players: 2500 + 1000 = 3500" );
	Check( FirstZombieHealth( base, bonus, cap, 10, 0 ) == 8000, "FirstZombieHealth: 10 players: 2500 + 9000 is capped at 8000" );
	Check( FirstZombieHealth( base, bonus, cap, 6, 0 ) == 7500 && FirstZombieHealth( base, bonus, cap, 7, 0 ) == 8000, "FirstZombieHealth: 6 players 7500, 7 players 8000 (the cap)" );
	Check( FirstZombieHealth( base, bonus, cap, 10, 1 ) == 8000 && FirstZombieHealth( base, bonus, cap, 6, 1 ) == 6500, "FirstZombieHealth: picked-so-far lowers it by 1000 each (the 2nd of 6: 6500)" );
	Check( FirstZombieHealth( base, bonus, cap, 1, 0 ) == base && FirstZombieHealth( base, bonus, cap, 0, 0 ) == base && FirstZombieHealth( base, bonus, cap, 3, 5 ) == base, "FirstZombieHealth: never below the class health" );
	Check( FirstZombieHealth( base, bonus, cap, 2000000000, 0 ) == cap, "FirstZombieHealth: a huge player count does not overflow (the cap)" );
	Check( cap <= tf_zombie_rules::kMaxWireHealth, "FirstZombieHealth: the cap fits the wire" );
}

void TestInfectsOnHit( void )
{
	using tf_zombie_rules::InfectsOnHit;
	int infects = 0;
	bool onlyAllTrue = true;
	for( int m = 0; m < 8; m++ )
	{
		const bool a = ( m & 1 ) != 0, b = ( m & 2 ) != 0, c = ( m & 4 ) != 0;
		const bool r = InfectsOnHit( a, b, c );
		infects += r ? 1 : 0;
		onlyAllTrue = onlyAllTrue && ( r == ( a && b && c ));
	}
	Check( infects == 1 && onlyAllTrue, "InfectsOnHit: of the 8 combinations of the three inputs only all-true infects (armour and hit group are not inputs)" );
}

void TestDropsOnZombify( void )
{
	using tf_zombie_rules::ZombifyCause;
	using tf_zombie_rules::DropsWeaponsOnZombify;
	using tf_zombie_type::RoundKind;
	Check( DropsWeaponsOnZombify( RoundKind::Classic, ZombifyCause::Infect ), "DropsWeaponsOnZombify: Classic + Infect drops" );
	Check( DropsWeaponsOnZombify( RoundKind::Classic, ZombifyCause::First ), "DropsWeaponsOnZombify: Classic + First drops (Q9)" );
	Check( !DropsWeaponsOnZombify( RoundKind::Classic, ZombifyCause::Test ) && !DropsWeaponsOnZombify( RoundKind::Classic, ZombifyCause::SurvivorRound ) && !DropsWeaponsOnZombify( RoundKind::Classic, ZombifyCause::Nemesis ), "DropsWeaponsOnZombify: Classic + Test / SurvivorRound / Nemesis does not" );
	bool anyOther = false;
	for( int c = 0; c < 5; c++ )
	{
		anyOther = anyOther || DropsWeaponsOnZombify( RoundKind::Survivor, (ZombifyCause)c ) || DropsWeaponsOnZombify( RoundKind::Nemesis, (ZombifyCause)c );
	}
	Check( !anyOther, "DropsWeaponsOnZombify: a Survivor or Nemesis round never drops, whatever the cause" );
	Check( tf_zombie_rules::CauseFromWhy( "first" ) == ZombifyCause::First && tf_zombie_rules::CauseFromWhy( "infect" ) == ZombifyCause::Infect
		&& tf_zombie_rules::CauseFromWhy( "survivor-round" ) == ZombifyCause::SurvivorRound && tf_zombie_rules::CauseFromWhy( "nemesis" ) == ZombifyCause::Nemesis, "CauseFromWhy: the four callers' texts" );
	Check( tf_zombie_rules::CauseFromWhy( "test" ) == ZombifyCause::Test && tf_zombie_rules::CauseFromWhy( "" ) == ZombifyCause::Test && tf_zombie_rules::CauseFromWhy( nullptr ) == ZombifyCause::Test, "CauseFromWhy: test, empty and null are Test" );
}

void TestHumanDamageHurtsZombie( void )
{
	using tf_damage_kind::Kind;
	using tf_zombie_rules::HumanDamageHurtsZombie;
	Check( HumanDamageHurtsZombie( Kind::Bullet ) && HumanDamageHurtsZombie( Kind::Melee ) && HumanDamageHurtsZombie( Kind::Explosion ) && HumanDamageHurtsZombie( Kind::Concussion ), "HumanDamageHurtsZombie: bullet, melee, explosion (the frag) and concussion (the flashbang) hurt" );
	Check( HumanDamageHurtsZombie( Kind::Other ) && !HumanDamageHurtsZombie( Kind::Count ) && !HumanDamageHurtsZombie( (Kind)200 ), "HumanDamageHurtsZombie: another kind keeps the default (hurts), a value outside the enum does not" );
}

void TestSidesMayHurt( void )
{
	using tf_zombie_rules::SidesMayHurt;
	const int Z = tf_zombie_rules::kZombieTeam, H = tf_zombie_rules::kHumanTeam;
	Check( !SidesMayHurt( H, H, false ) && !SidesMayHurt( Z, Z, false ), "SidesMayHurt: the same side never (human on human, zombie on zombie)" );
	Check( SidesMayHurt( H, Z, false ), "SidesMayHurt: a human on a zombie" );
	Check( !SidesMayHurt( Z, H, false ), "SidesMayHurt: a zombie on a human is refused (the infection is not damage)" );
	Check( SidesMayHurt( H, H, true ) && SidesMayHurt( Z, Z, true ), "SidesMayHurt: self damage is allowed" );
	Check( SidesMayHurt( 0, H, false ) && SidesMayHurt( Z, 0, false ) && SidesMayHurt( 3, 4, false ), "SidesMayHurt: a player with no side keeps the default answer" );
}

void TestCentreText( void )
{
	using tf_zombie_rules::CentreText;
	char b[64];
	Check( CentreText( 1, 20, b, sizeof( b )) > 0 && !strcmp( b, "Zombies appear in 20" ) && CentreText( 1, 1, b, sizeof( b )) > 0 && !strcmp( b, "Zombies appear in 1" ), "CentreText: countdown 20 and 1: Zombies appear in N" );
	Check( CentreText( 1, 0, b, sizeof( b )) == 0 && !b[0] && CentreText( 1, -3, b, sizeof( b )) == 0, "CentreText: no text at 0 seconds or below" );
	Check( CentreText( 2, 0, b, sizeof( b )) > 0 && !strcmp( b, "Waiting for players" ), "CentreText: waiting for players" );
	Check( CentreText( 0, 5, b, sizeof( b )) == 0 && CentreText( 3, 5, b, sizeof( b )) == 0 && CentreText( 9, 5, b, sizeof( b )) == 0, "CentreText: no live round, selected, or an unknown phase: nothing" );
	char tiny[6];
	CentreText( 1, 12, tiny, sizeof( tiny ));
	Check( strlen( tiny ) == 5 && CentreText( 1, 5, nullptr, 8 ) == 0 && CentreText( 1, 5, b, 0 ) == 0, "CentreText: a small buffer is cut and terminated, a null buffer or size 0 gives 0" );
	using tf_zombie_rules::WirePhase;
	using tf_zombie_rules::ZPhase;
	Check( WirePhase( false, ZPhase::Live ) == 0 && WirePhase( true, ZPhase::Countdown ) == 1 && WirePhase( true, ZPhase::Waiting ) == 2 && WirePhase( true, ZPhase::Live ) == 3, "WirePhase: 0 no round, 1 countdown, 2 waiting, 3 selected" );
}

void TestCountdownText( void )
{
	using namespace tf_scaled_text;
	// P15ci.6: the countdown is 25 % bigger and pure white
	Check( kCountdownScale == 1.25f && kCountdownR == 255 && kCountdownG == 255 && kCountdownB == 255, "countdown style: 1.25 times the engine size, white 255 255 255" );
	Check( kCountdownScale < 1.3f && kCountdownScale > 1.2f, "countdown style: the scale is the human's 25 % (not 1.0, not 1.5)" );

	// a synthetic font: 'A' 4 wide and solid white, 'B' 4 wide and fully transparent, ' ' 3 wide, row height 8
	static unsigned char pixels[64 * 8];
	static unsigned char palette[768];
	memset( pixels, 255, sizeof( pixels ));
	memset( palette, 0, sizeof( palette ));
	palette[0] = palette[1] = palette[2] = 255;	// index 0: white
	palette[3] = 100; palette[4] = 50; palette[5] = 0;	// index 1: dim orange (coverage 100)
	hud_font::QFontView f;
	memset( &f, 0, sizeof( f ));
	f.texW = 64; f.texH = 8; f.rowHeight = 8; f.pixels = pixels; f.palette = palette;
	f.charWidth['A'] = 4; f.cellLeft['A'] = 0; f.cellTop['A'] = 0;
	f.charWidth['B'] = 4; f.cellLeft['B'] = 4; f.cellTop['B'] = 0;
	f.charWidth[' '] = 3; f.cellLeft[' '] = 8; f.cellTop[' '] = 0;
	f.charWidth['C'] = 4; f.cellLeft['C'] = 12; f.cellTop['C'] = 0;
	for( int y = 0; y < 8; y++ )
		for( int x = 0; x < 4; x++ )
		{
			pixels[y * 64 + x] = 0;		// A: white
			pixels[y * 64 + 12 + x] = 1;	// C: coverage 100
		}

	Check( EngineAdvance( 4, 1.0f ) == 4 && EngineAdvance( 4, 1.5f ) == 6 && EngineAdvance( 3, 1.5f ) == 5 && EngineAdvance( 0, 2.0f ) == 0 && EngineAdvance( -2, 2.0f ) == 0, "EngineAdvance: Q_rint( width * scale ), nothing for no glyph" );
	Check( EngineWidth( f, "AB A", 1.0f ) == 15 && EngineWidth( f, "", 1.0f ) == 0 && EngineWidth( f, nullptr, 1.0f ) == 0 && EngineHeight( f, 1.0f ) == 8 && EngineHeight( f, 1.5f ) == 12, "EngineWidth / EngineHeight: the engine's own sums" );
	Check( EngineWidth( f, "A\nA", 1.0f ) == 8, "EngineWidth: a control character has no advance" );

	int w = 0, h = 0;
	Check( BakedSize( f, "AB A", 1.0f, kCountdownScale, w, h ) && w == 19 && h == 10, "BakedSize: 15 x 8 engine pixels at 1.25 is 19 x 10 (15 * 1.25 = 18.75 rounds to 19)" );
	Check( BakedSize( f, "AB A", 1.0f, 1.0f, w, h ) && w == 15 && h == 8, "BakedSize: times 1 is the engine size" );
	Check( BakedSize( f, "AAAA", 1.0f, 2.0f * kCountdownScale, w, h ) && w == 40 && h == 20, "BakedSize: the HUD scale multiplies in (x 2 x 1.25)" );
	Check( !BakedSize( f, "", 1.0f, 1.25f, w, h ) && w == 0 && h == 0, "BakedSize: an empty string is nothing" );
	Check( !BakedSize( f, nullptr, 1.0f, 1.25f, w, h ) && !BakedSize( f, "A", 0.0f, 1.25f, w, h ) && !BakedSize( f, "A", 1.0f, 0.0f, w, h ), "BakedSize: no text, a zero font scale or a zero multiplier is nothing" );
	Check( !BakedSize( f, "Z", 1.0f, 1.25f, w, h ), "BakedSize: a string of glyphs the font lacks has no width" );
	Check( !BakedSize( f, "AAAA", 1.0f, 200.0f, w, h ) && !BakedSize( f, "A", 1.0f, 100.0f, w, h ), "BakedSize: a bitmap over the limit (width or height) is refused" );

	static unsigned char out[64 * 16 * 4];
	Check( Bake( f, "A", 1.0f, 2.0f, 255, 255, 255, out, 64, 16, w, h ) && w == 8 && h == 16, "Bake: A at x2 is 8 x 16" );
	bool allWhite = true, allOpaque = true;
	for( int i = 0; i < w * h; i++ )
	{
		allWhite = allWhite && out[i * 4] == 255 && out[i * 4 + 1] == 255 && out[i * 4 + 2] == 255;
		allOpaque = allOpaque && out[i * 4 + 3] == 255;
	}
	Check( allWhite && allOpaque, "Bake: a solid white glyph gives pure white (255 255 255) at full alpha on every texel" );
	Check( Bake( f, "B", 1.0f, 1.25f, 10, 20, 30, out, 64, 16, w, h ) && w == 5 && h == 10 && out[3] == 0, "Bake: a transparent glyph has alpha 0" );
	bool clear = true;
	for( int i = 0; i < w * h; i++ )
		clear = clear && out[i * 4 + 3] == 0;
	Check( clear, "Bake: a fully transparent glyph leaves every alpha at 0" );
	Check( Bake( f, "C", 1.0f, 3.0f, 255, 255, 255, out, 64, 24, w, h ) && out[3] == 255 && out[0] == 100 && out[2] == 100 && out[( 12 * w + 6 ) * 4] == 100, "Bake: an opaque texel keeps its palette grey (100 of the font's brightest 255)" );
	// a font like the engine console font: ink grey 192, outline grey 32, rest transparent
	static unsigned char pix2[16 * 8];
	static unsigned char pal2[768];
	memset( pix2, 255, sizeof( pix2 ));
	memset( pal2, 0, sizeof( pal2 ));
	pal2[0] = pal2[1] = pal2[2] = 192; pal2[3] = pal2[4] = pal2[5] = 32;
	hud_font::QFontView g;
	memset( &g, 0, sizeof( g ));
	g.texW = 16; g.texH = 8; g.rowHeight = 8; g.pixels = pix2; g.palette = pal2;
	g.charWidth['D'] = 4; g.cellLeft['D'] = 0; g.cellTop['D'] = 0;
	for( int y = 0; y < 8; y++ )
		for( int x = 0; x < 4; x++ )
			pix2[y * 16 + x] = x < 2 ? 0 : 1;	// left half ink (192), right half outline (32)
	Check( Bake( g, "D", 1.0f, 1.0f, 255, 255, 255, out, 64, 16, w, h ) && w == 4 && h == 8, "Bake: a font of ink 192 and outline 32 bakes at its own size" );
	Check( out[( 3 * w + 0 ) * 4] == 255 && out[( 3 * w + 0 ) * 4 + 1] == 255 && out[( 3 * w + 0 ) * 4 + 2] == 255 && out[( 3 * w + 0 ) * 4 + 3] == 255, "Bake: the ink (grey 192, the font's brightest) is pure white 255 255 255, not 75 % grey" );
	Check( out[( 3 * w + 3 ) * 4] == 43 && out[( 3 * w + 3 ) * 4 + 3] == 255, "Bake: the outline (grey 32) stays dark, 32 / 192 of white = 43" );
	Check( Bake( g, "D", 1.0f, 1.0f, 255, 255, 0, out, 64, 16, w, h ) && out[( 3 * w ) * 4] == 255 && out[( 3 * w ) * 4 + 1] == 255 && out[( 3 * w ) * 4 + 2] == 0, "Bake: another asked colour tints the ink the same way (yellow stays yellow)" );
	Check( Bake( f, "A A", 1.0f, 2.0f, 255, 255, 255, out, 64, 16, w, h ) && w == 22 && out[( 0 * w + 0 ) * 4 + 3] == 255 && out[( 4 * w + 8 ) * 4 + 3] == 0 && out[( 4 * w + 13 ) * 4 + 3] == 0 && out[( 4 * w + 14 ) * 4 + 3] == 255, "Bake: a space leaves a gap of its advance (3 x 2 = 6 px) between two glyphs" );
	Check( !Bake( f, "AAAA", 1.0f, 2.0f, 255, 255, 255, out, 16, 16, w, h ) && w == 0 && h == 0, "Bake: a bitmap larger than the buffer is refused" );
	Check( !Bake( f, "A", 1.0f, 2.0f, 255, 255, 255, nullptr, 64, 16, w, h ) && !Bake( f, "", 1.0f, 2.0f, 255, 255, 255, out, 64, 16, w, h ), "Bake: no buffer or no text is refused" );

	// the 25 % rule on a longer string: the baked width is the engine width x 1.25 within a pixel
	BakedSize( f, "A A A A A A A A A A", 1.0f, kCountdownScale, w, h );
	const int ew = EngineWidth( f, "A A A A A A A A A A", 1.0f );
	Check( fabsf( (float)w - (float)ew * 1.25f ) <= 0.5f && fabsf( (float)h - 8.0f * 1.25f ) <= 0.5f, "BakedSize: width and height are 1.25 times the engine's (within half a pixel)" );
}

void TestRoundDecisions( void )
{
	using tf_zombie_rules::DecideZombie;
	// the last human infected: the Zombie side wins in that frame, even when the clock ends in the same frame (the infection is checked first)
	Check( Is( DecideZombie( { 5, 0, 5, 5, true }, true ), Winner::Rebel, Why::HumansInfected ) && Is( DecideZombie( { 5, 0, 5, 5, true }, false ), Winner::Rebel, Why::HumansInfected ), "decide: the last human infected wins for the zombies, clock or not" );
	// the last zombie dead after the selection: the humans, with the clock still running
	Check( Is( DecideZombie( { 5, 5, 1, 0, true }, false ), Winner::SpecialForce, Why::ZombiesEliminated ), "decide: every zombie dead after the selection -> Humans win at once" );
	// before the selection nobody counts as eliminated
	Check( Is( DecideZombie( { 5, 5, 0, 0, false }, false ), Winner::None, Why::None ), "decide: no zombie yet (the countdown or waiting): the round goes on" );
	Check( Is( DecideZombie( { 5, 5, 0, 0, false }, true ), Winner::SpecialForce, Why::TimeUp ), "decide: the clock runs out before the selection with humans alive -> Humans win" );
	Check( Is( DecideZombie( { 1, 1, 0, 0, false }, false ), Winner::None, Why::None ), "decide: one human alone waits (fewer than 2)" );
}

void TestZombieAssets( void )
{
	using namespace tf_zombie_assets;
	Required req[kMaxRequired];
	const int n = RequiredFiles( req, kMaxRequired );
	int rows = 0;
	const tf_zombie_class::Def *table = tf_zombie_class::Table( rows );
	Check( n == 1 + rows && n >= 2, "assets: the zombie player model plus the hand model of every class" );
	Check( req[0].kind == Kind::PlayerModel && !strcmp( req[0].path, "models/player/zombie/zombie.mdl" ), "assets: the first file is the Classic player model models/player/zombie/zombie.mdl" );
	bool handsOk = true;
	for( int i = 0; i < rows; i++ )
		handsOk = handsOk && req[1 + i].kind == Kind::HandModel && !strcmp( req[1 + i].path, table[i].handModel );
	Check( handsOk && !strcmp( req[1].path, "models/weapons/zombie-classic/v_zombie-classic.mdl" ), "assets: then the v_ hand model of each class row, in table order (Classic: models/weapons/zombie-classic/v_zombie-classic.mdl)" );
	Check( tf_zombie_class::Find( tf_zombie_class::ClassId::Classic ) && !strcmp( req[0].path + 14, "zombie/zombie.mdl" ), "assets: the player model path follows the class table's model key" );
	Check( RequiredFiles( req, 1 ) == 1 && RequiredFiles( req, 0 ) == 0 && RequiredFiles( req, -3 ) == 0 && RequiredFiles( nullptr, 8 ) == 0, "assets: a short list is cut, no room or no list gives 0" );
	bool all[kMaxRequired], noModel[kMaxRequired], noHand[kMaxRequired], both[kMaxRequired];
	for( int i = 0; i < kMaxRequired; i++ )
		all[i] = noModel[i] = noHand[i] = both[i] = true;
	noModel[0] = false;
	noHand[1] = false;
	both[0] = both[1] = false;
	Check( FirstMissing( all, n ) == -1, "assets: every file present -> nothing missing (the match may start)" );
	Check( FirstMissing( noModel, n ) == 0, "assets: the zombie player model missing -> index 0" );
	Check( FirstMissing( noHand, n ) == 1, "assets: the hand model missing -> index 1" );
	Check( FirstMissing( both, n ) == 0, "assets: both missing -> the first one is named" );
	Check( FirstMissing( nullptr, n ) == -1 && FirstMissing( all, 0 ) == -1 && FirstMissing( all, -1 ) == -1, "assets: no list or no files -> -1" );
	char buf[kErrorMax];
	const int len = ErrorText( buf, sizeof( buf ), req, noModel, n, "de_dust2_cz" );
	Check( len == (int)strlen( buf ) && strstr( buf, "de_dust2_cz" ) && strstr( buf, "models/player/zombie/zombie.mdl" ) && strstr( buf, "zombie player model" ) && strstr( buf, "scripts\\import-dev-assets.bat" ) && strstr( buf, "start the server again" ) && !strstr( buf, "v_zombie-classic" ), "assets: the error names the map, only the missing file and how to fix it (run scripts\\import-dev-assets.bat)" );
	Check( !strncmp( buf, "Zombie mode cannot start on de_dust2_cz: the zombie player model models/player/zombie/zombie.mdl is not installed.", 100 ), "assets: one missing file reads 'is not installed'" );
	ErrorText( buf, sizeof( buf ), req, noHand, n, nullptr );
	Check( !strncmp( buf, "Zombie mode cannot start: the zombie hand model (v_ knife) models/weapons/zombie-classic/v_zombie-classic.mdl is not installed.", 100 ) && strstr( buf, "import-dev-assets.bat" ) && !strstr( buf, "zombie.mdl" ), "assets: with no map the text starts 'Zombie mode cannot start:' and names only the hand model" );
	ErrorText( buf, sizeof( buf ), req, noHand, n, "" );
	Check( !strncmp( buf, "Zombie mode cannot start: ", 26 ), "assets: an empty map name reads like no map" );
	ErrorText( buf, sizeof( buf ), req, both, n, "de_dust2_cz" );
	Check( strstr( buf, "zombie.mdl" ) && strstr( buf, "v_zombie-classic.mdl" ) && strstr( buf, " and the zombie hand model" ) && strstr( buf, " are not installed." ) && !strstr( buf, "is not installed" ), "assets: two missing files are both named ('A and B are not installed')" );
	{
		Required three[3] = { { Kind::PlayerModel, "a.mdl" }, { Kind::HandModel, "b.mdl" }, { Kind::HandModel, "c.mdl" } };
		const bool none[3] = { false, false, false };
		ErrorText( buf, sizeof( buf ), three, none, 3, "x" );
		Check( strstr( buf, "the zombie player model a.mdl, the zombie hand model (v_ knife) b.mdl and the zombie hand model (v_ knife) c.mdl are not installed." ), "assets: three missing files are joined with a comma and a last 'and'" );
	}
	Check( ErrorText( buf, sizeof( buf ), req, all, n, "x" ) == 0 && buf[0] == 0, "assets: nothing missing -> no text" );
	Check( ErrorText( buf, sizeof( buf ), nullptr, all, n, "x" ) == 0 && ErrorText( buf, sizeof( buf ), req, nullptr, n, "x" ) == 0 && ErrorText( buf, sizeof( buf ), req, noModel, 0, "x" ) == 0 && ErrorText( buf, sizeof( buf ), req, noModel, -1, "x" ) == 0, "assets: no list, no flags or no files -> no text" );
	char tiny[16];
	Check( ErrorText( tiny, sizeof( tiny ), req, noModel, n, "x" ) == 15 && tiny[15] == 0, "assets: the text is cut to the buffer and terminated" );
	Check( ErrorText( nullptr, 10, req, noModel, n, "x" ) == 0 && ErrorText( buf, 0, req, noModel, n, "x" ) == 0 && ErrorText( buf, -1, req, noModel, n, "x" ) == 0, "assets: a null buffer or no size writes nothing" );
	Check( RefuseAction( true, false, 0.0f ) == Refuse::StopServer && RefuseAction( true, true, 99.0f ) == Refuse::StopServer, "refuse: a dedicated server stops at once, with or without a human" );
	Check( RefuseAction( false, true, 0.0f ) == Refuse::ReturnToMenu, "refuse: a listen server sends its host back to the menu as soon as he is in the game" );
	Check( RefuseAction( false, false, 0.0f ) == Refuse::Wait && RefuseAction( false, false, kHostWait - 0.5f ) == Refuse::Wait, "refuse: a listen server waits for its host to come in" );
	Check( RefuseAction( false, false, kHostWait ) == Refuse::ReturnToMenu && RefuseAction( false, false, 500.0f ) == Refuse::ReturnToMenu, "refuse: no host after kHostWait seconds -> the server is stopped anyway" );
	Check( !strcmp( KindName( Kind::PlayerModel ), "zombie player model" ) && !strcmp( KindName( Kind::HandModel ), "zombie hand model (v_ knife)" ) && !strcmp( KindName( (Kind)9 ), "file" ), "assets: kind names (an unknown kind is 'file')" );
	// the game mode: Zombie is refused for the missing file, the map plays its own game play (never Zombie), the sibling flags tell the reason
	using namespace tf_game_mode;
	const Resolution ok = Resolve( "zombie", "de_dust2_cz", true, true );
	const Resolution missing = Resolve( "zombie", "de_dust2_cz", true, false );
	Check( ok.mode == Mode::Zombie && !ok.zombieAssetsMissing && !ok.zombieRefused, "resolve: files present -> Zombie" );
	Check( missing.mode == Mode::BombDefuse && missing.zombieAssetsMissing && !missing.zombieRefused && missing.source == Source::Setting, "resolve: a file missing -> the map's own mode (de_ = bomb defuse), zombieAssetsMissing, not 'refused for the map'" );
	Check( Resolve( "zombie", "de_dust2_cz", true ).mode == Mode::Zombie, "resolve: the default for zombieAssetsPresent is true (every caller that does not ask keeps working)" );
	const Resolution badMap = Resolve( "zombie", "fy_iceworld", true, false );
	Check( badMap.mode != Mode::Zombie && badMap.zombieRefused && !badMap.zombieAssetsMissing, "resolve: a map that does not fit is refused for the map, not for the file" );
	const Resolution sp = Resolve( "zombie", "de_dust2_cz", false, false );
	Check( sp.spDowngraded && !sp.zombieAssetsMissing && !sp.zombieRefused && sp.mode == Mode::Classic, "resolve: single-player never reports a missing zombie file (Zombie is multiplayer only)" );
	Check( Resolve( "classic", "de_dust2_cz", true, false ).mode == Mode::Classic && !Resolve( "classic", "de_dust2_cz", true, false ).zombieAssetsMissing, "resolve: another game play ignores the zombie files" );
	Check( Resolve( "ghost", "de_dust2_cz", true, false ).ghost && !Resolve( "ghost", "de_dust2_cz", true, false ).zombieAssetsMissing, "resolve: the Ghost game play ignores the zombie files" );
}

// ---- P15ci.8 ----
bool Near( float a, float b, float eps ) { return fabsf( a - b ) <= eps; }

void TestZombieShove( void )
{
	using tf_damage_kind::Kind;
	namespace kb = tf_knockback;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float hit = 6.75f * 39.37f, blast = 9.0f * 39.37f;
	Check( Near( kb::ZombieShoveSpeed( Kind::Bullet, 30 ), hit, 0.01f ) && Near( kb::ZombieShoveSpeed( Kind::Bullet, 15 ), hit * 0.5f, 0.01f ) && Near( kb::ZombieShoveSpeed( Kind::Bullet, 5 ), hit * 0.25f, 0.01f )
		&& Near( kb::ZombieShoveSpeed( Kind::Melee, 200 ), hit, 0.01f ), "ZombieShoveSpeed: bullet 30 -> 265.7, 15 -> 132.9, 5 -> 66.4 (floor), melee 200 -> 265.7 (cap)" );
	Check( Near( kb::ZombieShoveSpeed( Kind::Explosion, 100 ), blast, 0.01f ) && Near( kb::ZombieShoveSpeed( Kind::Explosion, 30 ), blast * 0.3f, 0.01f ) && Near( kb::ZombieShoveSpeed( Kind::Explosion, 10 ), blast * 0.25f, 0.01f ),
		"ZombieShoveSpeed: explosion 100 -> 354.3, 30 -> 106.3, 10 -> 88.6 (floor)" );
	Check( kb::ZombieShoveSpeed( Kind::Concussion, 100 ) == 0 && kb::ZombieShoveSpeed( Kind::Other, 100 ) == 0 && kb::ZombieShoveSpeed( Kind::Bullet, 0 ) == 0 && kb::ZombieShoveSpeed( Kind::Bullet, -5 ) == 0 && kb::ZombieShoveSpeed( Kind::Bullet, nan ) == 0,
		"ZombieShoveSpeed: concussion, other, damage 0, negative and NaN -> 0" );
	{	// standing: v = 118 along a
		const kb::ShoveOut o = kb::ZombieShove( { Kind::Bullet, 40, 0, 0, 10, 0, 10.0f, -1.0f } );
		Check( o.shoved && Near( o.vx, hit, 0.01f ) && Near( o.vy, 0, 0.01f ) && Near( o.push, hit, 0.01f ) && Near( o.staggerUntil, 10.3125f, 0.0001f ), "ZombieShove: a standing zombie goes 265.7 u/s along the away direction, stagger until now + 0.3125" );
	}
	{	// running at the attacker: toward part removed
		const kb::ShoveOut o = kb::ZombieShove( { Kind::Bullet, 40, -250, 0, 1, 0, 10.0f, -1.0f } );
		Check( o.shoved && Near( o.vx, hit, 0.01f ), "ZombieShove: a zombie running 250 at the attacker ends 265.7 away (the toward part removed)" );
	}
	{	// sideways kept; moving away capped
		const kb::ShoveOut a = kb::ZombieShove( { Kind::Bullet, 40, 0, 100, 1, 0, 10.0f, -1.0f } );
		const kb::ShoveOut b = kb::ZombieShove( { Kind::Bullet, 40, 300, 0, 1, 0, 10.0f, -1.0f } );
		Check( Near( a.vy, 100, 0.01f ) && Near( a.vx, hit, 0.01f ) && Near( b.vx, hit, 0.01f ), "ZombieShove: sideways speed kept; speed away already 300 is capped to 265.7" );
	}
	{	// interval
		const kb::ShoveOut a = kb::ZombieShove( { Kind::Bullet, 40, 5, 6, 1, 0, 10.74f, 10.0f } );
		const kb::ShoveOut b = kb::ZombieShove( { Kind::Bullet, 40, 5, 6, 1, 0, 10.75f, 10.0f } );
		Check( !a.shoved && a.vx == 5 && a.vy == 6 && b.shoved, "ZombieShove: inside 0.75 s of the last shove nothing (0.74 s, velocity unchanged); at 0.75 s shoved" );
	Check( kb::kZombieHitFullDamage < 40.0f && kb::kZombieShoveInterval < 1.0f && kb::kZombieStaggerSeconds > 0.15f, "P15cp.4: the stronger knockback (full damage below 40, interval below 1.0 s, stagger above 0.15 s) cannot be reverted silently" );
	Check( kb::kZombieHitMaxMps == 6.75f && kb::kZombieBlastMaxMps == 9.0f && kb::kZombieStaggerSeconds == 0.3125f && kb::kZombieShoveInterval == 0.75f && kb::kZombieStaggerFactor == 0.2f, "P15cw.1: hit 6.75 m/s, blast 9.0 m/s, stagger 0.3125 s, interval 0.75 s cannot be reverted silently" );
	}
	{	// zero direction, NaN, concussion, diagonal
		const kb::ShoveOut z = kb::ZombieShove( { Kind::Bullet, 40, 5, 6, 0, 0, 10.0f, -1.0f } );
		const kb::ShoveOut c = kb::ZombieShove( { Kind::Concussion, 40, 5, 6, 1, 0, 10.0f, -1.0f } );
		const kb::ShoveOut n = kb::ZombieShove( { Kind::Bullet, 40, 5, 6, 1, 0, std::numeric_limits<float>::quiet_NaN(), -1.0f } );
		const kb::ShoveOut d = kb::ZombieShove( { Kind::Explosion, 100, 0, 0, 3, 4, 10.0f, -1.0f } );
		Check( !z.shoved && !c.shoved && !n.shoved && d.shoved && Near( d.vx, blast * 0.6f, 0.01f ) && Near( d.vy, blast * 0.8f, 0.01f ), "ZombieShove: zero direction, concussion and NaN time are not shoved; an unnormalised direction (3, 4) is normalised" );
	}
}

// P15cw.1 (human 2027-01-01: "shotguns must have stronger push back than smg, rifle"): the bullet shove by gun kind
void TestZombieShoveByKind( void )
{
	namespace kb = tf_knockback;
	const float base = 6.75f * 39.37f;
	typedef tf_magazines::Kind GK;
	const struct { GK k; float scale, full; } rows[] = {
		{ GK::Shotgun, 1.75f, 60 }, { GK::SecondaryShotgun, 1.75f, 60 }, { GK::Sniper, 1.2f, 30 }, { GK::Rifle, 1.0f, 30 },
		{ GK::Marksman, 1.0f, 30 }, { GK::Smg, 0.9f, 30 }, { GK::Pistol, 0.8f, 30 } };
	Check( kb::GunShoveRowCount() == 7, "GunShove: seven kind rows" );
	bool rowsOk = true;
	for( const auto &r : rows )
	{
		const kb::GunShove &g = kb::GunShoveFor( r.k );
		rowsOk = rowsOk && g.kind == r.k && g.scale == r.scale && g.fullDamage == r.full;
	}
	Check( rowsOk, "GunShove: shotgun and secondary shotgun 1.75 full at 60, sniper 1.2, rifle and marksman 1.0, smg 0.9, pistol 0.8 (full at 30)" );
	const kb::GunShove &none = kb::GunShoveFor( GK::None );
	Check( none.scale == 1.0f && none.fullDamage == 30.0f && kb::GunShoveFor( GK::Count ).scale == 1.0f, "GunShove: None and an unknown kind -> 1.0 full at 30" );
	namespace dk = tf_damage_kind;
	Check( Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 60, GK::Shotgun ), base * 1.75f, 0.01f ) && Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 60, GK::Shotgun ), 465.1f, 0.1f )
		&& Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 90, GK::Shotgun ), 465.1f, 0.1f ) && Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 30, GK::Shotgun ), 232.5f, 0.1f )
		&& Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 5, GK::Shotgun ), 116.3f, 0.1f ), "ZombieShoveSpeed shotgun: 60 -> 465.1, 90 -> 465.1 (cap), 30 -> 232.5, 5 -> 116.3 (floor)" );
	Check( kb::ZombieShoveSpeed( dk::Kind::Bullet, 45, GK::SecondaryShotgun ) == kb::ZombieShoveSpeed( dk::Kind::Bullet, 45, GK::Shotgun ), "ZombieShoveSpeed: the secondary shotgun is the shotgun" );
	Check( Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 30, GK::Sniper ), 318.9f, 0.1f ) && Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 30, GK::Rifle ), 265.7f, 0.1f )
		&& Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 30, GK::Marksman ), 265.7f, 0.1f ) && Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 30, GK::None ), 265.7f, 0.1f )
		&& Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 30, GK::Smg ), 239.2f, 0.1f ) && Near( kb::ZombieShoveSpeed( dk::Kind::Bullet, 30, GK::Pistol ), 212.6f, 0.1f ),
		"ZombieShoveSpeed at 30: sniper 318.9, rifle = marksman = none 265.7, smg 239.2, pistol 212.6" );
	Check( kb::ZombieShoveSpeed( dk::Kind::Melee, 30, GK::Shotgun ) == base && kb::ZombieShoveSpeed( dk::Kind::Explosion, 100, GK::Pistol ) == 9.0f * 39.37f
		&& kb::ZombieShoveMax( dk::Kind::Melee, GK::Shotgun ) == base && kb::ZombieShoveMax( dk::Kind::Concussion, GK::Shotgun ) == 0.0f, "ZombieShove: the gun kind is ignored for melee and explosion; concussion never shoves" );
	// order: the shotgun above every other kind (max, and at the same damage from 30 up), every kind above P15cp.4's 177.2
	bool order = true, above = true;
	const float sgMax = kb::ZombieShoveMax( dk::Kind::Bullet, GK::Shotgun );
	for( int i = 0; i < kb::GunShoveRowCount(); i++ )
	{
		const GK k = kb::GunShoveRowAt( i ).kind;
		above = above && kb::ZombieShoveMax( dk::Kind::Bullet, k ) > 177.2f;
		if( k == GK::Shotgun || k == GK::SecondaryShotgun )
			continue;
		order = order && sgMax > kb::ZombieShoveMax( dk::Kind::Bullet, k );
		for( float d = 60.0f; d <= 120.0f; d += 5.0f )	// from the shotgun's full damage (a pull of 30 gives half of its max, below a rifle bullet: the design table)
			order = order && kb::ZombieShoveSpeed( dk::Kind::Bullet, d, GK::Shotgun ) > kb::ZombieShoveSpeed( dk::Kind::Bullet, d, k );
	}
	Check( order, "P15cw.1: the shotgun shove is above every other kind's max and above every kind's push at the same damage from 60 up (the shotgun's full damage)" );
	Check( above, "P15cw.1: every kind's max is above 177.2 (stronger than P15cp.4)" );
	bool covered = true;
	for( int i = 0; i < tf_magazines::RowCount(); i++ )
	{
		const tf_magazines::Kind k = tf_magazines::RowAt( i ).kind;
		bool has = false;
		for( int j = 0; j < kb::GunShoveRowCount(); j++ )
			has = has || kb::GunShoveRowAt( j ).kind == k;
		covered = covered && has;
	}
	Check( covered, "every gun of tf_magazines maps to a GunShove row" );
	{	// ShoveIn::gun reaches ZombieShove, strength on top
		kb::ShoveIn in = { dk::Kind::Bullet, 60, 0, 0, 1, 0, 10.0f, -1.0f };
		in.gun = GK::Shotgun;
		const kb::ShoveOut o = kb::ZombieShove( in );
		in.strength = 0.8f;
		in.stagger = false;
		const kb::ShoveOut n = kb::ZombieShove( in );
		Check( o.shoved && Near( o.vx, 465.1f, 0.1f ) && Near( n.vx, 372.0f, 0.1f ) && n.staggerUntil == 0.0f, "ZombieShove: ShoveIn::gun Shotgun 60 -> 465.1; nemesis 0.8 -> 372.0, no stagger" );
	}
}

// P15cp.3 (Q3.1 = b): no shove while a zombie is in the air on a climb or stands on a narrow climb ledge
void TestShoveAllowedClimbing( void )
{
	namespace kb = tf_knockback;
	const float nan = NAN;
	Check( kb::ShoveAllowedClimbing( false, false ) && !kb::ShoveAllowedClimbing( true, false ) && !kb::ShoveAllowedClimbing( false, true ) && !kb::ShoveAllowedClimbing( true, true ), "ShoveAllowedClimbing: shoved only when neither in the air on a climb nor on a ledge" );
	Check( !kb::InAirOnClimb( false, 15.9f, 0.5f ) && kb::InAirOnClimb( false, 16.0f, 0.5f ) && kb::InAirOnClimb( false, 61.0f, 0.1f ), "InAirOnClimb: the feet must have risen 16 u" );
	Check( kb::InAirOnClimb( false, 20.0f, 1.0f ) && !kb::InAirOnClimb( false, 20.0f, 1.1f ) && !kb::InAirOnClimb( false, -40.0f, 0.3f ), "InAirOnClimb: within 1.0 s of the take-off; a fall (feet below) is no climb" );
	Check( !kb::InAirOnClimb( true, 30.0f, 0.2f ) && !kb::InAirOnClimb( false, nan, 0.2f ) && !kb::InAirOnClimb( false, 30.0f, nan ), "InAirOnClimb: on the ground and NaN are false" );
	Check( kb::OnNarrowLedge( true, 15.9f, 32.0f ) && !kb::OnNarrowLedge( true, 16.0f, 40.0f ) && !kb::OnNarrowLedge( true, 4.0f, 31.9f ) && kb::OnNarrowLedge( true, 0.0f, 90.0f ), "OnNarrowLedge: floor beside below 16 u and a drop of 32 u or more" );
	Check( !kb::OnNarrowLedge( false, 0.0f, 90.0f ) && !kb::OnNarrowLedge( true, nan, 90.0f ) && !kb::OnNarrowLedge( true, 0.0f, nan ), "OnNarrowLedge: in the air and NaN are false" );
}

void TestStaggerKey( void )
{
	namespace sp = tf_speed;
	const float run = 250.0f / sp::kBaseMaxSpeed;
	const sp::SpeedFactors a = sp::FactorsFromKeys( "0", "1", "1" ), b = sp::FactorsFromKeys( "0", "1s", "1" ), c = sp::FactorsFromKeys( "0", "1", "0" ), d = sp::FactorsFromKeys( "0", "1" ), e = sp::FactorsFromKeys( "0", "0", "1" );
	const sp::SpeedFactors g = sp::FactorsFromKeys( "1", "1", "1" ), f2 = sp::FactorsFromKeys( "0", "1", nullptr ), f3 = sp::FactorsFromKeys( "0", "1", "11" );
	Check( Near( a.run, run * 0.2f, 0.0001f ) && Near( a.crouch, sp::FactorsFromKeys( "0", "1" ).crouch * 0.2f, 0.0001f ), "FactorsFromKeys: stagger key 1 on a zombie: run and crouch x 0.2 (250 -> 50 u/s)" );
	Check( Near( b.run * sp::kBaseMaxSpeed, 55.0f, 0.01f ), "FactorsFromKeys: stagger on a zombie with his skill: 275 -> 55 u/s" );
	Check( Near( c.run, run, 0.0001f ) && Near( d.run, run, 0.0001f ) && f2.run == d.run && f3.run == d.run, "FactorsFromKeys: stagger 0, the 2-argument form, no key and a bad key leave the zombie factors" );
	Check( e.run == 1.0f && e.crouch == 1.0f, "FactorsFromKeys: a player with no zombie key (a human) is plain whatever the stagger key says" );
	Check( g.run == sp::kGhostSpeedFactor, "FactorsFromKeys: a ghost is never staggered" );
	Check( sp::kZombieStaggerRunFactor == tf_knockback::kZombieStaggerFactor, "the speed factor of the stagger equals tf_knockback::kZombieStaggerFactor" );
}

void TestHealInputs( void )
{
	using namespace tf_zombie_rules;
	const tf_zombie_class::HealRow row = { 3.0f, 3.0f, 300 };
	{	// still from 10, nothing else: +300 at 13
		HealClock c;
		HealStep( c, 10.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int a = HealStep( c, 12.9f, { true, -1.0f, -1.0f }, 900, 2500, row ), b = HealStep( c, 13.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		Check( a == 0 && b == 300, "HealInputs: still from 10 s, no hurt, no attack: +300 at 13 s (as today)" );
	}
	{	// attack at 12: 0 at 14.9, +300 at 15
		HealClock c;
		HealStep( c, 10.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int a = HealStep( c, 12.5f, { true, -1.0f, 12.0f }, 900, 2500, row ), b = HealStep( c, 14.9f, { true, -1.0f, 12.0f }, 900, 2500, row ), d = HealStep( c, 15.0f, { true, -1.0f, 12.0f }, 900, 2500, row );
		Check( a == 0 && b == 0 && d == 300, "HealInputs: a swing at 12 s: nothing at 14.9 s, +300 at 15 s" );
	}
	{	// hurt 12, attack 13: +300 at 16
		HealClock c;
		HealStep( c, 10.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int a = HealStep( c, 15.0f, { true, 12.0f, 13.0f }, 900, 2500, row ), b = HealStep( c, 15.9f, { true, 12.0f, 13.0f }, 900, 2500, row ), d = HealStep( c, 16.0f, { true, 12.0f, 13.0f }, 900, 2500, row );
		Check( a == 0 && b == 0 && d == 300, "HealInputs: hurt at 12 s and a swing at 13 s: +300 at 16 s (the latest counts)" );
	}
	{	// hurt every 2 s from 10 to 20: 0 throughout, first heal at 23
		HealClock c;
		int sum = 0;
		float last = -1.0f, firstAt = -1.0f;
		for( float t = 10.0f; t <= 24.0f; t += 0.1f )
		{
			if( t >= 10.0f && t <= 20.05f && fmodf( t - 10.0f, 2.0f ) < 0.05f ) last = t;
			const int add = HealStep( c, t, { true, last, -1.0f }, 900, 2500, row );
			sum += add;
			if( add > 0 && firstAt < 0 ) firstAt = t;
		}
		Check( firstAt > 22.9f && firstAt < 23.3f && sum >= 300, "HealInputs: hurt every 2 s from 10 to 20 s: no heal, the first +300 at about 23 s" );
	}
	{	// move restarts (still false), then from the next still frame
		HealClock c;
		HealStep( c, 10.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		HealStep( c, 12.5f, { false, -1.0f, -1.0f }, 900, 2500, row );
		HealStep( c, 12.6f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int a = HealStep( c, 15.5f, { true, -1.0f, -1.0f }, 900, 2500, row ), b = HealStep( c, 15.6f, { true, -1.0f, -1.0f }, 900, 2500, row );
		Check( a == 0 && b == 300, "HealInputs: moving at 12.5 s restarts the stretch (+300 3 s after he is still again)" );
	}
	{	// hurt between two ticks: tick at 13, hurt at 14 -> next at 17
		HealClock c;
		HealStep( c, 10.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int t1 = HealStep( c, 13.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int a = HealStep( c, 16.0f, { true, 14.0f, -1.0f }, 900, 2500, row ), b = HealStep( c, 16.9f, { true, 14.0f, -1.0f }, 900, 2500, row ), d = HealStep( c, 17.0f, { true, 14.0f, -1.0f }, 900, 2500, row );
		Check( t1 == 300 && a == 0 && b == 0 && d == 300, "HealInputs: a hit between two heals (13 s, hit 14 s): the next heal at 17 s" );
	}
	{	// dead, NaN, old signature
		HealClock c;
		HealStep( c, 10.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int dead = HealStep( c, 14.0f, { true, -1.0f, -1.0f }, 0, 2500, row );
		HealClock c2, c3;
		HealStep( c2, 10.0f, -1.0f, true, 900, 2500, row );
		HealStep( c3, 10.0f, { true, -1.0f, -1.0f }, 900, 2500, row );
		const int o = HealStep( c2, 13.0f, 11.0f, true, 900, 2500, row ), n = HealStep( c3, 13.0f, { true, 11.0f, -1.0f }, 900, 2500, row );
		const int nanv = HealStep( c3, std::numeric_limits<float>::quiet_NaN(), { true, -1.0f, -1.0f }, 900, 2500, row );
		Check( dead == 0 && c.quietSince < 0 && o == n && nanv == 0, "HealInputs: dead gives 0 and resets; NaN time gives 0; the old signature equals lastAttack -1" );
	}
}

void TestLowHealth( void )
{
	using namespace tf_zombie_rules;
	Check( IsLowHealth( 499, 2500 ) && !IsLowHealth( 500, 2500 ) && IsLowHealth( 1, 2500 ) && !IsLowHealth( 0, 2500 ) && !IsLowHealth( -3, 2500 ), "IsLowHealth 2500: 499 yes, 500 no (exactly 20 %), 1 yes, 0 (dead) no" );
	Check( IsLowHealth( 1599, 8000 ) && !IsLowHealth( 1600, 8000 ) && !IsLowHealth( 10, 0 ) && !IsLowHealth( 10, -5 ), "IsLowHealth 8000 (a first zombie): 1599 yes, 1600 no; max health 0 or negative no" );
	Check( LowHealthBlinkShown( true, true, 400, 2500, kHumanTeam, false ) && !LowHealthBlinkShown( true, true, 400, 2500, kZombieTeam, false ) && LowHealthBlinkShown( true, true, 400, 2500, 0, false ),
		"LowHealthBlinkShown: a human and a viewer with no side see it, a zombie does not" );
	Check( !LowHealthBlinkShown( true, true, 400, 2500, kHumanTeam, true ) && !LowHealthBlinkShown( true, false, 400, 2500, kHumanTeam, false ) && !LowHealthBlinkShown( false, true, 400, 2500, kHumanTeam, false ) && !LowHealthBlinkShown( true, true, 500, 2500, kHumanTeam, false ),
		"LowHealthBlinkShown: not the target himself, not a non-zombie, not outside a match, not at 20 %" );
}

void TestBlinkStrength( void )
{
	using tf_zombie_rules::BlinkStrength;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	bool range = true;
	for( float t = -3.0f; t < 3.0f; t += 0.013f )
		range = range && BlinkStrength( t ) >= 0.0f && BlinkStrength( t ) <= 1.0f;
	Check( BlinkStrength( 0.0f ) == 0.0f && Near( BlinkStrength( 0.025f ), 0.5f, 0.001f ) && Near( BlinkStrength( 0.05f ), 1.0f, 0.001f ) && BlinkStrength( 0.10f ) == 1.0f && Near( BlinkStrength( 0.20f ), 1.0f, 0.001f ) && BlinkStrength( 0.25f ) == 0.0f && BlinkStrength( 0.40f ) == 0.0f,
		"BlinkStrength: 0 -> 1 in 0.05 s, 1 until 0.20 s, 0 at 0.25 s and after (0.40 s)" );
	Check( Near( BlinkStrength( 0.5f + 0.1f ), BlinkStrength( 0.1f ), 0.001f ) && Near( BlinkStrength( -0.4f ), BlinkStrength( 0.1f ), 0.001f ) && BlinkStrength( nan ) == 0.0f && range, "BlinkStrength: periodic 0.5 s (2 Hz), negative times periodic, NaN -> 0, always within 0..1" );
}

void TestLowHealthTintNight( void )
{
	const tf_zombie_rules::BodyTint tint = tf_zombie_rules::LowHealthTint();
	const tf_weather_light::Tint night = tf_weather_light::TintFor( tf_weather_rules::TimeOfDay::Night );
	float r = 0.05f, g = 0.05f, b = 0.05f;	// a dark body pixel (luma 0.05) at night
	const float r0 = r * night.r;
	tf_zombie_rules::ApplyBodyTint( tint, 1.0f, r, g, b );
	r *= night.r; g *= night.g; b *= night.b;
	Check( r >= 2.5f * g && r >= 2.5f * b && r >= 4.0f * r0, "LowHealthTint at night: a dark pixel stays clearly red after the night tint (red >= 2.5 x green and blue, >= 4 x the unblinked red)" );
	float r2 = 0.5f, g2 = 0.5f, b2 = 0.5f;
	tf_zombie_rules::ApplyBodyTint( tint, 0.0f, r2, g2, b2 );
	Check( r2 == 0.5f && g2 == 0.5f && b2 == 0.5f, "LowHealthTint: strength 0 leaves the pixel unchanged" );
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
	TestHealCap();	// P15cr.1
	TestSprintFx();	// P15cr.1
	TestZombieSpeed();
	TestSkillClock();
	TestSkillText();
	TestDropsOnZombify();
	TestCountdownSound();
	TestRoundSounds();
	TestFirstZombieCount();
	TestPickFirstZombies();
	TestFirstZombieHealth();
	TestInfectsOnHit();
	TestHumanDamageHurtsZombie();
	TestSidesMayHurt();
	TestCentreText();
	TestCountdownText();
	TestRoundDecisions();
	TestZombieAssets();
	TestZombieShove();
	TestZombieShoveByKind();	// P15cw.1
	TestShoveAllowedClimbing();		// P15cp.3
	TestStaggerKey();
	TestHealInputs();
	TestLowHealth();
	TestBlinkStrength();
	TestLowHealthTintNight();
	gEngfuncs.Con_Printf( "tf_zombie_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

// P15cr.1 (evidence): the sprint effect's level and the FOV it adds now
static void SprintFxLevel_f( void )
{
	gEngfuncs.Con_Printf( "TFSPRINTFX level=%.3f fovadd=%.2f time=%.3f\n", tf_sprint_fx_client::LevelNow(), tf_sprint_fx_client::FovAdd(), gEngfuncs.GetClientTime());
}

void TF_Zombie_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_sprintfx_level", SprintFxLevel_f );
	gEngfuncs.pfnAddCommand( "tf_zombie_selftest", ZombieSelfTest_f );
}

#endif // TF_DEV_TESTS
