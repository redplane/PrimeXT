/*
tf_team_vote_selftest.cpp - tf_team_vote_selftest console command (Tactical Force P15cn.1)
Compiled only when TF_DEV_TESTS is defined. Exercises game_shared/tf_team_vote.h: when the Team stage runs, its labels and picks.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_team_vote.h"
#include <string.h>

using namespace tf_team_vote;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Applies( const char *setting, const char *map, bool multiplayer = true )
{
	return StageApplies( tf_game_mode::Resolve( setting, map, multiplayer, true ));
}

void TestStageApplies( void )
{
	Check( Applies( "", "de_dust2" ) && Applies( "", "cs_italy" ) && Applies( "", "as_oilrig" ) && Applies( "", "fy_pool_day" ) && Applies( "", "aim_ak_colt" ), "stage applies: Default on de_, cs_, as_, fy_, aim_ maps" );
	Check( Applies( "tdm", "de_dust2" ) && Applies( "tdm", "cs_italy" ), "stage applies: Team Deathmatch" );
	const tf_game_mode::Resolution g = tf_game_mode::Resolve( "ghost", "de_dust2", true, true );
	Check( g.ghost && StageApplies( g ), "stage applies: Ghost on a de_ map (the ghost overlay on the mission mode)" );
	Check( !Applies( "ffa", "de_dust2" ) && !Applies( "ffa", "cs_italy" ), "stage applies: Free For All has no Team stage" );
	Check( !Applies( "classic", "de_dust2" ) && !Applies( "classic", "fy_pool_day" ) && !Applies( "", "es_icecap" ), "stage applies: the classic mode (and a map with no mission) has no Team stage" );
	Check( !Applies( "zombie", "zm_x" ) && !Applies( "zombie", "de_dust2" ), "stage applies: Zombie has no Team stage" );
	// every mode with Rebel / Special Force teams applies, whatever modes exist (bomb defuse, team rounds, hostage rescue, VIP, TDM); Zombie, Free For All and Classic do not
	bool every = true;
	for( int m = (int)tf_game_mode::Mode::Classic; m <= (int)tf_game_mode::Mode::HostageRescue; m++ )
	{
		tf_game_mode::Resolution r = tf_game_mode::Resolve( "", "de_dust2", true, true );
		r.mode = (tf_game_mode::Mode)m;
		const bool want = m != (int)tf_game_mode::Mode::Zombie && tf_game_mode::HasTeams( r.mode );
		every = every && StageApplies( r ) == want;
	}
	Check( every && StageApplies( [] { tf_game_mode::Resolution r = tf_game_mode::Resolve( "", "de_dust2", true, true ); r.mode = tf_game_mode::Mode::HostageRescue; return r; }() ), "stage applies: every team mode, hostage rescue included (cs_ maps), no Zombie / Free For All / Classic" );
	Check( !Applies( "", "de_dust2", false ) && !Applies( "tdm", "de_dust2", false ) && !Applies( "ghost", "de_dust2", false ), "stage applies: single-player resolutions have no Team stage" );
}

void TestLabels( void )
{
	Check( !strcmp( OptionLabel( Pick::Rebel, false ), "Rebel" ) && !strcmp( OptionLabel( Pick::Rebel, true ), "Ghosts (Rebel)" ) && !strcmp( OptionLabel( Pick::SpecialForce, false ), "Special Force" )
		&& !strcmp( OptionLabel( Pick::SpecialForce, true ), "Special Force" ) && !strcmp( OptionLabel( Pick::Random, false ), "Random" ) && !strcmp( OptionLabel( Pick::Random, true ), "Random" ) && !OptionLabel( Pick::None, false )[0], "option labels: Rebel / Ghosts (Rebel), Special Force, Random, none empty" );
	Check( !strcmp( TeamLabel( tf_teams::Team::Rebel, false ), "Rebel" ) && !strcmp( TeamLabel( tf_teams::Team::Rebel, true ), "Ghosts (Rebel)" ) && !strcmp( TeamLabel( tf_teams::Team::SpecialForce, true ), "Special Force" )
		&& !TeamLabel( tf_teams::Team::Unassigned, false )[0], "team labels: both ghost values, Unassigned empty" );
	Check( IsTeamLabel( "Rebel" ) && IsTeamLabel( "Ghosts (Rebel)" ) && IsTeamLabel( "Special Force" ) && !IsTeamLabel( "Random" ) && !IsTeamLabel( "" ) && !IsTeamLabel( "rebel" ) && !IsTeamLabel( "Zombie" ), "IsTeamLabel: exactly the three team labels" );
	Check( PickFromOption( 1 ) == Pick::Rebel && PickFromOption( 2 ) == Pick::SpecialForce && PickFromOption( 3 ) == Pick::Random && PickFromOption( 0 ) == Pick::None && PickFromOption( 4 ) == Pick::None && PickFromOption( -1 ) == Pick::None, "PickFromOption: 1..3, anything else none" );
	Check( !strcmp( PickLogName( Pick::None ), "none" ) && !strcmp( PickLogName( Pick::Rebel ), "rebel" ) && !strcmp( PickLogName( Pick::SpecialForce ), "sf" ) && !strcmp( PickLogName( Pick::Random ), "random" ), "PickLogName: none, rebel, sf, random" );
	Check( IsVote( Pick::Rebel ) && IsVote( Pick::SpecialForce ) && !IsVote( Pick::None ) && !IsVote( Pick::Random ) && kOptions == 3, "IsVote: Rebel and Special Force only (Random is no vote)" );
}

void TestTeamVoteSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestStageApplies();
	TestLabels();
	gEngfuncs.Con_Printf( "tf_team_vote_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_TeamVote_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_team_vote_selftest", TestTeamVoteSelfTest_f );
}

#endif // TF_DEV_TESTS
