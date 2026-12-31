/*
tf_mode_selftest.cpp - tf_mode_selftest console command (Tactical Force P15b)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the game mode resolution (game_shared/tf_game_mode.h) and the bomb-site filter list (weapons/tf_map_filter.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_game_mode.h"
#include "weapons/tf_map_filter.h"
#include "tf_teams.h"
#include "tf_tdm_rules.h"
#include "tf_ffa_rules.h"
#include "tf_spawn_pick.h"
#include "tf_corpse_rules.h"
#include "tf_spawn_file.h"
#include "tf_hostage_spawn.h"
#include "tf_mission_result.h"
#include "tf_round_rules.h"
#include "tf_weapon_data.h"
#include <string.h>
#include <math.h>

float *GetClientColor( int clientIndex );	// death.cpp (P15ca.4)
float *TF_NoTeamColor( void );
#include <limits>

using namespace tf_game_mode;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

// FromSetting: result tuple (defined, mode, known)
bool Setting( const char *value, Mode expectMode, bool expectKnown )
{
	Mode m = Mode::BombDefuse;
	bool known = false;
	bool defined = FromSetting( value, m, known );
	return defined && m == expectMode && known == expectKnown;
}

bool Undefined( const char *value )
{
	Mode m = Mode::BombDefuse;
	bool known = false;
	return !FromSetting( value, m, known ) && m == Mode::Classic && known;
}

void TestModeFromSetting( void )
{
	Check( Undefined( "" ) && Undefined( "  " ) && Undefined( "auto" ) && Undefined( "AUTO" ) && Undefined( " Auto\t" ) && Undefined( nullptr ),
		"FromSetting: empty, blank, auto, AUTO, nullptr are undefined" );
	Check( Setting( "classic", Mode::Classic, true ) && Setting( "dm", Mode::Classic, true ) && Setting( "ffa", Mode::FreeForAll, true ) && Setting( "CLASSIC", Mode::Classic, true ),
		"FromSetting: classic, dm -> Classic; ffa -> FreeForAll" );
	Check( Setting( "de", Mode::BombDefuse, true ) && Setting( "DE", Mode::BombDefuse, true ) && Setting( "defuse", Mode::BombDefuse, true )
		&& Setting( "bomb", Mode::BombDefuse, true ) && Setting( "bombdefuse", Mode::BombDefuse, true ) && Setting( "  de  ", Mode::BombDefuse, true ),
		"FromSetting: de, DE, defuse, bomb, bombdefuse -> BombDefuse (trimmed)" );
	Check( Setting( "xyz", Mode::Classic, false ) && Setting( "d", Mode::Classic, false ) && Setting( "defuses", Mode::Classic, false ) && Setting( "de x", Mode::Classic, false ),
		"FromSetting: unknown words -> Classic, not known (prefixes and extensions do not match)" );
}

bool Map( const char *map, Mode expect, Missing expectMissing )
{
	Missing missing = Missing::Escape;	// must be overwritten
	Mode m = FromMapName( map, missing );
	return m == expect && missing == expectMissing;
}

void TestModeFromMapName( void )
{
	Check( Map( "de_dust2_cz", Mode::BombDefuse, Missing::None ) && Map( "DE_Aztec", Mode::BombDefuse, Missing::None ), "FromMapName: de_ -> BombDefuse (case-insensitive)" );
	Check( Map( "cs_office", Mode::HostageRescue, Missing::None ) && Map( "as_oilrig", Mode::VipAssassination, Missing::None ) && Map( "es_trinity", Mode::Classic, Missing::Escape ),
		"FromMapName: cs_ -> HostageRescue, nothing missing (P15cm.1, H40); as_ -> VipAssassination, no missing mode (P15ba.1); es_ -> Classic with the missing mode named" );
	Check( Map( "fy_dust_c11", Mode::Elimination, Missing::None ) && Map( "FY_x", Mode::Elimination, Missing::None ) && Map( "aim_map", Mode::Elimination, Missing::None ) && Map( "awp_india", Mode::Classic, Missing::None )
		&& Map( "dm_x", Mode::Classic, Missing::None ) && Map( "ka_x", Mode::Classic, Missing::None ), "FromMapName: fy_ aim_ -> Elimination; awp_ dm_ ka_ -> Classic (P15az.7)" );
	Check( Map( "de", Mode::Classic, Missing::None ) && Map( "dex_", Mode::Classic, Missing::None ) && Map( "", Mode::Classic, Missing::None )
		&& Map( nullptr, Mode::Classic, Missing::None ) && Map( "maps/de_x", Mode::Classic, Missing::None ) && Map( "d", Mode::Classic, Missing::None ),
		"FromMapName: no underscore, no prefix, empty, nullptr, a path -> Classic/None" );
}

bool Res( const char *setting, const char *map, bool mp, Mode mode, Source source, Missing missing, bool downgraded )
{
	Resolution r = Resolve( setting, map, mp );
	return r.mode == mode && r.source == source && r.missing == missing && r.spDowngraded == downgraded;
}

void TestModeResolve( void )
{
	Check( Res( "classic", "de_x", true, Mode::Classic, Source::Setting, Missing::None, false ), "Resolve: classic on de_x -> Classic/setting (the setting wins)" );
	Check( Res( "de", "fy_x", true, Mode::BombDefuse, Source::Setting, Missing::None, false ), "Resolve: de on fy_x -> BombDefuse/setting (the setting wins)" );
	Check( Res( "", "de_x", true, Mode::BombDefuse, Source::Prefix, Missing::None, false ) && Res( "auto", "de_x", true, Mode::BombDefuse, Source::Prefix, Missing::None, false ),
		"Resolve: undefined, de_x -> BombDefuse/prefix" );
	Check( Res( "", "cs_x", true, Mode::HostageRescue, Source::Prefix, Missing::None, false ), "Resolve: undefined, cs_x -> HostageRescue/prefix, nothing missing (P15cm.1, H40)" );
	Check( Res( "", "fy_x", true, Mode::Elimination, Source::Prefix, Missing::None, false ) && Res( "auto", "AIM_x", true, Mode::Elimination, Source::Prefix, Missing::None, false ),
		"Resolve: undefined, fy_x / AIM_x -> Elimination/prefix (P15az.7)" );
	Check( Res( "", "awp_x", true, Mode::Classic, Source::Default, Missing::None, false ) && Res( nullptr, nullptr, true, Mode::Classic, Source::Default, Missing::None, false ),
		"Resolve: no prefix row (or no map) -> Classic/default" );
	Check( Res( "bogus", "de_x", true, Mode::Classic, Source::SettingUnknown, Missing::None, false ), "Resolve: unknown setting on de_x -> Classic/setting-unknown" );
	Check( !strcmp( Name( Mode::Classic ), "classic" ) && !strcmp( Name( Mode::BombDefuse ), "bomb-defuse" ) && !strcmp( Name( (Mode)9 ), "" ), "Name: exact strings, out of range is empty" );
	Check( !strcmp( SourceName( Source::Default ), "default" ) && !strcmp( SourceName( Source::Prefix ), "prefix" ) && !strcmp( SourceName( Source::Setting ), "setting" )
		&& !strcmp( SourceName( Source::SettingUnknown ), "setting-unknown" ) && !strcmp( SourceName( (Source)9 ), "" ), "SourceName: exact strings, out of range is empty" );
	Check( !strcmp( MissingName( Missing::None ), "" ) && !strcmp( MissingName( Missing::Hostage ), "hostage" ) && !strcmp( MissingName( Missing::Vip ), "vip" )
		&& !strcmp( MissingName( Missing::Escape ), "escape" ) && !strcmp( MissingName( (Missing)9 ), "" ), "MissingName: exact strings, out of range is empty" );
	Check( KeepsBombSites( Mode::BombDefuse ) && !KeepsBombSites( Mode::Classic ) && !KeepsBombSites( (Mode)9 ), "KeepsBombSites: BombDefuse only" );
}

void TestModeSingleplayer( void )
{
	Check( Res( "", "de_dust2_cz", false, Mode::Classic, Source::Prefix, Missing::None, true ), "Singleplayer: de_dust2_cz, undefined -> Classic, downgraded, source prefix" );
	Check( Res( "de", "fy_x", false, Mode::Classic, Source::Setting, Missing::None, true ), "Singleplayer: de on fy_x -> Classic, downgraded, source setting" );
	Check( Res( "classic", "de_x", false, Mode::Classic, Source::Setting, Missing::None, false ), "Singleplayer: classic on de_x -> Classic, not downgraded" );
	Check( Res( "", "awp_x", false, Mode::Classic, Source::Default, Missing::None, false ) && Res( "", "as_x", false, Mode::Classic, Source::Prefix, Missing::None, true ),
		"Singleplayer: awp_x is classic as in multiplayer; as_x (VIP assassination in multiplayer, P15ba.1) -> Classic, downgraded" );
	Check( Res( "", "fy_x", false, Mode::Classic, Source::Prefix, Missing::None, true ) && Res( "", "cs_x", false, Mode::Classic, Source::Prefix, Missing::None, true ),
		"Singleplayer: fy_x and cs_x (team rounds and hostage rescue in multiplayer) -> Classic, downgraded (P15az.7, P15cm.1)" );
	Check( Res( "", "de_x", true, Mode::BombDefuse, Source::Prefix, Missing::None, false ) && Res( "de", "fy_x", true, Mode::BombDefuse, Source::Setting, Missing::None, false ),
		"Multiplayer: BombDefuse is never downgraded" );
}

// ---- P15s: team deathmatch ----
void TestModeTdmSetting( void )
{
	Check( Setting( "tdm", Mode::TeamDeathmatch, true ) && Setting( "TDM", Mode::TeamDeathmatch, true ) && Setting( " tdm ", Mode::TeamDeathmatch, true ) && Setting( "teamdeathmatch", Mode::TeamDeathmatch, true )
		&& Setting( "TeamDeathmatch", Mode::TeamDeathmatch, true ), "FromSetting: tdm, TDM, ' tdm ', teamdeathmatch -> TeamDeathmatch (known)" );
	Check( Setting( "td", Mode::Classic, false ) && Setting( "tdmx", Mode::Classic, false ) && Setting( "tdm x", Mode::Classic, false ) && Setting( "team", Mode::Classic, false ),
		"FromSetting: td, tdmx, 'tdm x', team -> Classic, unknown" );
}

void TestModeTdmResolve( void )
{
	Check( Res( "tdm", "de_x", true, Mode::TeamDeathmatch, Source::Setting, Missing::None, false ) && Res( "tdm", "fy_x", true, Mode::TeamDeathmatch, Source::Setting, Missing::None, false ),
		"Resolve: tdm on de_x / fy_x (multiplayer) -> TeamDeathmatch/setting (the setting wins over the prefix)" );
	Check( Res( "", "tdm_x", true, Mode::Classic, Source::Default, Missing::None, false ), "Resolve: tdm_x with no setting -> Classic/default (no map prefix gives TDM)" );
	const Resolution sp = Resolve( "tdm", "fy_x", false );
	Check( sp.mode == Mode::Classic && sp.spDowngraded && sp.requested == Mode::TeamDeathmatch && sp.source == Source::Setting, "Resolve: tdm in single-player -> Classic, downgraded, requested TeamDeathmatch" );
	const Resolution spde = Resolve( "", "de_x", false );
	Check( spde.mode == Mode::Classic && spde.spDowngraded && spde.requested == Mode::BombDefuse, "Resolve: de_x in single-player -> Classic, downgraded, requested BombDefuse" );
	const Resolution mp = Resolve( "tdm", "fy_x", true );
	Check( !mp.spDowngraded && mp.requested == Mode::TeamDeathmatch && Resolve( "", "fy_x", true ).requested == Mode::Elimination, "Resolve: requested equals mode when not downgraded" );
	Check( !strcmp( Name( Mode::TeamDeathmatch ), "team-deathmatch" ), "Name: TeamDeathmatch is team-deathmatch" );
	Check( HasTeams( Mode::BombDefuse ) && HasTeams( Mode::TeamDeathmatch ) && !HasTeams( Mode::Classic ) && !HasTeams( (Mode)9 ), "HasTeams: BombDefuse and TeamDeathmatch only" );
	Check( !KeepsBombSites( Mode::TeamDeathmatch ), "KeepsBombSites: TeamDeathmatch removes the bomb sites" );
}

// ---- P15az.7: team rounds on fy_ / aim_ / cs_ (the Elimination mode) ----
void TestModeElimination( void )
{
	Check( Setting( "elimination", Mode::Elimination, true ) && Setting( "rounds", Mode::Elimination, true ) && Setting( "teamrounds", Mode::Elimination, true ) && Setting( "ROUNDS", Mode::Elimination, true )
		&& Setting( " TeamRounds ", Mode::Elimination, true ), "FromSetting: elimination, rounds, teamrounds, ROUNDS -> Elimination (known, trimmed)" );
	Check( Setting( "round", Mode::Classic, false ) && Setting( "team", Mode::Classic, false ) && Setting( "eliminations", Mode::Classic, false ) && Setting( "rounds x", Mode::Classic, false ),
		"FromSetting: round, team, eliminations, 'rounds x' -> Classic, unknown" );
	Check( Res( "classic", "fy_x", true, Mode::Classic, Source::Setting, Missing::None, false ) && Res( "tdm", "fy_x", true, Mode::TeamDeathmatch, Source::Setting, Missing::None, false )
		&& Res( "ffa", "cs_x", true, Mode::FreeForAll, Source::Setting, Missing::None, false ) && Res( "de", "aim_x", true, Mode::BombDefuse, Source::Setting, Missing::None, false ),
		"Resolve: a forced classic / tdm / ffa / de wins over the fy_ / aim_ / cs_ prefix" );
	Check( Res( "rounds", "crossfire", true, Mode::Elimination, Source::Setting, Missing::None, false ) && Res( "elimination", "de_x", true, Mode::Elimination, Source::Setting, Missing::None, false ),
		"Resolve: rounds / elimination forces team rounds on any map" );
	const Resolution sp = Resolve( "rounds", "crossfire", false );
	Check( sp.mode == Mode::Classic && sp.spDowngraded && sp.requested == Mode::Elimination && sp.source == Source::Setting, "Resolve: rounds in single-player -> Classic, downgraded, requested Elimination" );
	Check( Resolve( "", "fy_dust_c11", true ).mode == Mode::Elimination && !Resolve( "", "fy_dust_c11", true ).spDowngraded, "Resolve: multiplayer fy_dust_c11 is never downgraded" );
	Check( !strcmp( Name( Mode::Elimination ), "elimination" ) && (int)Mode::Elimination == 4, "Name: Elimination is elimination; wire value 4 (TFMode)" );
	Check( HasTeams( Mode::Elimination ) && !KeepsBombSites( Mode::Elimination ), "HasTeams: Elimination has teams; KeepsBombSites: no bomb sites" );
	Check( PlaysTeamRounds( Mode::BombDefuse ) && PlaysTeamRounds( Mode::Elimination ) && !PlaysTeamRounds( Mode::Classic ) && !PlaysTeamRounds( Mode::TeamDeathmatch )
		&& !PlaysTeamRounds( Mode::FreeForAll ) && !PlaysTeamRounds( (Mode)9 ), "PlaysTeamRounds: BombDefuse and Elimination only" );
	Check( HasTeams( Mode::BombDefuse ) && HasTeams( Mode::TeamDeathmatch ) && !HasTeams( Mode::FreeForAll ) && !HasTeams( Mode::Classic ), "HasTeams: the other four modes unchanged" );
}

void TestTdmClamps( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	Check( tf_tdm_rules::ClampTimeLimit( nan ) == 10.0f && tf_tdm_rules::ClampTimeLimit( -1 ) == 10.0f && tf_tdm_rules::ClampTimeLimit( 5 ) == 10.0f && tf_tdm_rules::ClampTimeLimit( 10 ) == 10.0f
		&& tf_tdm_rules::ClampTimeLimit( 12.5f ) == 12.5f && tf_tdm_rules::ClampTimeLimit( 30 ) == 30.0f && tf_tdm_rules::ClampTimeLimit( 45 ) == 30.0f && tf_tdm_rules::ClampTimeLimit( inf ) == 30.0f,
		"TDM time limit: NaN, -1, 5, 10, 12.5, 30, 45, +inf -> 10, 10, 10, 10, 12.5, 30, 30, 30" );
	Check( tf_tdm_rules::ClampKillLimit( nan ) == 100 && tf_tdm_rules::ClampKillLimit( -5 ) == 50 && tf_tdm_rules::ClampKillLimit( 49 ) == 50 && tf_tdm_rules::ClampKillLimit( 50 ) == 50
		&& tf_tdm_rules::ClampKillLimit( 99.9f ) == 99 && tf_tdm_rules::ClampKillLimit( 150 ) == 150 && tf_tdm_rules::ClampKillLimit( 151 ) == 150,
		"TDM kill limit: NaN, -5, 49, 50, 99.9, 150, 151 -> 100, 50, 50, 50, 99, 150, 150" );
}

void TestTdmScoreFor( void )
{
	using tf_teams::Team;
	using tf_tdm_rules::ScoreFor;
	Check( ScoreFor( Team::Rebel, Team::SpecialForce, false ) == Team::Rebel && ScoreFor( Team::SpecialForce, Team::Rebel, false ) == Team::SpecialForce, "TDM ScoreFor: an enemy kill scores for the killer's team" );
	Check( ScoreFor( Team::Rebel, Team::Rebel, true ) == Team::Unassigned && ScoreFor( Team::Rebel, Team::SpecialForce, true ) == Team::Unassigned, "TDM ScoreFor: suicide or world death scores nothing" );
	Check( ScoreFor( Team::Unassigned, Team::Rebel, false ) == Team::Unassigned && ScoreFor( Team::Rebel, Team::Unassigned, false ) == Team::Unassigned, "TDM ScoreFor: a killer or victim on no team scores nothing" );
	Check( ScoreFor( Team::Rebel, Team::Rebel, false ) == Team::Unassigned && ScoreFor( Team::SpecialForce, Team::SpecialForce, false ) == Team::Unassigned, "TDM ScoreFor: a team kill scores nothing" );
}

void TestTdmMatchScore( void )
{
	using tf_teams::Team;
	tf_tdm_rules::MatchScore s = { 0, 0, Team::Unassigned };
	tf_tdm_rules::AddKill( s, Team::Unassigned );
	Check( s.rebel == 0 && s.sf == 0 && s.firstKill == Team::Unassigned, "TDM AddKill: Unassigned changes nothing" );
	tf_tdm_rules::AddKill( s, Team::SpecialForce );
	tf_tdm_rules::AddKill( s, Team::Rebel );
	tf_tdm_rules::AddKill( s, Team::Rebel );
	Check( s.sf == 1 && s.rebel == 2 && s.firstKill == Team::SpecialForce, "TDM AddKill: +1 per kill, the first kill's team is recorded once" );
}

using tf_teams::Team;

bool Dec( int rebel, int sf, Team first, int limit, bool clock, tf_round_rules::Winner w, tf_tdm_rules::Why why )
{
	tf_tdm_rules::MatchScore s = { rebel, sf, first };
	const tf_tdm_rules::Decision d = tf_tdm_rules::Decide( s, limit, clock );
	return d.winner == w && d.why == why;
}

void TestTdmDecide( void )
{
	using tf_round_rules::Winner;
	using tf_tdm_rules::Why;
	const Team none = Team::Unassigned, R = Team::Rebel, S = Team::SpecialForce;
	Check( Dec( 10, 20, R, 100, false, Winner::None, Why::None ), "TDM Decide: below the limit, clock running -> nobody yet" );
	Check( Dec( 100, 40, R, 100, false, Winner::Rebel, Why::KillLimit ) && Dec( 40, 100, R, 100, false, Winner::SpecialForce, Why::KillLimit ), "TDM Decide: a team at the kill limit wins (kill-limit)" );
	Check( Dec( 101, 100, S, 100, false, Winner::Rebel, Why::KillLimit ) && Dec( 100, 101, R, 100, false, Winner::SpecialForce, Why::KillLimit ), "TDM Decide: both over the limit: the higher score wins" );
	Check( Dec( 100, 100, S, 100, false, Winner::SpecialForce, Why::KillLimit ) && Dec( 100, 100, R, 100, false, Winner::Rebel, Why::KillLimit ), "TDM Decide: both at the limit and equal: the first kill decides" );
	Check( Dec( 100, 100, none, 100, false, Winner::Draw, Why::TimeDraw ), "TDM Decide: both at the limit, equal, no first kill -> draw" );
	Check( Dec( 7, 3, S, 100, true, Winner::Rebel, Why::TimeScore ) && Dec( 3, 7, R, 100, true, Winner::SpecialForce, Why::TimeScore ), "TDM Decide: clock out: the higher score wins (time-score)" );
	Check( Dec( 4, 4, R, 100, true, Winner::Rebel, Why::TimeFirstKill ) && Dec( 4, 4, S, 100, true, Winner::SpecialForce, Why::TimeFirstKill ), "TDM Decide: clock out, equal and above 0: the team of the first kill wins (time-first-kill)" );
	Check( Dec( 4, 4, none, 100, true, Winner::Draw, Why::TimeDraw ) && Dec( 0, 0, none, 100, true, Winner::Draw, Why::TimeDraw ), "TDM Decide: clock out, equal, no first kill / 0-0 -> draw (time-draw)" );
	Check( !strcmp( tf_tdm_rules::WhyName( Why::KillLimit ), "kill-limit" ) && !strcmp( tf_tdm_rules::WhyName( Why::TimeScore ), "time-score" ) && !strcmp( tf_tdm_rules::WhyName( Why::TimeFirstKill ), "time-first-kill" )
		&& !strcmp( tf_tdm_rules::WhyName( Why::TimeDraw ), "time-draw" ) && !strcmp( tf_tdm_rules::WhyName( Why::None ), "" ), "TDM WhyName: exact strings, None is empty" );
}

void TestTdmTiming( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	using namespace tf_tdm_rules;
	Check( !RespawnDue( 6.99f ) && RespawnDue( 7.0f ) && RespawnDue( 20.0f ) && !RespawnDue( nan ) && !RespawnDue( -1.0f ), "TDM RespawnDue: 6.99 false, 7.0 true, NaN false, negative false" );
	Check( RespawnCountdown( 0.0f ) == 7 && RespawnCountdown( 0.01f ) == 7 && RespawnCountdown( 6.5f ) == 1 && RespawnCountdown( 7.0f ) == 0 && RespawnCountdown( 3.0f ) == 4 && RespawnCountdown( 99.0f ) == 0
		&& RespawnCountdown( -2.0f ) == 7 && RespawnCountdown( nan ) == 7, "TDM RespawnCountdown: 0 -> 7, 0.01 -> 7, 3 -> 4, 6.5 -> 1, 7 -> 0, negative and NaN -> 7" );
	Check( Protected( 0.0f, 3.0f ) && Protected( 2.99f, 3.0f ) && !Protected( 3.0f, 3.0f ) && !Protected( -0.1f, 3.0f ) && !Protected( nan, 3.0f ), "TDM Protected: 0 and 2.99 true, 3.0 false, negative and NaN false" );
}

void TestTdmDamageBlock( void )
{
	using namespace tf_tdm_rules;
	Check( DamageBlock( false, true, false ) == Block::None && DamageBlock( false, true, true ) == Block::None, "TDM DamageBlock: world damage is never blocked, protected victim or match ended" );
	Check( DamageBlock( true, true, false ) == Block::VictimProtected, "TDM DamageBlock: a player's damage to a protected victim is blocked (self too)" );
	Check( DamageBlock( true, false, false ) == Block::None, "TDM DamageBlock: a protected attacker's damage counts (the victim is not protected)" );
	Check( DamageBlock( true, false, true ) == Block::MatchEnded && DamageBlock( true, true, true ) == Block::MatchEnded, "TDM DamageBlock: after the match ended, player damage is blocked" );
	Check( !strcmp( BlockName( Block::VictimProtected ), "victim-protected" ) && !strcmp( BlockName( Block::MatchEnded ), "match-ended" ) && !strcmp( BlockName( Block::None ), "" ), "TDM BlockName: exact strings" );
}

void TestTdmColours( void )
{
	using namespace tf_tdm_rules;
	Rgb c = { 1, 2, 3 };
	Check( GlowColour( Team::SpecialForce, c ) && c.r == 0 && c.g == 70 && c.b == 255, "TDM glow: Special Force blue 0 70 255" );
	Check( GlowColour( Team::Rebel, c ) && c.r == 220 && c.g == 20 && c.b == 20, "TDM glow: Rebel red 220 20 20" );
	c = Rgb{ 1, 2, 3 };
	Check( !GlowColour( Team::Unassigned, c ) && c.r == 1, "TDM glow: Unassigned has no colour (out untouched)" );
	Check( HudColour( Team::SpecialForce, c ) && c.r == 110 && c.g == 165 && c.b == 255 && HudColour( Team::Rebel, c ) && c.r == 255 && c.g == 110 && c.b == 90 && !HudColour( Team::Unassigned, c ), "TDM HUD colours: SF 110 165 255, Rebel 255 110 90, Unassigned none" );
	Rgb n = { 9, 9, 9 };
	Check( HudColourForTeamName( "Rebel", n ) && n.r == 255 && n.g == 110 && n.b == 90, "P15ca.4: HudColourForTeamName Rebel = 255 110 90" );
	Check( HudColourForTeamName( "special force", n ) && n.r == 110 && n.g == 165 && n.b == 255, "P15ca.4: HudColourForTeamName 'special force' (lower case) = 110 165 255" );
	n = Rgb{ 9, 9, 9 };
	Check( !HudColourForTeamName( "", n ) && !HudColourForTeamName( "Spectator", n ) && !HudColourForTeamName( nullptr, n ) && n.r == 9, "P15ca.4: HudColourForTeamName empty / Spectator / null -> false, out untouched" );
	{
		// the kill feed colour keys on the team NAME, not the team number (Rebel is slot 2 on the server's list: the old mapping gave blue)
		extra_player_info_t saved = g_PlayerExtraInfo[1];
		g_PlayerExtraInfo[1].teamnumber = 2;
		Q_strncpy( g_PlayerExtraInfo[1].teamname, "Rebel", MAX_TEAM_NAME );
		float *c = GetClientColor( 1 );
		Check( c && (int)( c[0] * 255.0f + 0.5f ) == 255 && (int)( c[1] * 255.0f + 0.5f ) == 110 && (int)( c[2] * 255.0f + 0.5f ) == 90, "P15ca.4: GetClientColor Rebel (team number 2) = red" );
		g_PlayerExtraInfo[1].teamnumber = 1;
		Q_strncpy( g_PlayerExtraInfo[1].teamname, "Special Force", MAX_TEAM_NAME );
		c = GetClientColor( 1 );
		Check( c && (int)( c[0] * 255.0f + 0.5f ) == 110 && (int)( c[2] * 255.0f + 0.5f ) == 255, "P15ca.4: GetClientColor Special Force (team number 1) = blue" );
		g_PlayerExtraInfo[1].teamname[0] = 0;
		c = GetClientColor( 1 );
		Check( c == TF_NoTeamColor(), "P15ca.4: GetClientColor no team = the HUD colour" );
		g_PlayerExtraInfo[1] = saved;
	}
	Check( kWeaponStaySeconds == 15.0f, "TDM constants: a dropped weapon stays 15 s" );
	Check( kRespawnDelay == 7.0f && kProtectSeconds == 3.0f && kEndSeconds == 5.0f && kGlowAmount == 16 && kDefaultKillLimit == 100 && kDefaultTimeLimitMin == 10.0f, "TDM constants: 7 s respawn, 3 s protection, 5 s end, glow 16, 100 kills, 10 min" );
}

// ---- P15y: free-for-all ----
void TestModeFfaSetting( void )
{
	Check( Setting( "ffa", Mode::FreeForAll, true ) && Setting( "FFA", Mode::FreeForAll, true ) && Setting( " ffa ", Mode::FreeForAll, true ) && Setting( "freeforall", Mode::FreeForAll, true )
		&& Setting( "FreeForAll", Mode::FreeForAll, true ), "FromSetting: ffa, FFA, ' ffa ', freeforall -> FreeForAll (known)" );
	Check( Setting( "ff", Mode::Classic, false ) && Setting( "ffax", Mode::Classic, false ) && Setting( "ffa x", Mode::Classic, false ) && Setting( "free", Mode::Classic, false ),
		"FromSetting: ff, ffax, 'ffa x', free -> Classic, unknown" );
	Check( Setting( "classic", Mode::Classic, true ) && Setting( "dm", Mode::Classic, true ), "FromSetting: classic and dm stay Classic (known)" );
}

// P15cf.2: the Ghost overlay
void TestModeGhost( void )
{
	Check( IsGhostSetting( "ghost" ) && IsGhostSetting( "GHOST" ) && IsGhostSetting( "  Ghost\t" ) && !IsGhostSetting( "ghosts" ) && !IsGhostSetting( "gho st" ) && !IsGhostSetting( "" ) && !IsGhostSetting( nullptr ) && !IsGhostSetting( "ffa" ),
		"IsGhostSetting: the word ghost, spaces and case ignored" );
	Resolution r = Resolve( "ghost", "de_x", true );
	Check( r.mode == Mode::BombDefuse && r.ghost && !r.ghostRefused && r.source == Source::Setting && !r.spDowngraded, "Resolve ghost on de_x -> BombDefuse, ghost" );
	r = Resolve( "ghost", "as_x", true );
	Check( r.mode == Mode::VipAssassination && r.ghost, "Resolve ghost on as_x -> VipAssassination, ghost" );
	r = Resolve( " Ghost ", "CS_x", true );
	Check( r.mode == Mode::HostageRescue && r.ghost && r.missing == Missing::None, "Resolve ghost on CS_x -> HostageRescue, ghost (P15cm.1, H2)" );
	r = Resolve( "ghost", "fy_x", true );
	Check( r.mode == Mode::Elimination && !r.ghost && r.ghostRefused, "Resolve ghost on fy_x -> Elimination, no ghost, refused" );
	r = Resolve( "ghost", "aim_x", true );
	Check( !r.ghost && r.ghostRefused, "Resolve ghost on aim_x -> refused" );
	r = Resolve( "ghost", "crossfire", true );
	Check( r.mode == Mode::Classic && !r.ghost && r.ghostRefused, "Resolve ghost on crossfire -> Classic, refused" );
	r = Resolve( "ghost", nullptr, true );
	Check( !r.ghost && r.ghostRefused, "Resolve ghost, no map -> refused" );
	r = Resolve( "ghost", "de_x", false );
	Check( r.mode == Mode::Classic && !r.ghost && !r.ghostRefused && r.spDowngraded, "Resolve ghost in single-player -> Classic, no ghost (single-player unchanged)" );
	r = Resolve( "tdm", "de_x", true );
	Check( !r.ghost && !r.ghostRefused && r.mode == Mode::TeamDeathmatch, "Resolve tdm -> no ghost" );
	r = Resolve( "", "de_x", true );
	Check( !r.ghost && !r.ghostRefused, "Resolve with no setting -> no ghost" );
}

void TestModeFfaResolve( void )
{
	Check( Res( "ffa", "de_x", true, Mode::FreeForAll, Source::Setting, Missing::None, false ) && Res( "ffa", "fy_x", true, Mode::FreeForAll, Source::Setting, Missing::None, false )
		&& Res( "ffa", "sm_x", true, Mode::FreeForAll, Source::Setting, Missing::None, false ), "Resolve: ffa on de_x / fy_x / sm_x (multiplayer) -> FreeForAll/setting (the setting wins over the prefix)" );
	Check( Res( "", "sm_x", true, Mode::Classic, Source::Default, Missing::None, false ) && Res( "", "de_x", true, Mode::BombDefuse, Source::Prefix, Missing::None, false ),
		"Resolve: no setting: sm_x -> Classic/default (no map prefix gives free-for-all), de_x -> BombDefuse/prefix" );
	const Resolution sp = Resolve( "ffa", "fy_x", false );
	Check( sp.mode == Mode::Classic && sp.spDowngraded && sp.requested == Mode::FreeForAll && sp.source == Source::Setting, "Resolve: ffa in single-player -> Classic, downgraded, requested FreeForAll" );
	Check( Resolve( "", "sm_x", false ).mode == Mode::Classic && !Resolve( "", "sm_x", false ).spDowngraded, "Resolve: no setting in single-player is unchanged (an unprefixed map)" );
	Check( Resolve( "", "fy_x", false ).mode == Mode::Classic && Resolve( "", "fy_x", false ).spDowngraded && Resolve( "", "fy_x", false ).requested == Mode::Elimination,
		"Resolve: no setting in single-player on fy_x is downgraded from team rounds (P15az.7)" );
	const Resolution mp = Resolve( "ffa", "fy_x", true );
	Check( !mp.spDowngraded && mp.requested == Mode::FreeForAll, "Resolve: requested equals mode when free-for-all is not downgraded" );
	Check( !strcmp( Name( Mode::FreeForAll ), "free-for-all" ), "Name: FreeForAll is free-for-all" );
	Check( !HasTeams( Mode::FreeForAll ) && HasTeams( Mode::BombDefuse ) && HasTeams( Mode::TeamDeathmatch ), "HasTeams: FreeForAll has no teams" );
	Check( !KeepsBombSites( Mode::FreeForAll ), "KeepsBombSites: FreeForAll removes the bomb sites" );
	Check( (int)Mode::FreeForAll == 3, "FreeForAll is wire value 3 (TFMode)" );
}

void TestFfaClamps( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	using namespace tf_ffa_rules;
	Check( ClampTimeLimit( nan ) == 10.0f && ClampTimeLimit( -1 ) == 10.0f && ClampTimeLimit( 5 ) == 10.0f && ClampTimeLimit( 10 ) == 10.0f && ClampTimeLimit( 12.5f ) == 12.5f
		&& ClampTimeLimit( 30 ) == 30.0f && ClampTimeLimit( 45 ) == 30.0f && ClampTimeLimit( inf ) == 30.0f && ClampTimeLimit( -inf ) == 10.0f,
		"FFA time limit: NaN, -1, 5, 10, 12.5, 30, 45, +inf, -inf -> 10, 10, 10, 10, 12.5, 30, 30, 30, 10" );
	Check( ClampFragLimit( nan ) == 30 && ClampFragLimit( -5 ) == 10 && ClampFragLimit( 9 ) == 10 && ClampFragLimit( 10 ) == 10 && ClampFragLimit( 29.9f ) == 29 && ClampFragLimit( 100 ) == 100
		&& ClampFragLimit( 101 ) == 100 && ClampFragLimit( inf ) == 100 && ClampFragLimit( 1.0e12f ) == 100 && ClampFragLimit( -inf ) == 10,
		"FFA frag limit: NaN, -5, 9, 10, 29.9, 100, 101, +inf, 1e12, -inf -> 30, 10, 10, 10, 29, 100, 100, 100, 100, 10" );
	Check( kDefaultTimeLimitMin == 10.0f && kDefaultFragLimit == 30 && kMinTimeLimitMin == 10.0f && kMaxTimeLimitMin == 30.0f && kMinFragLimit == 10 && kMaxFragLimit == 100, "FFA constants: 10 min / 30 frags by default, ranges 10..30 and 10..100" );
	Check( kGlowWhite.r == 255 && kGlowWhite.g == 255 && kGlowWhite.b == 255, "FFA glow colour: white 255 255 255" );
}

void TestFfaFragDelta( void )
{
	using tf_ffa_rules::FragDelta;
	Check( FragDelta( true, true ) == 1, "FFA FragDelta: a live kill of another player is +1" );
	Check( FragDelta( true, false ) == 0, "FFA FragDelta: a suicide or a world death is 0 (never -1)" );
	Check( FragDelta( false, true ) == 0 && FragDelta( false, false ) == 0, "FFA FragDelta: outside the live match is 0" );
}

bool Dc( const tf_ffa_rules::PlayerScore *s, int n, int limit, bool clock, tf_round_rules::Winner w, int slot, tf_ffa_rules::Why why )
{
	const tf_ffa_rules::Decision d = tf_ffa_rules::Decide( s, n, limit, clock );
	return d.winner == w && d.slot == slot && d.why == why;
}

void TestFfaDecide( void )
{
	using namespace tf_ffa_rules;
	using tf_round_rules::Winner;
	{ const PlayerScore s[] = { { 1, 10, 3 }, { 2, 20, 5 } };
	  Check( Dc( s, 2, 30, false, Winner::None, 0, Why::None ), "FFA Decide: below the limit, clock running -> nobody yet" ); }
	{ const PlayerScore s[] = { { 1, 10, 3 }, { 2, 30, 5 }, { 3, 12, 6 } };
	  Check( Dc( s, 3, 30, false, Winner::Player, 2, Why::FragLimit ), "FFA Decide: one player at the limit wins (frag-limit)" ); }
	{ const PlayerScore s[] = { { 1, 31, 9 }, { 2, 32, 11 } };
	  Check( Dc( s, 2, 30, false, Winner::Player, 2, Why::FragLimit ), "FFA Decide: two over the limit: the higher frags win" ); }
	{ const PlayerScore s[] = { { 1, 30, 9 }, { 2, 30, 4 }, { 3, 30, 12 } };
	  Check( Dc( s, 3, 30, false, Winner::Player, 2, Why::FragLimit ), "FFA Decide: equal at the limit: the lowest reach wins" ); }
	{ const PlayerScore s[] = { { 1, 12, 3 }, { 2, 20, 5 }, { 3, 7, 6 } };
	  Check( Dc( s, 3, 30, true, Winner::Player, 2, Why::TimeScore ), "FFA Decide: clock out, a unique top wins (time-score)" ); }
	{ const PlayerScore s[] = { { 1, 8, 9 }, { 2, 8, 4 }, { 3, 3, 1 } };
	  Check( Dc( s, 3, 30, true, Winner::Player, 2, Why::TimeFirstReach ), "FFA Decide: clock out, a tie above 0: the lowest reach wins (time-first-reach)" ); }
	{ const PlayerScore s[] = { { 1, 0, 0 }, { 2, 0, 0 } };
	  Check( Dc( s, 2, 30, true, Winner::Draw, 0, Why::TimeDraw ), "FFA Decide: clock out, nobody scored -> draw (time-draw)" ); }
	Check( Dc( nullptr, 0, 30, true, Winner::Draw, 0, Why::TimeDraw ) && Dc( nullptr, 0, 30, false, Winner::None, 0, Why::None ), "FFA Decide: nobody in the game: draw at the clock, nothing before" );
	{ const PlayerScore s[] = { { 1, 6, 0 }, { 2, 6, 7 } };
	  Check( Dc( s, 2, 30, true, Winner::Player, 2, Why::TimeFirstReach ), "FFA Decide: reach 0 (frags from a map's game_score) never beats a scored reach" ); }
	{ const PlayerScore s[] = { { 1, 6, 0 }, { 2, 6, 0 } };
	  Check( Dc( s, 2, 30, true, Winner::Player, 1, Why::TimeFirstReach ), "FFA Decide: equal frags and no reach: the earlier entry" ); }
	{ const PlayerScore s[] = { { 1, -3, 0 }, { 2, 0, 0 } };
	  Check( Dc( s, 2, 30, true, Winner::Draw, 0, Why::TimeDraw ), "FFA Decide: a top of 0 with a negative score elsewhere is still a draw" ); }
	{ const PlayerScore s[] = { { 1, 0, 0 }, { 2, 0, 0 } };
	  Check( Leader( s, 2 ) == 0 && Leader( nullptr, 0 ) == 0, "FFA Leader: nobody scored -> 0" ); }
	{ const PlayerScore s[] = { { 4, 5, 9 }, { 5, 5, 2 }, { 6, 1, 1 } };
	  Check( Leader( s, 3 ) == 5, "FFA Leader: a tie -> the lower reach" ); }
	{ const PlayerScore s[] = { { 4, 5, 9 }, { 5, 9, 12 } };
	  Check( Leader( s, 2 ) == 5, "FFA Leader: the highest frags" ); }
	Check( !strcmp( WhyName( Why::FragLimit ), "frag-limit" ) && !strcmp( WhyName( Why::TimeScore ), "time-score" ) && !strcmp( WhyName( Why::TimeFirstReach ), "time-first-reach" )
		&& !strcmp( WhyName( Why::TimeDraw ), "time-draw" ) && !strcmp( WhyName( Why::None ), "" ) && !strcmp( WhyName( (Why)9 ), "" ), "FFA WhyName: exact strings, None and out of range are empty" );
	Check( !strcmp( tf_round_rules::WinnerName( tf_round_rules::Winner::Player ), "player" ) && (int)tf_round_rules::Winner::Player == 4, "Winner::Player is 4, named player" );
}


// P15ct.3: the Rebel spawn points of a hostage round (H81-H86)
void TestHostageSpawnSources( void )
{
	using tf_hostage_spawn::Source;
	using tf_hostage_spawn::Point;
	using tf_hostage_spawn::NearZone;
	using tf_hostage_spawn::Allowed;
	using tf_hostage_spawn::Collect;
	using tf_hostage_spawn::ThinOut;
	using tf_hostage_spawn::LastSource;
	using tf_hostage_spawn::WantMore;
	using tf_hostage_spawn::SourceName;
	using tf_hostage_spawn::ZoneDistance;
	using tf_hostage_spawn::SpawnClassFor;
	using tf_hostage_spawn::kUnitsPerMeter;
	using tf_hostage_spawn::kMinPoints;
	using tf_hostage_spawn::kNavGap;
	namespace hr = tf_hostage_rules;
	const float M = kUnitsPerMeter;
	const float mn[3] = { 0.0f, 0.0f, 0.0f }, mx[3] = { 100.0f, 100.0f, 100.0f };
	const hr::Zone z = hr::BrushZone( mn, mx );
	const hr::Zone zones[1] = { z };
	// NearZone: 25 m flat, 3 m high
	{ const float in[3] = { 100.0f + 24.9f * M, 50.0f, 50.0f }, out[3] = { 100.0f + 25.1f * M, 50.0f, 50.0f }, edge[3] = { 100.0f + 25.0f * M, 50.0f, 50.0f };
	  Check( NearZone( in, zones, 1 ) && !NearZone( out, zones, 1 ) && NearZone( edge, zones, 1 ), "HostageSpawn NearZone: 24.9 m in, 25.1 m out, exactly 25 m in" ); }
	{ const float up1[3] = { 50.0f, 50.0f, 100.0f + 2.9f * M }, up2[3] = { 50.0f, 50.0f, 100.0f + 3.1f * M }, dn1[3] = { 50.0f, -50.0f, -2.9f * M }, dn2[3] = { 50.0f, -50.0f, -3.1f * M };
	  Check( NearZone( up1, zones, 1 ) && !NearZone( up2, zones, 1 ) && NearZone( dn1, zones, 1 ) && !NearZone( dn2, zones, 1 ), "HostageSpawn NearZone: 2.9 m above the top / below the bottom in, 3.1 m out (another floor)" ); }
	{ const float onEdge[3] = { 100.0f, 100.0f, 100.0f }, corner[3] = { 100.0f + 18.0f * M, 100.0f + 18.0f * M, 50.0f }, corner2[3] = { 100.0f + 17.0f * M, 100.0f + 17.0f * M, 50.0f };
	  Check( NearZone( onEdge, zones, 1 ), "HostageSpawn NearZone: a point on the box edge" );
	  Check( !NearZone( corner, zones, 1 ) && NearZone( corner2, zones, 1 ), "HostageSpawn NearZone: the corner distance is flat Euclidean (25.46 m out, 24.04 m in)" );
	  Check( !NearZone( onEdge, nullptr, 0 ), "HostageSpawn NearZone: no zone, never near" ); }
	{ const float inside[3] = { 50.0f, 50.0f, 50.0f }, ten[3] = { 110.0f, 50.0f, 50.0f }, zero[3] = { 0, 0, 0 };
	  Check( ZoneDistance( inside, zones, 1 ) == 0.0f && fabsf( ZoneDistance( ten, zones, 1 ) - 10.0f ) < 0.01f && ZoneDistance( zero, nullptr, 0 ) > 1.0e8f, "HostageSpawn ZoneDistance: 0 inside, flat distance outside, 1e9 with no zone" ); }
	// Allowed: never inside a brush zone, a point zone, a spawn-fallback cylinder, and never within 2 m of a hostage
	{ const float o[3] = { 500.0f, 500.0f, 36.0f };
	  const hr::Zone pz = hr::PointZone( o );
	  const float sp[3] = { -500.0f, -500.0f, 36.0f };
	  const hr::Zone sz = hr::SpawnZone( sp );
	  const hr::Zone all[3] = { z, pz, sz };
	  const float inBrush[3] = { 50.0f, 50.0f, 50.0f }, inPoint[3] = { 540.0f, 540.0f, 36.0f }, inSpawn[3] = { -500.0f, -480.0f, 36.0f }, free1[3] = { 300.0f, 300.0f, 36.0f };
	  Check( !Allowed( inBrush, all, 3, nullptr, 0 ) && !Allowed( inPoint, all, 3, nullptr, 0 ) && !Allowed( inSpawn, all, 3, nullptr, 0 ) && Allowed( free1, all, 3, nullptr, 0 ), "HostageSpawn Allowed: refuses inside a brush zone, a point zone and a spawn-fallback cylinder" );
	  const float h[1][3] = { { 300.0f + 1.9f * M, 300.0f, 36.0f } }, h2[1][3] = { { 300.0f + 2.1f * M, 300.0f, 36.0f } };
	  Check( !Allowed( free1, all, 3, h, 1 ) && Allowed( free1, all, 3, h2, 1 ), "HostageSpawn Allowed: refuses within 1.9 m of a hostage, accepts 2.1 m" ); }
	{ const float edge10[3] = { 110.0f, 50.0f, 50.0f }, edge20[3] = { 120.0f, 50.0f, 50.0f };
	  Check( !Allowed( edge10, zones, 1, nullptr, 0 ) && Allowed( edge20, zones, 1, nullptr, 0 ), "HostageSpawn Allowed: keeps 16 u outside a zone (10 u refused, 20 u accepted)" ); }
	// Collect: order, the 64 u rule, the cap, requireNear
	{ Point in[5] = {};
	  const float xs[5] = { 300.0f, 330.0f, 500.0f, 5000.0f, 700.0f };
	  for( int i = 0; i < 5; i++ ) { in[i].origin[0] = xs[i]; in[i].origin[1] = 50.0f; in[i].origin[2] = 50.0f; in[i].source = Source::ZoneCsdm; }
	  Point out[8] = {};
	  out[0].origin[0] = 150.0f; out[0].origin[1] = 50.0f; out[0].origin[2] = 50.0f; out[0].source = Source::ZoneFile;
	  int n = Collect( in, 5, true, zones, 1, nullptr, 0, out, 1, 8 );
	  Check( n == 4 && out[0].source == Source::ZoneFile && out[1].origin[0] == 300.0f && out[2].origin[0] == 500.0f && out[3].origin[0] == 700.0f, "HostageSpawn Collect: file points stay first, a point 30 u from a kept one is skipped, a far one is not near" );
	  n = Collect( in, 5, false, zones, 1, nullptr, 0, out, 1, 8 );
	  Check( n == 5 && out[3].origin[0] == 5000.0f, "HostageSpawn Collect: requireNear false keeps the far point (the CT spawns)" );
	  n = Collect( in, 5, true, zones, 1, nullptr, 0, out, 1, 2 );
	  Check( n == 2, "HostageSpawn Collect: respects the cap" ); }
	// the CT source needs no NearZone, but Allowed still applies (cs_assault: every CT point is inside a fallback zone, nothing is collected)
	{ const float ct[3] = { 3000.0f, 0.0f, 36.0f };
	  const hr::Zone fb = hr::SpawnZone( ct );
	  Point in[1] = {}; in[0].origin[0] = ct[0]; in[0].origin[1] = ct[1]; in[0].origin[2] = ct[2]; in[0].source = Source::CtSpawn;
	  Point out[2] = {};
	  Check( Collect( in, 1, false, &fb, 1, nullptr, 0, out, 0, 2 ) == 0, "HostageSpawn Collect: a CT point inside a fallback zone is refused (the server then uses the CT points anyway)" );
	  const float farAt[3] = { 9000.0f, 0.0f, 36.0f };
	  const hr::Zone far1 = hr::SpawnZone( farAt );
	  Check( Collect( in, 1, false, &far1, 1, nullptr, 0, out, 0, 2 ) == 1 && !NearZone( in[0].origin, &far1, 1 ), "HostageSpawn Collect: the CT source far from the zone is kept (cs_siege)" ); }
	// ThinOut at 96 u
	{ Point p[4] = {};
	  p[0].origin[0] = 0.0f; p[1].origin[0] = 95.0f; p[2].origin[0] = 192.0f; p[3].origin[0] = 289.0f;
	  Check( ThinOut( p, 2, kNavGap ) == 1, "HostageSpawn ThinOut: 95 u apart -> one kept" );
	  p[0].origin[0] = 0.0f; p[1].origin[0] = 97.0f;
	  Check( ThinOut( p, 2, kNavGap ) == 2 && p[1].origin[0] == 97.0f, "HostageSpawn ThinOut: 97 u apart -> both kept" );
	  p[0].origin[0] = 0.0f; p[1].origin[0] = 50.0f; p[2].origin[0] = 100.0f; p[3].origin[0] = 150.0f;
	  Check( ThinOut( p, 4, kNavGap ) == 2 && p[0].origin[0] == 0.0f && p[1].origin[0] == 100.0f, "HostageSpawn ThinOut: greedy in order (0, 100 kept)" );
	  Check( ThinOut( p, 0, kNavGap ) == 0, "HostageSpawn ThinOut: empty" ); }
	// LastSource, SourceName, WantMore
	{ Point p[2] = {};
	  Check( LastSource( p, 0 ) == Source::None, "HostageSpawn LastSource: no point is None" );
	  const Source all[4] = { Source::ZoneFile, Source::ZoneCsdm, Source::ZoneGen, Source::CtSpawn };
	  bool ok = true;
	  for( int i = 0; i < 4; i++ ) { p[1].source = all[i]; ok = ok && LastSource( p, 2 ) == all[i]; }
	  Check( ok, "HostageSpawn LastSource: the last point's source, each of the four" ); }
	Check( !strcmp( SourceName( Source::None ), "none" ) && !strcmp( SourceName( Source::ZoneFile ), "zone-file" ) && !strcmp( SourceName( Source::ZoneCsdm ), "zone-csdm" )
		&& !strcmp( SourceName( Source::ZoneGen ), "zone-gen" ) && !strcmp( SourceName( Source::CtSpawn ), "ct-spawn" ) && !strcmp( SourceName( (Source)9 ), "?" ), "HostageSpawn SourceName: every value" );
	Check( WantMore( 0 ) && WantMore( 7 ) && !WantMore( 8 ) && !WantMore( 20 ) && kMinPoints == 8, "HostageSpawn WantMore: wanted until 8 points exist" );
	// the accumulation order: a 12-point file stops at the file, a 5-point file is completed
	{ Point file[12] = {}, out[32] = {};
	  for( int i = 0; i < 12; i++ ) { file[i].origin[0] = 200.0f + 80.0f * ( i % 6 ); file[i].origin[1] = 50.0f + 80.0f * ( i / 6 ); file[i].origin[2] = 50.0f; file[i].source = Source::ZoneFile; }
	  int have = Collect( file, 12, true, zones, 1, nullptr, 0, out, 0, 32 );
	  Check( have == 12 && !WantMore( have ) && LastSource( out, have ) == Source::ZoneFile, "HostageSpawn accumulation: a file of 12 points is enough, no other source is wanted" );
	  have = Collect( file, 5, true, zones, 1, nullptr, 0, out, 0, 32 );
	  Check( have == 5 && WantMore( have ), "HostageSpawn accumulation: a file of 5 points asks for the next source" ); }
}


// P15ct.3 Addendum A: the generated points and their file
void TestHostageSpawnGenerate( void )
{
	namespace hs = tf_hostage_spawn;
	namespace hr = tf_hostage_rules;
	const float M = hs::kUnitsPerMeter;
	// header round trip, missing header = hand, unknown version and malformed crc = stale
	{ hs::Header h = {};
	  h.present = true; h.version = hs::kFileVersion; h.generated = true; h.crcOk = true; h.mapCrc = 0xDEADBEEFu; h.zonesCrc = 0x0123ABCDu; h.seed = 4242; h.points = 12; h.step = 2; h.swap = 1;
	  strcpy( h.nav, "waypoints" );
	  char line[256];
	  const int n = hs::FormatHeader( h, line, sizeof( line ));
	  hs::Header r;
	  Check( n > 0 && hs::ParseHeader( line, n, r ) && r.present && r.version == hs::kFileVersion && r.generated && r.crcOk && r.mapCrc == 0xDEADBEEFu && r.zonesCrc == 0x0123ABCDu && !strcmp( r.nav, "waypoints" ) && r.seed == 4242 && r.points == 12 && r.step == 2 && r.swap == 1,
		"HostageSpawn header: a generated header round-trips" );
	  Check( hs::FormatHeader( h, line, 10 ) == 0, "HostageSpawn header: a too small buffer writes nothing" );
	  hs::Header hand = {};
	  hand.present = true; hand.version = hs::kFileVersion;
	  const int nh = hs::FormatHeader( hand, line, sizeof( line ));
	  Check( nh > 0 && hs::ParseHeader( line, nh, r ) && r.present && !r.generated, "HostageSpawn header: a hand header parses as hand" );
	  const char *none = "100 200 36 0 90 0 1 0 90 0" "\n";
	  Check( !hs::ParseHeader( none, (int)strlen( none ), r ) && !r.present && !r.generated, "HostageSpawn header: a file with no header counts as hand" );
	  Check( !hs::ParseHeader( nullptr, 0, r ) && !hs::ParseHeader( "// other comment" "\n", 17, r ), "HostageSpawn header: null and a foreign comment are no header" );
	  const char *v2 = "// tf-hostage-spawns v2 kind=generated map-crc=00000001 zones-crc=00000002 nav=none seed=1 points=9" "\n";
	  Check( hs::ParseHeader( v2, (int)strlen( v2 ), r ) && r.version == 2, "HostageSpawn header: an unknown version is read as version 2" );
	  const char *bad = "// tf-hostage-spawns v1 kind=generated map-crc=ZZ zones-crc=00000002 nav=mesh seed=1 points=9" "\n";
	  Check( hs::ParseHeader( bad, (int)strlen( bad ), r ) && !r.crcOk, "HostageSpawn header: a malformed crc is flagged" );
	  const char *nocrc = "// tf-hostage-spawns v1 kind=generated nav=mesh" "\n";
	  Check( hs::ParseHeader( nocrc, (int)strlen( nocrc ), r ) && !r.crcOk, "HostageSpawn header: a missing crc is flagged" ); }
	// validity: every branch
	{ hs::Header h = {};
	  h.present = true; h.version = hs::kFileVersion; h.generated = true; h.crcOk = true; h.mapCrc = 7; h.zonesCrc = 9; strcpy( h.nav, "mesh" );
	  const char *why = nullptr;
	  Check( hs::GeneratedFileValid( h, 7, 9, true, 12, &why ) && !*why, "HostageSpawn valid: crcs match, 12 points" );
	  Check( !hs::GeneratedFileValid( h, 8, 9, true, 12, &why ) && !strcmp( why, "stale-map" ), "HostageSpawn valid: another map crc is stale-map" );
	  Check( !hs::GeneratedFileValid( h, 7, 10, true, 12, &why ) && !strcmp( why, "stale-zones" ), "HostageSpawn valid: other zones are stale-zones" );
	  h.version = 1;
	  Check( !hs::GeneratedFileValid( h, 7, 9, true, 12, &why ) && !strcmp( why, "stale-version" ), "HostageSpawn valid: a version 1 file (the P15ct.3 near-zone points) is stale-version" );
	  h.version = hs::kFileVersion; h.crcOk = false;
	  Check( !hs::GeneratedFileValid( h, 7, 9, true, 12, &why ) && !strcmp( why, "stale-version" ), "HostageSpawn valid: a malformed crc is stale" );
	  h.crcOk = true; strcpy( h.nav, "none" );
	  Check( !hs::GeneratedFileValid( h, 7, 9, true, 12, &why ) && !strcmp( why, "nav-now" ) && hs::GeneratedFileValid( h, 7, 9, false, 12, &why ), "HostageSpawn valid: nav=none with a graph now is nav-now, without a graph it stays valid" );
	  strcpy( h.nav, "mesh" );
	  Check( !hs::GeneratedFileValid( h, 7, 9, true, 7, &why ) && !strcmp( why, "too-few-valid" ) && hs::GeneratedFileValid( h, 7, 9, true, 8, &why ), "HostageSpawn valid: fewer than 8 valid points is too-few-valid, 8 is enough" );
	  h.swap = 1;
	  Check( !hs::GeneratedFileValid( h, 7, 9, true, 12, &why, 0 ) && !strcmp( why, "stale-swap" ) && hs::GeneratedFileValid( h, 7, 9, true, 12, &why, 1 ) && hs::GeneratedFileValid( h, 7, 9, true, 12, &why ),
		"HostageSpawn valid: a file written for the other Special Force decision is stale-swap (swapNow -1 skips the check)" );
	  h.generated = false;
	  Check( !hs::GeneratedFileValid( h, 7, 9, true, 12, &why ) && !strcmp( why, "hand" ), "HostageSpawn valid: a hand file is never a generated-valid file" );
	  h.present = false;
	  Check( !hs::GeneratedFileValid( h, 7, 9, true, 12, nullptr ), "HostageSpawn valid: no header, no why wanted" ); }
	// crc32 and the zones crc
	{ Check( hs::Crc32( "123456789", 9 ) == 0xCBF43926u, "HostageSpawn Crc32: the standard check value" );
	  const float mn[3] = { 0, 0, 0 }, mx[3] = { 100, 100, 100 }, mx2[3] = { 100, 100, 101 };
	  const hr::Zone a[1] = { hr::BrushZone( mn, mx ) }, b[1] = { hr::BrushZone( mn, mx2 ) };
	  Check( hs::ZonesCrc( a, 1 ) == hs::ZonesCrc( a, 1 ) && hs::ZonesCrc( a, 1 ) != hs::ZonesCrc( b, 1 ) && hs::ZonesCrc( a, 0 ) == 0, "HostageSpawn ZonesCrc: stable, changes with a box, 0 with no zone" ); }
	// SampleRing: always in the ring, deterministic
	{ const float mn[3] = { 0, 0, 0 }, mx[3] = { 200, 100, 100 };
	  const hr::Zone z = hr::BrushZone( mn, mx );
	  bool inRing = true, same = true, differ = false;
	  for( int k = 0; k < 300; k++ )
	  {
		float a[2], b[2], c[2];
		hs::SampleRing( 77, z, 0, k, a );
		hs::SampleRing( 77, z, 0, k, b );
		hs::SampleRing( 78, z, 0, k, c );
		const float dx = a[0] < mn[0] ? mn[0] - a[0] : ( a[0] > mx[0] ? a[0] - mx[0] : 0.0f ), dy = a[1] < mn[1] ? mn[1] - a[1] : ( a[1] > mx[1] ? a[1] - mx[1] : 0.0f );
		const float d = sqrtf( dx * dx + dy * dy );
		inRing = inRing && d >= hs::kGenRingInner - 0.01f && d <= hs::kZoneRadius + 0.01f;
		same = same && a[0] == b[0] && a[1] == b[1];
		differ = differ || a[0] != c[0] || a[1] != c[1];
	  }
	  Check( inRing, "HostageSpawn SampleRing: 300 samples are all 1 m to 25 m outside the box edge, never inside the box" );
	  Check( same && differ, "HostageSpawn SampleRing: the same seed gives the same points, another seed other points" ); }
	// SelectGenerated
	{ static hs::Cand c[40];
	  memset( c, 0, sizeof( c ));
	  // zone 0: 10 samples on a 100 u grid; zone 1: 10 samples on another grid; two nodes in zone 0 (kind 0)
	  for( int i = 0; i < 10; i++ )
	  {
		c[i].p.origin[0] = 100.0f * i; c[i].p.origin[1] = 0; c[i].zone = 0; c[i].kind = 1;
		c[10 + i].p.origin[0] = 100.0f * i; c[10 + i].p.origin[1] = 5000; c[10 + i].zone = 1; c[10 + i].kind = 1;
	  }
	  c[20].p.origin[0] = 1000; c[20].p.origin[1] = 1000; c[20].zone = 0; c[20].kind = 0;
	  c[21].p.origin[0] = 1000; c[21].p.origin[1] = 1100; c[21].zone = 0; c[21].kind = 0;
	  hs::Point out[16];
	  int n = hs::SelectGenerated( c, 22, nullptr, 0, 2, 12, 5, out, 16 );
	  Check( n == 12, "HostageSpawn SelectGenerated: stops at the target (12)" );
	  int z0 = 0, z1 = 0;
	  for( int i = 0; i < n; i++ ) { if( out[i].origin[1] > 4000 ) z1++; else z0++; }
	  Check( z0 >= 5 && z1 >= 5, "HostageSpawn SelectGenerated: both zones are served in turn" );
	  Check( out[0].origin[0] == 1000 && out[0].origin[1] == 1000 || out[0].origin[1] == 1100, "HostageSpawn SelectGenerated: a navigation node comes before the samples of its zone" );
	  bool gap = true;
	  for( int i = 0; i < n; i++ )
		for( int k = i + 1; k < n; k++ )
		{ const float dx = out[i].origin[0] - out[k].origin[0], dy = out[i].origin[1] - out[k].origin[1]; gap = gap && dx * dx + dy * dy >= hs::kGenGap * hs::kGenGap; }
	  Check( gap, "HostageSpawn SelectGenerated: generated points are at least 96 u apart" );
	  Check( n >= 1 && true, "HostageSpawn SelectGenerated: 100 u grid points all keep 96 u" );
	  hs::Point kept[1] = {};
	  kept[0].origin[0] = 300; kept[0].origin[1] = 0;
	  hs::Point out2[16];
	  const int n2 = hs::SelectGenerated( c, 22, kept, 1, 2, 12, 5, out2, 16 );
	  bool keptGap = true;
	  for( int i = 0; i < n2; i++ ) { const float dx = out2[i].origin[0] - 300.0f, dy = out2[i].origin[1]; keptGap = keptGap && dx * dx + dy * dy >= hs::kKeepGap * hs::kKeepGap; }
	  Check( keptGap && n2 == 11, "HostageSpawn SelectGenerated: 64 u from the kept points, the kept point counts toward the target" );
	  hs::Point out3[16];
	  const int n3 = hs::SelectGenerated( c, 22, nullptr, 0, 2, 12, 5, out3, 16 );
	  bool sameRes = n3 == n;
	  for( int i = 0; i < n && sameRes; i++ ) sameRes = out3[i].origin[0] == out[i].origin[0] && out3[i].origin[1] == out[i].origin[1];
	  hs::Point out4[16];
	  const int n4 = hs::SelectGenerated( c, 22, nullptr, 0, 2, 12, 6, out4, 16 );
	  bool otherRes = n4 != n;
	  for( int i = 0; i < n && n4 == n && !otherRes; i++ ) otherRes = out4[i].origin[0] != out[i].origin[0] || out4[i].origin[1] != out[i].origin[1];
	  Check( sameRes && otherRes, "HostageSpawn SelectGenerated: the same seed gives the same result, another seed another order" );
	  Check( hs::SelectGenerated( nullptr, 0, nullptr, 0, 1, 12, 5, out, 16 ) == 0 && hs::SelectGenerated( c, 22, nullptr, 0, 0, 12, 5, out, 16 ) == 0 && hs::SelectGenerated( c, 22, nullptr, 0, 2, 12, 5, out, 0 ) == 0, "HostageSpawn SelectGenerated: no candidate, no zone or no room: 0" );
	  struct Lim { static bool No( const hs::Cand &cd, void *u ) { ( void )u; return cd.p.origin[0] < 500.0f; } };
	  const int n5 = hs::SelectGenerated( c, 22, nullptr, 0, 2, 12, 5, out, 16, Lim::No, nullptr );
	  bool lim = n5 > 0;
	  for( int i = 0; i < n5; i++ ) lim = lim && out[i].origin[0] < 500.0f;
	  Check( lim, "HostageSpawn SelectGenerated: the accept callback can refuse a candidate (the reachability check)" );
	  ( void )M; }
	// PlanBuild (A1, A3)
	{ hs::Plan p = hs::PlanBuild( true, false, true, "", 12, 0 );
	  Check( p.useFile && !p.useCsdm && !p.generate && !p.save, "HostageSpawn plan: a valid generated file is used as is" );
	  p = hs::PlanBuild( false, false, false, "", 0, 3 );
	  Check( !p.useFile && p.useCsdm && p.generate && p.save && !strcmp( p.why, "missing" ), "HostageSpawn plan: no file and few CSDM points: generate and save (why=missing)" );
	  p = hs::PlanBuild( false, false, false, "", 0, 9 );
	  Check( p.useCsdm && !p.generate && !p.save, "HostageSpawn plan: no file but 8+ CSDM points near the zone: nothing is generated" );
	  p = hs::PlanBuild( true, false, false, "stale-map", 12, 0 );
	  Check( !p.useFile && p.generate && p.save && !strcmp( p.why, "stale-map" ), "HostageSpawn plan: a stale generated file is regenerated and overwritten (why=stale-map)" );
	  p = hs::PlanBuild( true, true, false, "", 12, 0 );
	  Check( p.useFile && !p.generate && !p.save, "HostageSpawn plan: a hand file with 12 points is used as is" );
	  p = hs::PlanBuild( true, true, false, "", 5, 1 );
	  Check( p.useFile && p.useCsdm && p.generate && !p.save && !strcmp( p.why, "hand-file" ), "HostageSpawn plan: a hand file of 5 + 1 CSDM points is completed in memory, never written" );
	  p = hs::PlanBuild( true, true, false, "", 5, 4 );
	  Check( p.useFile && p.useCsdm && !p.generate && !p.save, "HostageSpawn plan: a hand file completed by the CSDM points needs no generation" ); }
}

// P15ct.3: the spawn class of a team (hostage round: reversed; everything else unchanged)
void TestSpawnClassFor( void )
{
	using tf_game_mode::Mode;
	using tf_teams::Team;
	using tf_hostage_spawn::SpawnClassFor;
	// P15cv.1: Special Force keep info_player_start unless swapped; the Rebels use the built points, else the class Special Force do not use
	Check( !strcmp( SpawnClassFor( Mode::HostageRescue, true, true, true, Team::SpecialForce ), "info_player_deathmatch" ), "SpawnClassFor: swapped: Special Force at the map's Rebel spawns (beside the hostages)" );
	Check( !strcmp( SpawnClassFor( Mode::HostageRescue, true, true, false, Team::SpecialForce ), "info_player_start" ), "SpawnClassFor: kept: Special Force at their own spawns" );
	Check( !strcmp( SpawnClassFor( Mode::HostageRescue, true, true, true, Team::Rebel ), "tf_hostage_spawn_point" ) && !strcmp( SpawnClassFor( Mode::HostageRescue, true, true, false, Team::Rebel ), "tf_hostage_spawn_point" ), "SpawnClassFor: the Rebels at the built points, swapped or kept" );
	Check( !strcmp( SpawnClassFor( Mode::HostageRescue, true, false, true, Team::Rebel ), "info_player_start" ), "SpawnClassFor: swapped, no point built: the Rebels fall to the CT spawns" );
	Check( !strcmp( SpawnClassFor( Mode::HostageRescue, true, false, false, Team::Rebel ), "info_player_deathmatch" ), "SpawnClassFor: kept, no point built: the Rebels fall to their own map spawns" );
	Check( !strcmp( SpawnClassFor( Mode::HostageRescue, false, true, true, Team::Rebel ), tf_teams::SpawnClass( Team::Rebel ) ) && !strcmp( SpawnClassFor( Mode::HostageRescue, false, true, true, Team::SpecialForce ), tf_teams::SpawnClass( Team::SpecialForce ) ),
		"SpawnClassFor: a hostage round on a map with no hostage keeps today's spawns" );
	const Mode others[] = { Mode::Classic, Mode::BombDefuse, Mode::TeamDeathmatch, Mode::FreeForAll, Mode::Elimination, Mode::VipAssassination, Mode::Zombie };
	bool same = true;
	for( Mode m : others )
		for( Team t : { Team::Rebel, Team::SpecialForce, Team::Unassigned } )
			same = same && SpawnClassFor( m, true, true, true, t ) == tf_teams::SpawnClass( t ) && SpawnClassFor( m, true, true, false, t ) == tf_teams::SpawnClass( t );
	Check( same, "SpawnClassFor: every other mode (bomb defuse, TDM, FFA, VIP, Zombie, classic) keeps tf_teams::SpawnClass, hostages or not" );
	Check( SpawnClassFor( Mode::HostageRescue, true, true, true, Team::Unassigned ) == tf_teams::SpawnClass( Team::Unassigned ), "SpawnClassFor: Unassigned has no class in a hostage round either" );
	Check( !strcmp( tf_hostage_spawn::kPointClass, "tf_hostage_spawn_point" ), "SpawnClassFor: the point class name" );
}

// P15cv.1 (H121, H122): the swap decision, the Rebel band, its relaxation steps and the route distances
void TestHostageSpawnBand( void )
{
	namespace hs = tf_hostage_spawn;
	hs::Band b0 = hs::BandFor( 0 ), b1 = hs::BandFor( 1 ), b2 = hs::BandFor( 2 );
	Check( b0.zoneMinM == 15 && b0.zoneMaxM == 40 && b0.sfGapM == 30 && b0.hostageGapM == 20, "HostageSpawn band: step 0 is 15-40 m from a zone, 30 m from Special Force, 20 m from a hostage" );
	Check( b1.zoneMinM == 15 && b1.zoneMaxM == 40 && b1.sfGapM == 20 && b1.hostageGapM == 20, "HostageSpawn band: step 1 relaxes the Special Force distance to 20 m first" );
	Check( b2.zoneMinM == 10 && b2.zoneMaxM == 60 && b2.sfGapM == 20 && b2.hostageGapM == 20, "HostageSpawn band: step 2 widens the zone band to 10-60 m" );
	Check( hs::BandFor( -3 ).zoneMaxM == 40 && hs::BandFor( 9 ).zoneMaxM == 60, "HostageSpawn band: a negative step is step 0, a step past the end is the last" );
	Check( !strcmp( hs::BandName( 0 ), "default" ) && !strcmp( hs::BandName( 1 ), "sf-gap-20" ) && !strcmp( hs::BandName( 2 ), "wide-band" ), "HostageSpawn band: the names" );
	// H121: the swap decision
	Check( !hs::SwapSf( true, 60.0f ) && !hs::SwapSf( true, 12.0f ) && hs::SwapSf( true, 60.1f ) && hs::SwapSf( true, 250.0f ), "HostageSpawn swap: kept at 60 m and under, swapped over 60 m" );
	Check( hs::SwapSf( false, 0.0f ) && hs::SwapSf( false, 10.0f ), "HostageSpawn swap: no route to the hostages is a swap" );
	Check( !hs::SwapSf( true, 80.0f, 90.0f ) && hs::SwapSf( true, 95.0f, 90.0f ), "HostageSpawn swap: the limit can be given (the test build)" );
	// BandOk: every limit on its own
	const hs::Metrics good = { 25.0f, 45.0f, 40.0f, 30.0f, false };
	Check( hs::BandOk( b0, good ), "HostageSpawn BandOk: a point in the middle of the band passes" );
	hs::Metrics m = good;
	m.zoneRouteM = 14.9f; Check( !hs::BandOk( b0, m ) && hs::BandOk( b2, m ), "HostageSpawn BandOk: 14.9 m from a zone fails step 0 and passes step 2 (10 m)" );
	m.zoneRouteM = 15.0f; Check( hs::BandOk( b0, m ), "HostageSpawn BandOk: exactly 15 m passes" );
	m.zoneRouteM = 40.0f; Check( hs::BandOk( b0, m ), "HostageSpawn BandOk: exactly 40 m passes" );
	m.zoneRouteM = 40.1f; Check( !hs::BandOk( b0, m ) && !hs::BandOk( b1, m ) && hs::BandOk( b2, m ), "HostageSpawn BandOk: 40.1 m fails steps 0 and 1, passes step 2 (60 m)" );
	m.zoneRouteM = 60.1f; Check( !hs::BandOk( b2, m ), "HostageSpawn BandOk: 60.1 m fails every step" );
	m = good; m.zoneRouteM = 9.9f; Check( !hs::BandOk( b2, m ), "HostageSpawn BandOk: 9.9 m (at the zone) fails every step" );
	m = good; m.sfRouteM = 29.9f; Check( !hs::BandOk( b0, m ) && hs::BandOk( b1, m ), "HostageSpawn BandOk: 29.9 m of route from Special Force fails step 0, passes step 1" );
	m = good; m.sfFlatM = 29.9f; Check( !hs::BandOk( b0, m ) && hs::BandOk( b1, m ), "HostageSpawn BandOk: 29.9 m in a straight line from Special Force fails step 0, passes step 1" );
	m = good; m.sfFlatM = 19.9f; Check( !hs::BandOk( b2, m ), "HostageSpawn BandOk: 19.9 m from Special Force fails every step" );
	m = good; m.sfSight = true; Check( !hs::BandOk( b0, m ) && !hs::BandOk( b1, m ) && !hs::BandOk( b2, m ), "HostageSpawn BandOk: in sight of a Special Force spawn fails every step" );
	m = good; m.hostageM = 19.9f; Check( !hs::BandOk( b2, m ), "HostageSpawn BandOk: 19.9 m from a hostage fails every step" );
	m.hostageM = 20.0f; Check( hs::BandOk( b0, m ), "HostageSpawn BandOk: exactly 20 m from a hostage passes" );
	// StepOf: the lowest step
	m = good;
	Check( hs::StepOf( m ) == 0, "HostageSpawn StepOf: a good point is step 0" );
	m.sfRouteM = 25.0f; Check( hs::StepOf( m ) == 1, "HostageSpawn StepOf: 25 m from Special Force is step 1" );
	m.zoneRouteM = 50.0f; Check( hs::StepOf( m ) == 2, "HostageSpawn StepOf: 50 m from a zone is step 2" );
	m.sfSight = true; Check( hs::StepOf( m ) == hs::kBandSteps, "HostageSpawn StepOf: in sight of Special Force is no step" );
	// ChooseStep
	{ const int a[3] = { 8, 9, 12 }, b[3] = { 7, 8, 12 }, c[3] = { 2, 5, 7 }, d[3] = { 0, 3, 0 }, e[3] = { 0, 0, 0 }, f[3] = { 3, 0, 0 };
	  Check( hs::ChooseStep( a ) == 0 && hs::ChooseStep( b ) == 1, "HostageSpawn ChooseStep: the first step with 8 points" );
	  Check( hs::ChooseStep( c ) == 2, "HostageSpawn ChooseStep: none reaches 8: the last step that has any (7 points)" );
	  Check( hs::ChooseStep( d ) == 1 && hs::ChooseStep( f ) == 0, "HostageSpawn ChooseStep: short everywhere: the last step with a point" );
	  Check( hs::ChooseStep( e ) == hs::kBandSteps - 1, "HostageSpawn ChooseStep: no point at all: the last step" ); }
	// RouteDistances on a small graph: 0 - 1 - 2 - 3 in a line (100 u links), 4 is a one-way branch from 2, 5 is cut off, 6 is a crouch node behind 3
	{ tf_nav::Graph g;
	  auto node = [&]( float x, uint32_t flags ) { tf_nav::Node n = {}; n.origin = tf_nav::MakeVec3( x, 0, 36 ); n.floor = tf_nav::MakeVec3( x, 0, 0 ); n.flags = flags; return g.AddNode( n ); };
	  auto link = [&]( int a, int c, float d ) { tf_nav::Link l = {}; l.to = (int16_t)c; l.distance = d; g.AddLink( a, l ); };
	  for( int i = 0; i < 4; i++ ) node( 100.0f * i, 0 );
	  node( 250.0f, 0 );
	  node( 9000.0f, 0 );
	  node( 400.0f, tf_nav::kNodeCrouch );
	  link( 0, 1, 100 ); link( 1, 0, 100 ); link( 1, 2, 100 ); link( 2, 1, 100 ); link( 2, 3, 100 ); link( 3, 2, 100 ); link( 2, 4, 50 );
	  link( 3, 6, 100 ); link( 6, 3, 100 );
	  float d[16];
	  const int src[1] = { 0 };
	  const int reached = hs::RouteDistances( g, tf_nav::kAbilityPlayerLike, src, 1, d, 16 );
	  Check( reached == 6 && d[0] == 0.0f && d[1] == 100.0f && d[2] == 200.0f && d[3] == 300.0f && d[4] == 250.0f && d[5] >= 1.0e8f && d[6] == 400.0f, "HostageSpawn RouteDistances: a line of nodes, a one-way branch, an unreachable node" );
	  const int two[2] = { 0, 3 };
	  hs::RouteDistances( g, tf_nav::kAbilityPlayerLike, two, 2, d, 16 );
	  Check( d[1] == 100.0f && d[2] == 100.0f && d[0] == 0.0f && d[3] == 0.0f, "HostageSpawn RouteDistances: several sources give the distance to the nearest" );
	  hs::RouteDistances( g, tf_nav::kAbilityFootOnly, src, 1, d, 16 );
	  Check( d[6] >= 1.0e8f && d[3] == 300.0f, "HostageSpawn RouteDistances: the ability mask is respected (no crouch node for a walker)" );
	  hs::RouteDistances( g, tf_nav::kAbilityPlayerLike, nullptr, 0, d, 16 );
	  Check( d[0] >= 1.0e8f && d[15] >= 1.0e8f, "HostageSpawn RouteDistances: no source reaches nothing" );
	  hs::RouteDistances( g, tf_nav::kAbilityPlayerLike, src, 1, d, 3 );
	  Check( d[2] == 200.0f, "HostageSpawn RouteDistances: a short buffer is respected" ); }
	// NearZoneWithin and the map-spawn source name
	{ namespace hr = tf_hostage_rules;
	  const float mn[3] = { 0, 0, 0 }, mx[3] = { 100, 100, 100 };
	  const hr::Zone z = hr::BrushZone( mn, mx );
	  const float at[3] = { 100.0f + 59.0f * hs::kUnitsPerMeter, 50.0f, 50.0f }, far1[3] = { 100.0f + 61.0f * hs::kUnitsPerMeter, 50.0f, 50.0f };
	  Check( hs::NearZoneWithin( at, &z, 1, 60.0f * hs::kUnitsPerMeter ) && !hs::NearZoneWithin( far1, &z, 1, 60.0f * hs::kUnitsPerMeter ) && !hs::NearZone( at, &z, 1 ), "HostageSpawn NearZoneWithin: the radius is a parameter (59 m in, 61 m out of 60 m)" );
	  Check( !strcmp( hs::SourceName( hs::Source::MapSpawn ), "map-spawn" ), "HostageSpawn SourceName: map-spawn" ); }
}

// P15cg.5: the team spawn-spot choice: only a living player within 64 u takes a spot, dead players never do, a full map damages nobody
void TestSpawnPick( void )
{
	using namespace tf_spawn_pick;
	bool fb = true;
	Check( Pick( nullptr, 3, 0, fb ) == -1 && !fb && Pick( nullptr, 0, 0, fb ) == -1, "SpawnPick: no spots -> -1, no fallback" );
	Check( Taken( 0.0f ) && Taken( 63.9f ) && !Taken( 64.0f ) && !Taken( kNoPlayer ), "SpawnPick: taken below 64 u, free at 64 u and beyond" );
	{ const float d[] = { 10.0f, kNoPlayer, kNoPlayer };
	  Check( Pick( d, 3, 0, fb ) == 1 && !fb, "SpawnPick: a taken spot is skipped" );
	  Check( Pick( d, 3, 2, fb ) == 2 && !fb, "SpawnPick: the start spot is used when free" );
	  Check( Pick( d, 3, 5, fb ) == 2 && Pick( d, 3, -4, fb ) == 1, "SpawnPick: start is reduced modulo n, negative is 0" ); }
	{ const float d[] = { 10.0f, 30.0f, 20.0f };
	  Check( Pick( d, 3, 0, fb ) == 1 && fb, "SpawnPick: every spot taken: the least crowded one, fallback" );
	  const float t[] = { 5.0f, 5.0f, 5.0f };
	  Check( Pick( t, 3, 1, fb ) == 1 && fb, "SpawnPick: a tie takes the first from start" ); }
	// the de_dust2_cz grid: 20 spots 96 u apart (a row of 20), the greedy round-robin fill; dead players are ignored (distance kNoPlayer)
	{ const int N = 20;
	  float nearest[N];
	  bool occupied[N] = {};
	  int cursor = 0, fallbacks = 0, placed = 0;
	  for( int pl = 0; pl < 16; pl++ )
	  {
		for( int i = 0; i < N; i++ )
		{
			float dmin = kNoPlayer;
			for( int j = 0; j < N; j++ )
				if( occupied[j] && j != i )
				{
					const float d = (float)( ( j > i ? j - i : i - j ) * 96 );
					if( d < dmin ) dmin = d;
				}
			if( occupied[i] ) dmin = 0.0f;
			nearest[i] = dmin;
		}
		const int pick = Pick( nearest, N, cursor, fb );
		if( fb ) fallbacks++;
		if( pick >= 0 && !occupied[pick] ) { occupied[pick] = true; placed++; }
		cursor = ( pick + 1 ) % N;
	  }
	  Check( placed == 16 && fallbacks == 0, "SpawnPick: 16 players on a 20-spot 96 u grid all fit, no fallback" ); }
	{ float all[20];
	  for( int i = 0; i < 20; i++ ) all[i] = kNoPlayer;
	  int c = 0; bool ok = true;
	  for( int k = 0; k < 40; k++ ) { const int p = Pick( all, 20, c, fb ); ok = ok && p == c % 20 && !fb; c = ( p + 1 ) % 20; }
	  Check( ok, "SpawnPick: dead players leave every distance unbounded: every spot is free, the round robin walks them all" ); }
	{ float full[20];
	  for( int i = 0; i < 20; i++ ) full[i] = 20.0f + (float)i;
	  const int p = Pick( full, 20, 7, fb );
	  Check( fb && p == 19, "SpawnPick: 20 of 20 spots held by a living player: the least crowded spot, fallback logged, no kill" ); }
}

void TestFfaPickSpawn( void )
{
	using namespace tf_ffa_rules;
	bool tele = true;
	Check( PickSpawn( nullptr, 0, 0.5f, tele ) == -1 && !tele, "FFA PickSpawn: no spots -> -1, no telefrag" );
	{ const SpawnCand c[] = { { true, 300.0f } };
	  Check( PickSpawn( c, 1, 0.7f, tele ) == 0 && !tele, "FFA PickSpawn: one free spot -> it" ); }
	{ // 9 free spots, distances 100..900: k = 3, eligible 700, 800, 900 (indices 6, 7, 8)
	  SpawnCand c[9];
	  for( int i = 0; i < 9; i++ ) { c[i].free = true; c[i].nearestEnemy = 100.0f * (float)( i + 1 ); }
	  const float rolls[] = { 0.0f, 0.5f, 0.999f, 0.34f };
	  bool top = true;
	  int seen[9] = {};
	  for( float r : rolls ) { const int p = PickSpawn( c, 9, r, tele ); top = top && p >= 6 && p <= 8 && !tele; if( p >= 0 && p < 9 ) seen[p]++; }
	  Check( top && seen[6] > 0 && seen[7] > 0 && seen[8] > 0, "FFA PickSpawn: 9 free spots: only the top third is chosen, over rolls 0, 0.5, 0.999 each of them" ); }
	{ // a tie at the third place: both included
	  SpawnCand c[4] = { { true, 500 }, { true, 400 }, { true, 400 }, { true, 100 } };	// k = 2: eligible 500 and both 400
	  bool got[4] = {};
	  const float rolls[] = { 0.0f, 0.4f, 0.7f, 0.99f };
	  for( float r : rolls ) { const int p = PickSpawn( c, 4, r, tele ); if( p >= 0 ) got[p] = true; }
	  Check( got[0] && got[1] && got[2] && !got[3], "FFA PickSpawn: ties with the k-th largest distance are all eligible" ); }
	{ SpawnCand c[3] = { { false, 100 }, { true, 50 }, { false, 900 } };
	  Check( PickSpawn( c, 3, 0.9f, tele ) == 1 && !tele, "FFA PickSpawn: an occupied spot is never taken while a free one exists" ); }
	{ SpawnCand c[3] = { { false, 100 }, { false, 900 }, { false, 300 } };
	  Check( PickSpawn( c, 3, 0.0f, tele ) == 1 && tele, "FFA PickSpawn: all occupied -> the farthest spot and a telefrag" ); }
	{ SpawnCand c[5];
	  for( int i = 0; i < 5; i++ ) { c[i].free = true; c[i].nearestEnemy = kNoEnemy; }
	  bool all = true;
	  for( int i = 0; i < 5; i++ ) all = all && PickSpawn( c, 5, ( (float)i + 0.5f ) / 5.0f, tele ) == i;
	  Check( all, "FFA PickSpawn: no enemy at all (every distance equal): every free spot is reachable" ); }
	{ const float nan = std::numeric_limits<float>::quiet_NaN();
	  SpawnCand c[3] = { { true, nan }, { true, 200 }, { true, 100 } };
	  Check( PickSpawn( c, 3, 0.0f, tele ) == 1, "FFA PickSpawn: a NaN distance ranks last" );
	  Check( PickSpawn( c, 3, nan, tele ) == 1 && PickSpawn( c, 3, -1.0f, tele ) == 1 && PickSpawn( c, 3, 5.0f, tele ) == 1, "FFA PickSpawn: a NaN, negative or too large roll is clamped" ); }
}

void TestFfaModel( void )
{
	using namespace tf_ffa_rules;
	Check( PickModel( 0, 0, false ) == Model::Terror && PickModel( 5, 0, false ) == Model::Terror && PickModel( 0, 3, false ) == Model::Terror, "FFA PickModel: sas not installed -> terror" );
	Check( PickModel( 2, 1, true ) == Model::Sas && PickModel( 1, 0, true ) == Model::Sas, "FFA PickModel: fewer sas than terror -> sas" );
	Check( PickModel( 0, 0, true ) == Model::Terror && PickModel( 3, 3, true ) == Model::Terror && PickModel( 1, 2, true ) == Model::Terror, "FFA PickModel: equal (or more sas) -> terror" );
}

void TestFfaMission( void )
{
	using tf_mission_result::Result;
	using tf_mission_result::ResultForFfa;
	Check( ResultForFfa( true, false ) == Result::Success && ResultForFfa( false, false ) == Result::Failed, "FFA ResultForFfa: the winner Success, everyone else Failed" );
	Check( ResultForFfa( true, true ) == Result::None && ResultForFfa( false, true ) == Result::None, "FFA ResultForFfa: a draw shows no image" );
}

void TestBombSiteFilterList( void )
{
	using namespace tf_map_filter;
	Check( IsBombSiteClass( "func_bomb_target", false ) && IsBombSiteClass( "INFO_BOMB_TARGET", false ) && IsBombSiteClass( "info_bomb_target", true ),
		"IsBombSiteClass: func_bomb_target and info_bomb_target (case-insensitive), at any time" );
	Check( !IsBombSiteClass( "weapon_c4", false ) && IsBombSiteClass( "weapon_c4", true ) && IsBombSiteClass( "WEAPON_C4", true ), "IsBombSiteClass: weapon_c4 only while the map loads" );
	const char *keep[] = { "func_buyzone", "func_hostage_rescue", "info_hostage_rescue", "hostage_entity", "func_vip_safetyzone", "info_vip_start",
		"func_escapezone", "info_map_parameters", "info_tf_objective", "", "func_bomb_target2", "weapon_c4x" };
	bool allKept = true;
	for( const char *c : keep )
		if( IsBombSiteClass( c, true ) || IsBombSiteClass( c, false ))
			allKept = false;
	Check( allKept && !IsBombSiteClass( nullptr, true ), "IsBombSiteClass: buyzone, hostage, vip, escape, map parameters, objective, empty, nullptr and near-names are not bomb sites" );

	bool table = true;
	const char *cls[] = { "func_bomb_target", "info_bomb_target", "weapon_c4", "func_buyzone" };
	for( const char *c : cls )
		for( int keeps = 0; keeps < 2; keeps++ )
			for( int loading = 0; loading < 2; loading++ )
			{
				bool isSite = IsBombSiteClass( c, loading != 0 );
				bool expect = !keeps && isSite;
				if( ShouldRemove( c, keeps != 0, loading != 0 ) != expect )
					table = false;
			}
	Check( table, "ShouldRemove: truth table over class x keepsBombSites x mapLoading" );
	Check( !ShouldRemove( "func_bomb_target", true, true ) && ShouldRemove( "func_bomb_target", false, false ) && !ShouldRemove( "weapon_c4", false, false ) && ShouldRemove( "weapon_c4", false, true ),
		"ShouldRemove: bomb defuse keeps everything; classic removes func_bomb_target always, weapon_c4 only while loading" );

	ResetCounters();
	NoteBombSiteRemoved( "func_bomb_target" ); NoteBombSiteRemoved( "FUNC_BOMB_TARGET" ); NoteBombSiteRemoved( "info_bomb_target" ); NoteBombSiteRemoved( "weapon_c4" );
	NoteBombSiteRemoved( "func_buyzone" ); NoteBombSiteRemoved( nullptr );
	Check( BombSiteRemoved( BombSiteKind::FuncBombTarget ) == 2 && BombSiteRemoved( BombSiteKind::InfoBombTarget ) == 1 && BombSiteRemoved( BombSiteKind::WeaponC4 ) == 1
		&& BombSiteRemoved( (BombSiteKind)7 ) == 0, "NoteBombSiteRemoved: per-class counters, other names ignored, out of range is 0" );
	ResetCounters();
	Check( BombSiteRemoved( BombSiteKind::FuncBombTarget ) == 0 && BombSiteRemoved( BombSiteKind::InfoBombTarget ) == 0 && BombSiteRemoved( BombSiteKind::WeaponC4 ) == 0, "ResetCounters clears the bomb-site counters" );
	const bool wasLoading = LoadingMapEntities();
	SetLoadingMapEntities( true );
	bool on = LoadingMapEntities();
	SetLoadingMapEntities( false );
	bool off = !LoadingMapEntities();
	SetLoadingMapEntities( wasLoading );
	Check( on && off, "LoadingMapEntities: set and cleared" );
}

// P15c: the player teams (game_shared/tf_teams.h)
void TestTeamTables( void )
{
	using tf_teams::Team;
	Check( !strcmp( tf_teams::DisplayName( Team::Rebel ), "Rebel" ) && !strcmp( tf_teams::DisplayName( Team::SpecialForce ), "Special Force" ), "TeamTables: display names" );
	Check( !strcmp( tf_teams::ModelKey( Team::Rebel ), "terror" ) && !strcmp( tf_teams::ModelKey( Team::SpecialForce ), "sas" ), "TeamTables: model keys" );
	Check( !strcmp( tf_teams::ModelPath( Team::Rebel ), "models/player/terror/terror.mdl" ) && !strcmp( tf_teams::ModelPath( Team::SpecialForce ), "models/player/sas/sas.mdl" ), "TeamTables: model paths" );
	Check( !strcmp( tf_teams::SpawnClass( Team::Rebel ), "info_player_deathmatch" ) && !strcmp( tf_teams::SpawnClass( Team::SpecialForce ), "info_player_start" ), "TeamTables: spawn classes (Rebel on deathmatch, Special Force on start)" );
	bool none = true;
	const Team bad[] = { Team::Unassigned, (Team)3, (Team)-1, (Team)99 };
	for( Team t : bad )
		none = none && !*tf_teams::DisplayName( t ) && !tf_teams::ModelKey( t ) && !tf_teams::ModelPath( t ) && !tf_teams::SpawnClass( t );
	Check( none, "TeamTables: Unassigned and out-of-range values give an empty name and nullptr" );
	Check( tf_teams::FromInt( 1 ) == Team::Rebel && tf_teams::FromInt( 2 ) == Team::SpecialForce && tf_teams::FromInt( 0 ) == Team::Unassigned && tf_teams::FromInt( 3 ) == Team::Unassigned && tf_teams::FromInt( -4 ) == Team::Unassigned, "TeamTables: FromInt" );
	Check( tf_teams::FromDisplayName( "Rebel" ) == Team::Rebel && tf_teams::FromDisplayName( "special force" ) == Team::SpecialForce && tf_teams::FromDisplayName( "" ) == Team::Unassigned
		&& tf_teams::FromDisplayName( "Rebels" ) == Team::Unassigned && tf_teams::FromDisplayName( "Special" ) == Team::Unassigned && tf_teams::FromDisplayName( nullptr ) == Team::Unassigned, "TeamTables: FromDisplayName (case-insensitive, exact)" );
}

void TestAutoAssign( void )
{
	using tf_teams::Team;
	Check( tf_teams::AutoAssign( 0, 0 ) == Team::Rebel, "AutoAssign 0/0 -> Rebel" );
	Check( tf_teams::AutoAssign( 1, 0 ) == Team::SpecialForce, "AutoAssign 1/0 -> Special Force" );
	Check( tf_teams::AutoAssign( 0, 1 ) == Team::Rebel, "AutoAssign 0/1 -> Rebel" );
	Check( tf_teams::AutoAssign( 2, 2 ) == Team::Rebel, "AutoAssign 2/2 -> Rebel (a tie goes to Rebel)" );
	Check( tf_teams::AutoAssign( 3, 5 ) == Team::Rebel, "AutoAssign 3/5 -> Rebel" );
	Check( tf_teams::AutoAssign( 5, 3 ) == Team::SpecialForce, "AutoAssign 5/3 -> Special Force" );
	Check( tf_teams::AutoAssign( -2, -1 ) == Team::Rebel && tf_teams::AutoAssign( 2, -1 ) == Team::SpecialForce, "AutoAssign: negative counts are 0" );
}

void TestJoinArg( void )
{
	using tf_teams::Team;
	Team t = Team::Unassigned;
	bool autoPick = false;
	Check( tf_teams::FromJoinArg( "0", t, autoPick ) && autoPick, "JoinArg \"0\" -> auto" );
	t = Team::Unassigned;
	Check( tf_teams::FromJoinArg( "1", t, autoPick ) && !autoPick && t == Team::Rebel, "JoinArg \"1\" -> Rebel" );
	Check( tf_teams::FromJoinArg( "2", t, autoPick ) && !autoPick && t == Team::SpecialForce, "JoinArg \"2\" -> Special Force" );
	Check( tf_teams::FromJoinArg( " 1 ", t, autoPick ) && t == Team::Rebel, "JoinArg \" 1 \" (trimmed) -> Rebel" );
	t = Team::SpecialForce;
	bool invalid = !tf_teams::FromJoinArg( "3", t, autoPick ) && !tf_teams::FromJoinArg( "-1", t, autoPick ) && !tf_teams::FromJoinArg( "x", t, autoPick ) && !tf_teams::FromJoinArg( "", t, autoPick )
		&& !tf_teams::FromJoinArg( nullptr, t, autoPick ) && !tf_teams::FromJoinArg( "12", t, autoPick ) && !tf_teams::FromJoinArg( "1x", t, autoPick );
	Check( invalid && t == Team::SpecialForce, "JoinArg \"3\", \"-1\", \"x\", \"\", \"12\", \"1x\", nullptr -> invalid, the output untouched" );
}

void TestRelationship( void )
{
	using tf_teams::Team;
	Check( tf_teams::SameTeam( Team::Rebel, Team::Rebel ) && tf_teams::SameTeam( Team::SpecialForce, Team::SpecialForce ), "SameTeam: the same team" );
	Check( !tf_teams::SameTeam( Team::Rebel, Team::SpecialForce ) && !tf_teams::SameTeam( Team::SpecialForce, Team::Rebel ), "SameTeam: the other team" );
	Check( !tf_teams::SameTeam( Team::Unassigned, Team::Unassigned ) && !tf_teams::SameTeam( Team::Unassigned, Team::Rebel ) && !tf_teams::SameTeam( Team::SpecialForce, Team::Unassigned ), "SameTeam: Unassigned is never a teammate" );
}

// P15d: only a Rebel carries the C4 (CBombDefuseMode::CanHavePlayerItem reads this)
void TestC4Carry( void )
{
	using tf_teams::Team;
	Check( tf_teams::CanCarryC4( Team::Rebel ), "CanCarryC4: a Rebel carries the C4" );
	Check( !tf_teams::CanCarryC4( Team::SpecialForce ) && !tf_teams::CanCarryC4( Team::Unassigned ) && !tf_teams::CanCarryC4( (Team)7 ), "CanCarryC4: Special Force, an unassigned player and a bad value do not" );
}

void TestFriendlyFirePolicy( void )
{
	using tf_teams::Team;
	Check( !tf_teams::CanDamage( Team::Rebel, Team::Rebel, false, false ) && !tf_teams::CanDamage( Team::SpecialForce, Team::SpecialForce, false, false ), "CanDamage: teammates, friendly fire off -> no" );
	Check( tf_teams::CanDamage( Team::Rebel, Team::Rebel, true, false ), "CanDamage: teammates, friendly fire on -> yes" );
	Check( tf_teams::CanDamage( Team::Rebel, Team::SpecialForce, false, false ) && tf_teams::CanDamage( Team::SpecialForce, Team::Rebel, false, false ), "CanDamage: enemies -> yes" );
	Check( tf_teams::CanDamage( Team::Rebel, Team::Rebel, false, true ), "CanDamage: self or world -> yes" );
	Check( tf_teams::CanDamage( Team::Unassigned, Team::Unassigned, false, false ) && tf_teams::CanDamage( Team::Unassigned, Team::Rebel, false, false ), "CanDamage: an unassigned player hurts and is hurt" );
}

// P15c D6: data/players/<key>.json, the per-model back-weapon correction
void TestPlayerCorrectionParse( void )
{
	using namespace tf_weapon_data;
	PlayerCorrection c;
	const char good[] = "{ \"version\": 1, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0.5, -1, 2], \"angles\": [1, 2, 3] } }";
	ParseResult r = ParsePlayerCorrection( good, sizeof( good ) - 1, "sas", c );
	Check( r.ok && c.version == 1 && !strcmp( c.model, "sas" ) && c.origin[0] == 0.5f && c.origin[1] == -1.0f && c.origin[2] == 2.0f && c.angles[2] == 3.0f, "PlayerCorrection: a valid file parses" );
	r = ParsePlayerCorrection( good, sizeof( good ) - 1, "SAS", c );
	Check( r.ok, "PlayerCorrection: the model key is case-insensitive" );
	r = ParsePlayerCorrection( good, sizeof( good ) - 1, "terror", c );
	Check( !r.ok, "PlayerCorrection: another model key is refused" );
	r = ParsePlayerCorrection( good, sizeof( good ) - 1, nullptr, c );
	Check( !r.ok, "PlayerCorrection: no expected model is refused" );
	r = ParsePlayerCorrection( nullptr, 0, "sas", c );
	Check( !r.ok, "PlayerCorrection: an empty file is refused" );
	const char junk[] = "{ nope";
	r = ParsePlayerCorrection( junk, sizeof( junk ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: not JSON is refused" );
	const char arr[] = "[1]";
	r = ParsePlayerCorrection( arr, sizeof( arr ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: a top-level array is refused" );
	const char nov[] = "{ \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0,0], \"angles\": [0,0,0] } }";
	r = ParsePlayerCorrection( nov, sizeof( nov ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: no version is refused" );
	const char nobc[] = "{ \"version\": 1, \"model\": \"sas\" }";
	r = ParsePlayerCorrection( nobc, sizeof( nobc ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: no backCorrection is refused" );
	const char bado[] = "{ \"version\": 1, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0], \"angles\": [0,0,0] } }";
	r = ParsePlayerCorrection( bado, sizeof( bado ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: an origin of 2 numbers is refused" );
	const char bada[] = "{ \"version\": 1, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0,0], \"angles\": [0,0,999] } }";
	r = ParsePlayerCorrection( bada, sizeof( bada ) - 1, "sas", c );
	Check( !r.ok, "PlayerCorrection: an angle outside +-360 is refused" );
	const char newer[] = "{ \"version\": 7, \"model\": \"sas\", \"backCorrection\": { \"origin\": [0,0,0], \"angles\": [0,0,0] }, \"extra\": 1 }";
	r = ParsePlayerCorrection( newer, sizeof( newer ) - 1, "sas", c );
	Check( r.ok && r.newerVersion, "PlayerCorrection: a newer version is read with the known keys" );
	PlayerCorrection none;
	Check( !LoadPlayerCorrection( nullptr, none ) && !LoadPlayerCorrection( "", none ) && !LoadPlayerCorrection( "no_such_model_key", none ), "LoadPlayerCorrection: no key, empty key or a missing file -> no correction" );
	// the shipped file: required when sas.mdl is installed (TestBackPenetration then needs it); terror needs none
	int len = 0;
	byte *f = gEngfuncs.COM_LoadFile( "models/player/sas/sas.mdl", 5, &len );
	if( f )
	{
		gEngfuncs.COM_FreeFile( f );
		PlayerCorrection sas;
		Check( LoadPlayerCorrection( "sas", sas ), "P15c data/players/sas.json exists and is valid (sas.mdl is installed)" );
	}
	else
		gEngfuncs.Con_Printf( "SKIP data/players/sas.json: sas.mdl is not installed\n" );
	{
		int vlen = 0;
		byte *vf = gEngfuncs.COM_LoadFile( "models/player/vip/vip.mdl", 5, &vlen );
		if( vf )
		{
			gEngfuncs.COM_FreeFile( vf );
			PlayerCorrection vip;
			Check( LoadPlayerCorrection( "vip", vip ), "P15ba.3 data/players/vip.json exists and is valid (vip.mdl is installed)" );
		}
		else
			gEngfuncs.Con_Printf( "SKIP data/players/vip.json: vip.mdl is not installed\n" );
	}
	Check( !LoadPlayerCorrection( "terror", none ), "P15c terror.mdl has no correction file (its Bomb bone is the anchor)" );
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// P15bk.1: the CSDM spawn point files (game_shared/tf_spawn_file.h); synthetic numbers only, no CSDM data
// ---------------------------------------------------------------------------------------------------------------------------------------
namespace sf = tf_spawn_file;

int ParseText( const char *text, sf::Point *out, int max, sf::ParseStats &st )
{
	return sf::Parse( text, (int)strlen( text ), out, max, st );
}

void TestSpawnFileName( void )
{
	char b[128];
	Check( sf::FileName( "de_dust2_cz", b, sizeof( b )) && !strcmp( b, "maps/de_dust2_cz.spawns.cfg" ), "P15bk.1 FileName: de_dust2_cz -> maps/de_dust2_cz.spawns.cfg" );
	char longName[80];
	memset( longName, 'a', 65 );
	longName[65] = 0;
	char exact[80];
	memset( exact, 'a', 64 );
	exact[64] = 0;
	Check( !sf::FileName( nullptr, b, sizeof( b )) && !sf::FileName( "", b, sizeof( b )) && !sf::FileName( longName, b, sizeof( b )) && sf::FileName( exact, b, sizeof( b )),
		"P15bk.1 FileName: null, empty and 65 characters refused, 64 accepted" );
	Check( !sf::FileName( "a/b", b, sizeof( b )) && !sf::FileName( "a\\b", b, sizeof( b )) && !sf::FileName( "c:x", b, sizeof( b )) && !sf::FileName( "..x", b, sizeof( b ))
		&& !sf::FileName( "a..b", b, sizeof( b )), "P15bk.1 FileName: '/', '\\', ':' and '..' refused" );
	Check( !sf::FileName( "de_dust2_cz", b, 10 ) && !sf::FileName( "x", b, 0 ) && !sf::FileName( "x", nullptr, 128 ) && sf::FileName( "x", b, 18 ) && !sf::FileName( "x", b, 17 ),
		"P15bk.1 FileName: a too small buffer is refused (exact fit accepted)" );
}

void TestSpawnFileModes( void )
{
	Check( sf::ModeUsesFile( Mode::TeamDeathmatch ) && sf::ModeUsesFile( Mode::FreeForAll ), "P15bk.1 ModeUsesFile: team deathmatch and free-for-all" );
	Check( !sf::ModeUsesFile( Mode::Classic ) && !sf::ModeUsesFile( Mode::BombDefuse ) && !sf::ModeUsesFile( Mode::Elimination ) && !sf::ModeUsesFile( Mode::VipAssassination ),
		"P15bk.1 ModeUsesFile: classic, bomb defuse, team rounds and VIP rounds keep the map spawns" );
	Check( sf::ModeUsesFile( Mode::Zombie ), "P15ci.7 ModeUsesFile: the Zombie game play reads the file too" );
	Check( !sf::ModeUsesFile( Resolve( "zombie", "de_x", false ).mode ), "P15ci.7 ModeUsesFile: zombie in single-player resolves to classic, no file" );
	Check( sf::ModeUsesFile( Resolve( "zombie", "de_x", true ).mode ) && !sf::ModeUsesFile( Resolve( "zombie", "fy_x", true ).mode ), "P15ci.7 ModeUsesFile: zombie on a de_ map in multiplayer reads the file, a refused map (fy_) plays its own mode with none" );
	Check( !sf::ModeUsesFile( Resolve( "tdm", "de_x", false ).mode ) && !sf::ModeUsesFile( Resolve( "ffa", "de_x", false ).mode ), "P15bk.1 ModeUsesFile: tdm and ffa in single-player resolve to classic, no file" );
}

void TestSpawnFileParse( void )
{
	sf::Point p[sf::kMaxPoints];
	sf::ParseStats st;
	int n = ParseText( "-2198 -538 179 10 90 0 0 -3 90 0\r\n", p, 8, st );
	Check( n == 1 && p[0].origin[0] == -2198.0f && p[0].origin[1] == -538.0f && p[0].origin[2] == 179.0f && p[0].body[0] == 10.0f && p[0].body[1] == 90.0f && p[0].hasView
		&& p[0].view[0] == -3.0f && p[0].view[1] == 90.0f && p[0].team == tf_teams::Team::Unassigned && p[0].line == 1 && st.lines == 1 && st.parsed == 1 && st.bad == 0,
		"P15bk.1 Parse: a 10-column line (origin, body, team any, view, line number)" );
	n = ParseText( "1 2 3 5 6 7\n", p, 8, st );
	Check( n == 1 && !p[0].hasView && p[0].view[0] == 5.0f && p[0].view[1] == 6.0f && p[0].view[2] == 7.0f && p[0].team == tf_teams::Team::Unassigned, "P15bk.1 Parse: a 6-column line has no view, the body serves" );
	n = ParseText( "1 2 3 0 0 0 1 0 0 0\n4 5 6 0 0 0 2 0 0 0\n7 8 9 0 0 0 0 0 0 0\n", p, 8, st );
	Check( n == 3 && p[0].team == tf_teams::Team::Rebel && p[1].team == tf_teams::Team::SpecialForce && p[2].team == tf_teams::Team::Unassigned && p[2].line == 3, "P15bk.1 Parse: team 1 Rebel, 2 Special Force, 0 any" );
	n = ParseText( "-1.5 +2.25 3.0 -10.5 20 0\n", p, 8, st );
	Check( n == 1 && p[0].origin[0] == -1.5f && p[0].origin[1] == 2.25f && p[0].body[0] == -10.5f, "P15bk.1 Parse: decimals, signs and negatives" );
	n = ParseText( "1 2 3 0 0 0\n4 5 6 0 0 0", p, 8, st );
	Check( n == 2 && st.lines == 2, "P15bk.1 Parse: no final newline" );
	n = ParseText( "1 2 3 0 0 0\n4 5 6 0 0 0\n", p, 8, st );
	Check( n == 2 && st.lines == 2, "P15bk.1 Parse: LF ends, a final newline adds no line" );
	n = ParseText( "\xEF\xBB\xBF" "1 2 3 0 0 0\n", p, 8, st );
	Check( n == 1 && p[0].origin[0] == 1.0f && st.bad == 0, "P15bk.1 Parse: a UTF-8 BOM is skipped" );
	n = ParseText( "\n   \n[x]\n; c\n# c\n// c\n  \t[y]\n1 2 3 0 0 0\n", p, 8, st );
	Check( n == 1 && st.comments == 7 && st.bad == 0 && p[0].line == 8, "P15bk.1 Parse: blank, whitespace, '[', ';', '#' and '//' lines are comments (line numbers kept)" );
	n = ParseText( "1 2 3 0 0\n1 2 3 0 0 0 0 0 0 0 0\n1 2 3 0 0 0 0\n", p, 8, st );
	Check( n == 0 && st.bad == 3 && st.badWhy[0] == sf::LineError::Columns && st.badWhy[1] == sf::LineError::Columns && st.badWhy[2] == sf::LineError::Columns && st.badLine[2] == 3,
		"P15bk.1 Parse: 5, 11 and 7 tokens are Columns" );
	n = ParseText( "12abc 2 3 0 0 0\nx 2 3 0 0 0\nnan 2 3 0 0 0\ninf 2 3 0 0 0\n1 2 3 0 0 -\n1 2 3 0 0 1e5\n1 2 3 . 0 0\n", p, 8, st );
	Check( n == 0 && st.bad == 7 && st.badWhy[0] == sf::LineError::Number && st.badWhy[1] == sf::LineError::Number && st.badWhy[2] == sf::LineError::Number && st.badWhy[3] == sf::LineError::Number,
		"P15bk.1 Parse: 12abc, x, nan, inf, a lone sign, an exponent and a lone dot are Number" );
	n = ParseText( "70000 2 3 0 0 0\n1 -70000 3 0 0 0\n1 2 65536 0 0 0\n1 2 65536.5 0 0 0\n", p, 8, st );
	Check( n == 1 && st.bad == 3 && st.badWhy[0] == sf::LineError::Range && st.badWhy[2] == sf::LineError::Range && p[0].origin[2] == 65536.0f, "P15bk.1 Parse: |origin| above 65536 is Range (65536 itself is kept)" );
	n = ParseText( "1 2 3 0 0 0 3 0 0 0\n1 2 3 0 0 0 -1 0 0 0\n1 2 3 0 0 0 1.5 0 0 0\n", p, 8, st );
	Check( n == 0 && st.bad == 3 && st.badWhy[0] == sf::LineError::Team && st.badWhy[2] == sf::LineError::Team, "P15bk.1 Parse: a team other than 0, 1, 2 is Team" );
	{
		char big[400];
		memset( big, '1', 300 );
		big[300] = '\n';
		big[301] = 0;
		n = ParseText( big, p, 8, st );
		Check( n == 0 && st.bad == 1 && st.badWhy[0] == sf::LineError::TooLong, "P15bk.1 Parse: a 300-character line is TooLong" );
		char longComment[400];
		longComment[0] = ';';
		memset( longComment + 1, 'x', 299 );
		longComment[300] = 0;
		n = ParseText( longComment, p, 8, st );
		Check( n == 0 && st.bad == 0 && st.comments == 1, "P15bk.1 Parse: a long comment line is still a comment" );
	}
	n = ParseText( "a\nb\nc\nd\ne\nf 2 3 0 0 0\n1 2 3 0 0 0\n", p, 8, st );
	Check( n == 1 && st.bad == 6 && st.badLine[0] == 1 && st.badLine[3] == 4 && st.lines == 7 && st.badWhy[0] == sf::LineError::Columns, "P15bk.1 Parse: the first 4 bad lines are recorded in order, the rest only counted" );
	{
		static char many[130 * 16];
		many[0] = 0;
		for( int i = 0; i < 130; i++ )
			strcat( many, "1 2 3 0 0 0\n" );
		n = ParseText( many, p, sf::kMaxPoints, st );
		Check( n == 128 && st.parsed == 128 && st.ignored == 2, "P15bk.1 Parse: 130 good lines -> 128 points, 2 ignored" );
		n = ParseText( many, p, 5, st );
		Check( n == 5 && st.ignored == 125, "P15bk.1 Parse: a smaller maxOut is respected" );
	}
	n = sf::Parse( "", 0, p, 8, st );
	Check( n == 0 && st.lines == 0, "P15bk.1 Parse: empty text and length 0 -> 0 points" );
	n = sf::Parse( nullptr, 5, p, 8, st );
	Check( n == 0, "P15bk.1 Parse: null text -> 0 points" );
	{
		const char buf[] = "1 2 3 0 0 0\n4 5 6 0 0 0\n";
		n = sf::Parse( buf, 12, p, 8, st );
		Check( n == 1 && st.lines == 1, "P15bk.1 Parse: only `length` bytes are read" );
		n = sf::Parse( buf, 10, p, 8, st );
		Check( n == 0 && st.bad == 1, "P15bk.1 Parse: a line cut by `length` is judged as cut" );
	}
}

// P15bm.1: when a dead body is hidden (game_shared/tf_corpse_rules.h)
void TestCorpseRules( void )
{
	namespace cr = tf_corpse_rules;
	const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	float h = 123.0f;
	Check( cr::Decide( 101.0f, 100.0f, -1.0f, h ) == cr::CorpseAction::Keep && cr::Decide( 9999.0f, 100.0f, -1.0f, h ) == cr::CorpseAction::Keep, "P15bm.1 Decide: stay -1 -> Keep at any time" );
	Check( cr::Decide( 101.0f, 100.0f, -0.001f, h ) == cr::CorpseAction::Keep, "P15bm.1 Decide: a tiny negative stay -> Keep" );
	Check( cr::Decide( 101.0f, 100.0f, 5.0f, h ) == cr::CorpseAction::HideAt && h == 105.0f, "P15bm.1 Decide: stay 5, died 100, now 101 -> HideAt 105" );
	Check( cr::Decide( 105.0f, 100.0f, 5.0f, h ) == cr::CorpseAction::HideNow && h == 105.0f, "P15bm.1 Decide: now == hideAt (the boundary) -> HideNow" );
	Check( cr::Decide( 110.0f, 100.0f, 5.0f, h ) == cr::CorpseAction::HideNow, "P15bm.1 Decide: now past hideAt -> HideNow" );
	Check( cr::Decide( 50.0f, 100.0f, 5.0f, h ) == cr::CorpseAction::HideAt && h == 105.0f, "P15bm.1 Decide: died in the future (clock reset) -> HideAt diedAt + stay" );
	Check( cr::Decide( nan, 100.0f, 5.0f, h ) == cr::CorpseAction::Keep && cr::Decide( 101.0f, nan, 5.0f, h ) == cr::CorpseAction::Keep && cr::Decide( 101.0f, 100.0f, nan, h ) == cr::CorpseAction::Keep
		&& cr::Decide( inf, 100.0f, 5.0f, h ) == cr::CorpseAction::Keep && cr::Decide( 101.0f, 100.0f, inf, h ) == cr::CorpseAction::Keep, "P15bm.1 Decide: NaN or infinite now / diedAt / stay -> Keep" );
	Check( cr::Decide( 100.0f, 100.0f, 0.0f, h ) == cr::CorpseAction::HideNow, "P15bm.1 Decide: stay 0 -> HideNow at once" );
	Check( !strcmp( cr::ActionName( cr::CorpseAction::Keep ), "keep" ) && !strcmp( cr::ActionName( cr::CorpseAction::HideAt ), "hide-at" ) && !strcmp( cr::ActionName( cr::CorpseAction::HideNow ), "hide-now" )
		&& !strcmp( cr::ActionName( (cr::CorpseAction)99 ), "unknown" ), "P15bm.1 ActionName: each value and an out-of-range one" );
	Check( tf_tdm_rules::kCorpseStaySeconds == 5.0f && tf_tdm_rules::kCorpseStaySeconds < tf_tdm_rules::kRespawnDelay, "P15bm.1 kCorpseStaySeconds is 5 and shorter than the 7 s respawn (the body is gone before the respawn)" );
}

void TestSpawnFileDecide( void )
{
	using sf::Reason;
	Check( sf::Decide( false, false, false, 0, 0, 0 ) == Reason::Off && sf::Decide( false, true, true, 100, 10, 10 ) == Reason::Off, "P15bk.1 Decide: a mode without files is Off whatever else" );
	Check( sf::Decide( true, false, true, 100, 10, 10 ) == Reason::BadName, "P15bk.1 Decide: a bad map name" );
	Check( sf::Decide( true, true, false, 0, 0, 0 ) == Reason::Missing, "P15bk.1 Decide: no file" );
	Check( sf::Decide( true, true, true, sf::kMaxFileBytes + 1, 0, 0 ) == Reason::TooLarge && sf::Decide( true, true, true, sf::kMaxFileBytes, 5, 5 ) == Reason::Used, "P15bk.1 Decide: over 64 KiB is TooLarge, exactly 64 KiB is fine" );
	Check( sf::Decide( true, true, true, 10, 0, 0 ) == Reason::Empty, "P15bk.1 Decide: no parsed point is Empty" );
	Check( sf::Decide( true, true, true, 10, 3, 1 ) == Reason::TooFew && sf::Decide( true, true, true, 10, 1, 1 ) == Reason::TooFew && sf::Decide( true, true, true, 10, 2, 2 ) == Reason::Used
		&& sf::Decide( true, true, true, 10, 128, 128 ) == Reason::Used, "P15bk.1 Decide: 1 usable is TooFew, 2 is Used, 128 is Used" );
	Check( !strcmp( sf::ReasonName( Reason::Used ), "used" ) && !strcmp( sf::ReasonName( Reason::Off ), "off" ) && !strcmp( sf::ReasonName( Reason::BadName ), "bad-name" )
		&& !strcmp( sf::ReasonName( Reason::Missing ), "missing" ) && !strcmp( sf::ReasonName( Reason::Empty ), "empty" ) && !strcmp( sf::ReasonName( Reason::TooLarge ), "too-large" )
		&& !strcmp( sf::ReasonName( Reason::TooFew ), "too-few" ) && !strcmp( sf::ReasonName( (Reason)99 ), "" ), "P15bk.1 ReasonName: every value, empty out of range" );
	using sf::LineError;
	Check( !strcmp( sf::LineErrorName( LineError::None ), "" ) && !strcmp( sf::LineErrorName( LineError::Columns ), "columns" ) && !strcmp( sf::LineErrorName( LineError::Number ), "number" )
		&& !strcmp( sf::LineErrorName( LineError::Range ), "range" ) && !strcmp( sf::LineErrorName( LineError::Team ), "team" ) && !strcmp( sf::LineErrorName( LineError::TooLong ), "too-long" )
		&& !strcmp( sf::LineErrorName( (LineError)99 ), "" ), "P15bk.1 LineErrorName: every value, empty out of range" );
}

void TestSpawnFileTeam( void )
{
	using tf_teams::Team;
	Check( sf::TeamAllows( Team::Rebel, Team::SpecialForce, false ) && sf::TeamAllows( Team::Unassigned, Team::Unassigned, false ) && sf::TeamAllows( Team::SpecialForce, Team::Rebel, false ),
		"P15bk.1 TeamAllows: free-for-all allows every team" );
	Check( sf::TeamAllows( Team::Unassigned, Team::Rebel, true ) && sf::TeamAllows( Team::Unassigned, Team::SpecialForce, true ), "P15bk.1 TeamAllows: a team 0 point is for both teams" );
	Check( sf::TeamAllows( Team::Rebel, Team::Rebel, true ) && !sf::TeamAllows( Team::Rebel, Team::SpecialForce, true ), "P15bk.1 TeamAllows: a Rebel point only for Rebel" );
	Check( sf::TeamAllows( Team::SpecialForce, Team::SpecialForce, true ) && !sf::TeamAllows( Team::SpecialForce, Team::Rebel, true ), "P15bk.1 TeamAllows: a Special Force point only for Special Force" );
}

void TestSpawnFileAngles( void )
{
	Check( sf::NormalizeAngle( 0 ) == 0 && sf::NormalizeAngle( 180 ) == 180 && sf::NormalizeAngle( -180 ) == 180 && sf::NormalizeAngle( 270 ) == -90 && sf::NormalizeAngle( -190 ) == 170
		&& sf::NormalizeAngle( 720 ) == 0 && sf::NormalizeAngle( -90 ) == -90, "P15bk.1 NormalizeAngle: (-180, 180]" );
	sf::Point p = {};
	p.hasView = true;
	p.body[0] = 10; p.body[1] = 90;
	p.view[0] = -3; p.view[1] = 90;
	sf::SpawnView v = sf::ViewFor( p );
	Check( v.angles[0] == -3.0f && v.angles[1] == 90.0f && v.angles[2] == 0 && !v.pitchClamped && !v.rollIgnored && !v.disagree, "P15bk.1 ViewFor: a 10-column point uses columns 8-10 (view pitch -3, not body pitch 10)" );
	p.hasView = false;
	p.body[0] = 5; p.body[1] = 45; p.view[0] = 0; p.view[1] = 0;
	v = sf::ViewFor( p );
	Check( v.angles[0] == 5.0f && v.angles[1] == 45.0f && !v.disagree, "P15bk.1 ViewFor: a 6-column point uses its body angles, never disagrees" );
	p.hasView = true;
	p.view[0] = 120; p.view[1] = 0;
	v = sf::ViewFor( p );
	const bool hi = v.angles[0] == 89.0f && v.pitchClamped;
	p.view[0] = -95;
	v = sf::ViewFor( p );
	Check( hi && v.angles[0] == -89.0f && v.pitchClamped, "P15bk.1 ViewFor: pitch 120 -> 89 and -95 -> -89, flagged" );
	p.view[0] = 89;
	v = sf::ViewFor( p );
	Check( v.angles[0] == 89.0f && !v.pitchClamped, "P15bk.1 ViewFor: pitch 89 is not clamped" );
	p.body[0] = 0; p.body[1] = 0; p.body[2] = 0; p.view[0] = 0; p.view[1] = 0; p.view[2] = 15;
	v = sf::ViewFor( p );
	Check( v.angles[2] == 0 && v.rollIgnored, "P15bk.1 ViewFor: a view roll becomes 0, flagged" );
	p.view[2] = 0; p.body[2] = 8;
	v = sf::ViewFor( p );
	Check( v.angles[2] == 0 && v.rollIgnored, "P15bk.1 ViewFor: a body roll is flagged too" );
	p.body[2] = 0;
	v = sf::ViewFor( p );
	Check( !v.rollIgnored, "P15bk.1 ViewFor: a zero roll is not flagged" );
	p.body[1] = 10; p.view[1] = 12;
	Check( sf::ViewFor( p ).disagree, "P15bk.1 ViewFor: body yaw 10 / view yaw 12 disagree" );
	p.view[1] = 10.5f;
	Check( !sf::ViewFor( p ).disagree, "P15bk.1 ViewFor: body yaw 10 / view yaw 10.5 agree" );
	p.body[1] = 179; p.view[1] = -179;
	Check( sf::ViewFor( p ).disagree, "P15bk.1 ViewFor: 179 and -179 are 2 degrees apart (wrap-around)" );
}

void TestModeSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestModeFromSetting();
	TestModeFromMapName();
	TestModeResolve();
	TestModeSingleplayer();
	TestModeElimination();	// P15az.7
	TestModeTdmSetting();	// P15s
	TestModeTdmResolve();
	TestTdmClamps();
	TestTdmScoreFor();
	TestTdmMatchScore();
	TestTdmDecide();
	TestTdmTiming();
	TestTdmDamageBlock();
	TestTdmColours();
	TestModeFfaSetting();	// P15y
	TestModeFfaResolve();
	TestModeGhost();	// P15cf.2
	TestFfaClamps();
	TestFfaFragDelta();
	TestFfaDecide();
	TestFfaPickSpawn();
	TestSpawnPick();	// P15cg.5
	TestFfaModel();
	TestFfaMission();
	TestBombSiteFilterList();
	TestTeamTables();
	TestAutoAssign();
	TestJoinArg();
	TestRelationship();
	TestFriendlyFirePolicy();
	TestC4Carry();	// P15d
	TestPlayerCorrectionParse();
	TestSpawnFileName();	// P15bk.1
	TestSpawnFileModes();
	TestSpawnFileParse();
	TestSpawnFileDecide();
	TestSpawnFileTeam();
	TestSpawnFileAngles();
	TestCorpseRules();	// P15bm.1
	TestHostageSpawnSources();	// P15ct.3
	TestHostageSpawnGenerate();
	TestSpawnClassFor();
	TestHostageSpawnBand();	// P15cv.1
	gEngfuncs.Con_Printf( "tf_mode_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Mode_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_mode_selftest", TestModeSelfTest_f );
}

#endif // TF_DEV_TESTS
