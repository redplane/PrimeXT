/*
tf_spectate_selftest.cpp - tf_spectate_selftest console command (Tactical Force P15ca.15)
Compiled only when TF_DEV_TESTS is defined. Exercises game_shared/tf_spectate_rules.h (every branch). Prints PASS or FAIL per case and a summary line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_spectate_rules.h"
#include <string.h>

using namespace tf_spectate_rules;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *what )
{
	( ok ? g_passed : g_failed )++;
	gEngfuncs.Con_Printf( "%s %s\n", ok ? "PASS" : "FAIL", what );
}

Candidate C( int index, int team, bool alive = true, float dist = 100.0f, bool killer = false )
{
	Candidate c;
	c.index = index; c.team = team; c.alive = alive; c.bot = false; c.distToBody = dist; c.isKiller = killer;
	return c;
}

void TestSetting( void )
{
	Check( FromCvar( "team" ) == Setting::TeamLocked && FromCvar( "all" ) == Setting::InterTeamLocked && FromCvar( "free" ) == Setting::FreeLook, "FromCvar: team, all, free" );
	Check( FromCvar( "FREE" ) == Setting::FreeLook && FromCvar( "All" ) == Setting::InterTeamLocked && FromCvar( "TEAM" ) == Setting::TeamLocked, "FromCvar: any case" );
	Check( FromCvar( "" ) == Setting::TeamLocked && FromCvar( nullptr ) == Setting::TeamLocked && FromCvar( "roam" ) == Setting::TeamLocked && FromCvar( "freee" ) == Setting::TeamLocked && FromCvar( "fre" ) == Setting::TeamLocked, "FromCvar: empty, null, junk and near misses are team" );
	Check( !strcmp( CvarValue( Setting::TeamLocked ), "team" ) && !strcmp( CvarValue( Setting::InterTeamLocked ), "all" ) && !strcmp( CvarValue( Setting::FreeLook ), "free" ), "CvarValue round trip" );
	bool rt = true;
	for( int i = 0; i < 3; i++ )
		rt = rt && FromCvar( CvarValue( (Setting)i )) == (Setting)i;
	Check( rt, "FromCvar( CvarValue( s )) == s" );
}

void TestViews( void )
{
	Check( ObsMode( View::InEye ) == 4 && ObsMode( View::Chase ) == 2 && ObsMode( View::Roam ) == 3 && ObsMode( View::DeathView ) == 0, "ObsMode: OBS_IN_EYE, OBS_CHASE_FREE, OBS_ROAMING, OBS_NONE" );
	Check( FromObsMode( 4 ) == View::InEye && FromObsMode( 2 ) == View::Chase && FromObsMode( 3 ) == View::Roam && FromObsMode( 0 ) == View::DeathView && FromObsMode( 9 ) == View::DeathView, "FromObsMode: the inverse, unknown is the death view" );
	Check( NextView( Setting::TeamLocked, View::InEye ) == View::Chase && NextView( Setting::TeamLocked, View::Chase ) == View::InEye, "NextView team: eye <-> chase, no roam" );
	Check( NextView( Setting::InterTeamLocked, View::InEye ) == View::Chase && NextView( Setting::InterTeamLocked, View::Chase ) == View::InEye, "NextView all: eye <-> chase, no roam" );
	Check( NextView( Setting::FreeLook, View::InEye ) == View::Chase && NextView( Setting::FreeLook, View::Chase ) == View::Roam && NextView( Setting::FreeLook, View::Roam ) == View::InEye, "NextView free: eye -> chase -> roam -> eye" );
	Check( NextView( Setting::TeamLocked, View::DeathView ) == View::InEye && NextView( Setting::FreeLook, View::DeathView ) == View::InEye, "NextView: the death view goes to first person" );
	Check( NextView( Setting::TeamLocked, View::Roam ) == View::InEye, "NextView: a roam left over from free look goes to first person" );
}

void TestTiming( void )
{
	using tf_game_mode::Mode;
	Check( Applies( Mode::BombDefuse ) && Applies( Mode::Elimination ) && Applies( Mode::VipAssassination ), "Applies: bomb defuse, team rounds, VIP" );
	Check( !Applies( Mode::Classic ) && !Applies( Mode::TeamDeathmatch ) && !Applies( Mode::FreeForAll ), "Applies: not classic, TDM, FFA" );
	Check( !StartDue( 102.9f, 100.0f, 0.0f ) && StartDue( 103.0f, 100.0f, 0.0f ) && StartDue( 110.0f, 100.0f, 0.0f ), "StartDue: before 3 s, at 3 s, after" );
	Check( !StartDue( 103.5f, 100.0f, 106.0f ) && StartDue( 106.0f, 100.0f, 106.0f ) && StartDue( 103.0f, 100.0f, 101.0f ), "StartDue: a later hold (the killcam) wins, an earlier one does not" );
	Check( !SwitchAfterDeath( 101.9f, 100.0f ) && SwitchAfterDeath( 102.0f, 100.0f ) && SwitchAfterDeath( 105.0f, 100.0f ), "SwitchAfterDeath: borders at 2 s" );
}

// P15ce.3: the first-person spectator hides the body he watches only in the live game, never while a kill cam plays
void TestHideWatchedBody( void )
{
	Check( HideWatchedBody( true, false ), "HideWatchedBody: watching in first person, no kill cam -> hidden" );
	Check( !HideWatchedBody( true, true ), "HideWatchedBody: watching in first person while a kill cam plays -> drawn (the victim of a final kill cam)" );
	Check( !HideWatchedBody( false, false ) && !HideWatchedBody( false, true ), "HideWatchedBody: not watching in first person -> never hidden" );
}

void TestMayWatch( void )
{
	const Setting all[3] = { Setting::TeamLocked, Setting::InterTeamLocked, Setting::FreeLook };
	bool ok = true;
	for( int s = 0; s < 3; s++ )
	{
		ok = ok && !MayWatch( all[s], 1, C( 2, 1, false )) && !MayWatch( all[s], 1, C( 2, 2, false )) && !MayWatch( all[s], 1, C( 2, 0, false ));	// the dead are never watched
		ok = ok && MayWatch( all[s], 1, C( 2, 1 ));	// own team always
	}
	Check( ok, "MayWatch: the dead never, own team always, for every setting" );
	Check( !MayWatch( Setting::TeamLocked, 1, C( 2, 2 )), "MayWatch team: an enemy is refused" );
	Check( MayWatch( Setting::InterTeamLocked, 1, C( 2, 2 )) && MayWatch( Setting::FreeLook, 1, C( 2, 2 )), "MayWatch all / free: an enemy is allowed" );
	Check( MayWatch( Setting::TeamLocked, 0, C( 2, 1 )) && MayWatch( Setting::TeamLocked, 1, C( 2, 0 )) && MayWatch( Setting::TeamLocked, 0, C( 2, 0 )), "MayWatch team: without teams every living player counts as own team" );
}

void TestFirstTarget( void )
{
	Candidate l[] = { C( 2, 1, true, 500.0f ), C( 3, 2, true, 50.0f ), C( 4, 1, true, 300.0f, true ), C( 5, 1, false, 10.0f ) };
	Check( FirstTarget( Setting::TeamLocked, 1, l, 4 ) == 4, "FirstTarget: the killer (a teammate here) first" );
	Candidate e[] = { C( 2, 1, true, 500.0f ), C( 3, 2, true, 50.0f, true ), C( 4, 1, true, 300.0f ) };
	Check( FirstTarget( Setting::TeamLocked, 1, e, 3 ) == 4, "FirstTarget team: the enemy killer is refused, the nearest teammate is taken" );
	Check( FirstTarget( Setting::InterTeamLocked, 1, e, 3 ) == 3 && FirstTarget( Setting::FreeLook, 1, e, 3 ) == 3, "FirstTarget all / free: the enemy killer is allowed" );
	Candidate d[] = { C( 2, 1, true, 500.0f, false ), C( 3, 2, true, 50.0f ), C( 4, 1, false, 5.0f, true ) };
	Check( FirstTarget( Setting::TeamLocked, 1, d, 3 ) == 2, "FirstTarget: a dead killer is skipped, the nearest allowed living player is taken" );
	Check( FirstTarget( Setting::InterTeamLocked, 1, d, 3 ) == 3, "FirstTarget all: the nearest living player of any team" );
	Candidate none[] = { C( 3, 2 ), C( 4, 1, false ) };
	Check( FirstTarget( Setting::TeamLocked, 1, none, 2 ) == 0 && FirstTarget( Setting::TeamLocked, 1, none, 0 ) == 0, "FirstTarget: nobody allowed (or no candidates) is 0" );
}

void TestNextTarget( void )
{
	// scoreboard order: team, then index: 4(t1) 6(t1) 2(t2) 3(t2)
	Candidate l[] = { C( 3, 2 ), C( 6, 1 ), C( 2, 2 ), C( 4, 1 ) };
	Check( NextTarget( Setting::InterTeamLocked, 1, l, 4, 4, 1 ) == 6 && NextTarget( Setting::InterTeamLocked, 1, l, 4, 6, 1 ) == 2 && NextTarget( Setting::InterTeamLocked, 1, l, 4, 2, 1 ) == 3, "NextTarget: forward in the order team, then index" );
	Check( NextTarget( Setting::InterTeamLocked, 1, l, 4, 3, 1 ) == 4, "NextTarget: forward wraps" );
	Check( NextTarget( Setting::InterTeamLocked, 1, l, 4, 3, -1 ) == 2 && NextTarget( Setting::InterTeamLocked, 1, l, 4, 2, -1 ) == 6, "NextTarget: backward" );
	Check( NextTarget( Setting::InterTeamLocked, 1, l, 4, 4, -1 ) == 3, "NextTarget: backward wraps" );
	Check( NextTarget( Setting::TeamLocked, 1, l, 4, 4, 1 ) == 6 && NextTarget( Setting::TeamLocked, 1, l, 4, 6, 1 ) == 4 && NextTarget( Setting::TeamLocked, 1, l, 4, 4, -1 ) == 6, "NextTarget team: only the teammates, wrapping" );
	Candidate s[] = { C( 3, 1, false ), C( 4, 1 ), C( 5, 1, false ), C( 6, 1 ) };
	Check( NextTarget( Setting::TeamLocked, 1, s, 4, 4, 1 ) == 6 && NextTarget( Setting::TeamLocked, 1, s, 4, 6, 1 ) == 4, "NextTarget: the dead are skipped" );
	Check( NextTarget( Setting::TeamLocked, 1, s, 4, 3, 1 ) == 4 && NextTarget( Setting::TeamLocked, 1, s, 4, 5, 1 ) == 6 && NextTarget( Setting::TeamLocked, 1, s, 4, 5, -1 ) == 4, "NextTarget: from a dead current, the neighbour of its slot" );
	Check( NextTarget( Setting::TeamLocked, 1, s, 4, 6, 1 ) == 4 && NextTarget( Setting::TeamLocked, 1, s, 4, 3, -1 ) == 6, "NextTarget: a dead current at the ends wraps" );
	Candidate one[] = { C( 4, 1 ) };
	Check( NextTarget( Setting::TeamLocked, 1, one, 1, 4, 1 ) == 4 && NextTarget( Setting::TeamLocked, 1, one, 1, 4, -1 ) == 4, "NextTarget: a single candidate stays" );
	Check( NextTarget( Setting::TeamLocked, 1, one, 1, 0, 1 ) == 4 && NextTarget( Setting::TeamLocked, 1, one, 1, 0, -1 ) == 4 && NextTarget( Setting::TeamLocked, 1, one, 1, 9, 1 ) == 4, "NextTarget: no current or an unknown one gives the first / last" );
	Candidate many[] = { C( 2, 1 ), C( 3, 1 ), C( 4, 1 ) };
	Check( NextTarget( Setting::TeamLocked, 1, many, 3, 0, 1 ) == 2 && NextTarget( Setting::TeamLocked, 1, many, 3, 0, -1 ) == 4, "NextTarget: from none, forward is the first and backward the last" );
	Candidate enemies[] = { C( 3, 2 ), C( 4, 2 ) };
	Check( NextTarget( Setting::TeamLocked, 1, enemies, 2, 0, 1 ) == 0 && NextTarget( Setting::TeamLocked, 1, enemies, 0, 0, 1 ) == 0, "NextTarget: no allowed candidate is 0" );
	bool never = true;	// the team setting never yields an enemy, whatever the start and the direction
	Candidate mix[] = { C( 2, 1 ), C( 3, 2 ), C( 4, 1 ), C( 5, 2 ), C( 6, 1, false ) };
	for( int cur = 0; cur <= 6; cur++ )
		for( int dir = -1; dir <= 1; dir += 2 )
		{
			const int t = NextTarget( Setting::TeamLocked, 1, mix, 5, cur, dir );
			never = never && ( t == 2 || t == 4 );
		}
	Check( never, "NextTarget team: never an enemy or a dead player, from any current" );
}

void SpectateSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestSetting();
	TestViews();
	TestTiming();
	TestHideWatchedBody();
	TestMayWatch();
	TestFirstTarget();
	TestNextTarget();
	gEngfuncs.Con_Printf( "tf_spectate_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Spectate_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_spectate_selftest", SpectateSelfTest_f );
}

#endif // TF_DEV_TESTS
