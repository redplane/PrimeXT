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
#include "bot/tf_bot_quota.h"
#include <vector>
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

// ---- P15cn.2: the placement ----
using tf_teams::Team;
const Pick R = Pick::Rebel, S = Pick::SpecialForce, X = Pick::Random, N = Pick::None;

// a voter in slot `slot`; order = the order of his last pick (0 = never picked)
Voter V( int slot, Pick p, unsigned order ) { return { slot, 100 + slot, p, order }; }
const Placement *Of( const Decision &d, int slot )
{
	for( const Placement &p : d.humans )
		if( p.slot == slot )
			return &p;
	return nullptr;
}
int OnTeam( const Decision &d, Team t ) { int n = 0; for( const Placement &p : d.humans ) if( p.team == t ) n++; return n; }

void TestDecideKeepsVotes( void )
{
	// 4 humans vote Rebel + 4 bots: the bots all join Special Force, 4 v 4, nobody moved
	std::vector<Voter> v = { V( 1, R, 1 ), V( 2, R, 2 ), V( 3, R, 3 ), V( 4, R, 4 ) };
	Decision d = Decide( v, 4, BotForce::Any, 1 );
	Check( d.rebels == 4 && d.specialForce == 4 && d.moved == 0 && d.botsSf == 4 && d.botsRebel == 0 && !d.unbalanced, "decide: 4 Rebel voters + 4 bots -> 4 v 4, bots on Special Force, nobody moved" );
	bool all = true;
	for( const Placement &p : d.humans )
		all = all && p.team == Team::Rebel && p.why == Why::Voted;
	Check( all && d.humans.size() == 4, "decide: every voter kept his pick (why voted)" );
	// 2 Rebel + 2 SF voters + 1 non-voter + 1 bot: balanced, the voters kept
	v = { V( 1, R, 1 ), V( 2, R, 2 ), V( 3, S, 3 ), V( 4, S, 4 ), V( 5, N, 0 ) };
	d = Decide( v, 1, BotForce::Any, 7 );
	Check( Balanced( d.rebels, d.specialForce ) && d.moved == 0 && Of( d, 1 )->team == Team::Rebel && Of( d, 3 )->team == Team::SpecialForce && Of( d, 5 )->why == Why::Random, "decide: 2 + 2 voters, a non-voter and a bot -> balanced, voters kept" );
	// the output keeps the input order and carries slot, user id and pick
	Check( d.humans.size() == 5 && d.humans[0].slot == 1 && d.humans[4].slot == 5 && d.humans[2].userId == 103 && d.humans[2].pick == S, "decide: one placement per human in the input order" );
}

void TestDecideMovesLatest( void )
{
	// 6 Rebel voters + 2 bots: the bots go Special Force, 6 v 2 -> the two latest voters move, 4 v 4
	std::vector<Voter> v;
	for( int i = 1; i <= 6; i++ )
		v.push_back( V( i, R, i ));
	Decision d = Decide( v, 2, BotForce::Any, 3 );
	Check( d.rebels == 4 && d.specialForce == 4 && d.moved == 2 && !d.unbalanced, "decide: 6 Rebel voters + 2 bots -> 4 v 4, two moved" );
	Check( Of( d, 5 )->team == Team::SpecialForce && Of( d, 5 )->why == Why::Moved && Of( d, 6 )->team == Team::SpecialForce && Of( d, 6 )->why == Why::Moved
		&& Of( d, 4 )->team == Team::Rebel && Of( d, 4 )->why == Why::Voted && Of( d, 1 )->why == Why::Voted, "decide: exactly the two highest orders moved" );
	// 3 Rebel voters, no bots: 2 v 1, the latest moved
	v = { V( 1, R, 1 ), V( 2, R, 2 ), V( 3, R, 3 ) };
	d = Decide( v, 0, BotForce::Any, 3 );
	Check( d.rebels == 2 && d.specialForce == 1 && d.moved == 1 && Of( d, 3 )->why == Why::Moved && Of( d, 3 )->team == Team::SpecialForce, "decide: 3 Rebel voters -> 2 v 1, the latest moved" );
	// 2 voters the same team -> 1 v 1
	v = { V( 1, S, 1 ), V( 2, S, 2 ) };
	d = Decide( v, 0, BotForce::Any, 3 );
	Check( d.rebels == 1 && d.specialForce == 1 && Of( d, 2 )->team == Team::Rebel && Of( d, 2 )->why == Why::Moved && Of( d, 1 )->team == Team::SpecialForce, "decide: 2 Special Force voters -> 1 v 1, the latest moved to Rebel" );
	// 5 voters Rebel: an odd total, the difference 1 is accepted: 3 v 2, the two latest moved
	v.clear();
	for( int i = 1; i <= 5; i++ )
		v.push_back( V( i, R, i ));
	d = Decide( v, 0, BotForce::Any, 3 );
	Check( d.rebels == 3 && d.specialForce == 2 && d.moved == 2 && Of( d, 4 )->why == Why::Moved && Of( d, 5 )->why == Why::Moved && Of( d, 3 )->why == Why::Voted, "decide: 5 Rebel voters -> 3 v 2, the two latest moved" );
	// equal order: the higher slot moves first
	v = { V( 1, R, 5 ), V( 2, R, 5 ), V( 3, R, 5 ) };
	d = Decide( v, 0, BotForce::Any, 3 );
	Check( Of( d, 3 )->why == Why::Moved && Of( d, 1 )->why == Why::Voted && Of( d, 2 )->why == Why::Voted, "decide: equal order, the higher slot moves" );
	// the move uses the order, not the slot: slot 1 picked last
	v = { V( 1, R, 9 ), V( 2, R, 2 ), V( 3, R, 1 ) };
	d = Decide( v, 0, BotForce::Any, 3 );
	Check( Of( d, 1 )->why == Why::Moved && Of( d, 1 )->team == Team::SpecialForce && Of( d, 2 )->why == Why::Voted && Of( d, 3 )->why == Why::Voted, "decide: the voter who picked last moves, whatever his slot" );
	// a voter on the smaller side is never moved
	v = { V( 1, R, 1 ), V( 2, R, 2 ), V( 3, R, 3 ), V( 4, S, 4 ) };
	d = Decide( v, 0, BotForce::Any, 3 );
	Check( d.rebels == 2 && d.specialForce == 2 && Of( d, 4 )->why == Why::Voted && Of( d, 3 )->why == Why::Moved, "decide: only the bigger team's voters move" );
}

void TestDecideForcedBots( void )
{
	// bots forced on Rebel: 2 bots + 2 Rebel voters -> both voters moved, 2 v 2
	std::vector<Voter> v = { V( 1, R, 1 ), V( 2, R, 2 ) };
	Decision d = Decide( v, 2, BotForce::Rebel, 1 );
	Check( d.rebels == 2 && d.specialForce == 2 && d.moved == 2 && d.botsRebel == 2 && d.botsSf == 0 && !d.unbalanced && Of( d, 1 )->why == Why::Moved && Of( d, 2 )->why == Why::Moved, "decide: bots forced on Rebel, 2 Rebel voters -> both moved, 2 v 2" );
	// bots forced on Special Force: 3 bots + 1 SF voter -> the voter is moved, 3 v 1 stays unbalanced (the host's setting wins)
	v = { V( 1, S, 1 ) };
	d = Decide( v, 3, BotForce::SpecialForce, 1 );
	Check( d.moved == 1 && d.rebels == 1 && d.specialForce == 3 && d.unbalanced && d.botsSf == 3 && d.botsRebel == 0, "decide: 3 bots forced on SF + 1 SF voter -> moved to Rebel, 1 v 3, unbalanced (the host's bot setting wins; nobody left to move)" );
	v = { V( 1, R, 1 ) };
	d = Decide( v, 4, BotForce::SpecialForce, 1 );
	Check( d.rebels == 1 && d.specialForce == 4 && d.moved == 0 && d.unbalanced && Of( d, 1 )->why == Why::Voted, "decide: 4 forced bots + 1 voter on the other side -> unbalanced, the bots never move" );
	// forced bots and a non-voter: the non-voter goes to the smaller team (Rebel), not moved
	v = { V( 1, N, 0 ) };
	d = Decide( v, 2, BotForce::SpecialForce, 1 );
	Check( Of( d, 1 )->team == Team::Rebel && Of( d, 1 )->why == Why::Random, "decide: a non-voter goes against the forced bots" );
	// the forced bots never change team: only humans carry a Placement
	Check( d.humans.size() == 1 && d.botsRebel + d.botsSf == 2, "decide: bots are counted, never placed one by one" );
}

void TestDecideNonVoters( void )
{
	// random and no pick: why Random, never moved
	std::vector<Voter> v = { V( 1, X, 1 ), V( 2, N, 0 ), V( 3, X, 2 ) };
	Decision d = Decide( v, 0, BotForce::Any, 5 );
	bool random = true;
	for( const Placement &p : d.humans )
		random = random && p.why == Why::Random;
	Check( random && d.moved == 0 && Balanced( d.rebels, d.specialForce ), "decide: Random and no pick get why random, never moved, balanced" );
	// 3 non-voters + 1 Rebel voter: balanced
	v = { V( 1, R, 1 ), V( 2, N, 0 ), V( 3, N, 0 ), V( 4, N, 0 ) };
	d = Decide( v, 0, BotForce::Any, 11 );
	Check( Balanced( d.rebels, d.specialForce ) && d.moved == 0 && Of( d, 1 )->team == Team::Rebel && d.rebels + d.specialForce == 4, "decide: 3 non-voters + 1 Rebel voter -> balanced, the voter kept" );
	// the same seed gives the same placement
	v = { V( 1, N, 0 ), V( 2, N, 0 ), V( 3, N, 0 ), V( 4, N, 0 ), V( 5, N, 0 ) };
	const Decision a = Decide( v, 0, BotForce::Any, 42 ), b = Decide( v, 0, BotForce::Any, 42 );
	bool same = true;
	for( size_t i = 0; i < a.humans.size(); i++ )
		same = same && a.humans[i].team == b.humans[i].team;
	Check( same && a.humans.size() == b.humans.size(), "decide: the same seed gives the same placement" );
	// a tie: over seeds 1..64 the first non-voter lands on both teams
	std::vector<Voter> one = { V( 1, N, 0 ) };
	bool reb = false, sf = false;
	for( unsigned seed = 1; seed <= 64; seed++ )
	{
		const Team t = Decide( one, 0, BotForce::Any, seed ).humans[0].team;
		reb = reb || t == Team::Rebel;
		sf = sf || t == Team::SpecialForce;
	}
	Check( reb && sf, "decide: a tie is a seeded coin (both teams over seeds 1..64)" );
	// the bots are placed before the non-voters: 2 bots (1 v 1) + 1 non-voter, and a non-voter alone never unbalances the teams
	bool balanced = true;
	for( unsigned seed = 1; seed <= 64; seed++ )
	{
		v = { V( 1, R, 1 ), V( 2, N, 0 ), V( 3, N, 0 ) };
		const Decision e = Decide( v, 1, BotForce::Any, seed );
		balanced = balanced && Balanced( e.rebels, e.specialForce ) && e.moved == 0;
	}
	Check( balanced, "decide: non-voters never unbalance the teams (64 seeds)" );
	// no humans: bot counts only; nobody: 0 v 0
	bool auto_ = true;
	for( int bots = 0; bots <= 7; bots++ )
		for( int r = 0; r <= 3; r++ )
		{
			std::vector<Voter> rv;
			for( int i = 0; i < r; i++ )
				rv.push_back( V( i + 1, R, i + 1 ));
			const Decision e = Decide( rv, bots, BotForce::Any, 1 );
			int rr = r, ss = 0;
			for( int i = 0; i < bots; i++ )
				( tf_teams::AutoAssign( rr, ss ) == Team::Rebel ? rr : ss )++;
			auto_ = auto_ && e.botsRebel == rr - r && e.botsSf == ss;
		}
	Check( auto_, "decide: the bots are placed exactly as tf_teams::AutoAssign places them one by one" );
	d = Decide( {}, 3, BotForce::Any, 1 );
	Check( d.humans.empty() && d.rebels == 2 && d.specialForce == 1 && d.botsRebel == 2 && d.botsSf == 1, "decide: no humans -> only the bot counts (a tie to Rebel)" );
	d = Decide( {}, 0, BotForce::Any, 1 );
	Check( d.humans.empty() && d.rebels == 0 && d.specialForce == 0 && !d.unbalanced && d.moved == 0, "decide: nobody -> 0 v 0" );
	Check( OnTeam( d, Team::Rebel ) == 0, "decide: helper on an empty decision" );
}

void TestBalanced( void )
{
	Check( Balanced( 3, 2 ) && Balanced( 2, 2 ) && Balanced( 2, 3 ) && Balanced( 0, 0 ), "balanced: a difference of 0 or 1" );
	Check( !Balanced( 4, 2 ) && !Balanced( 0, 2 ) && !Balanced( 2, 4 ) && !Balanced( 5, 0 ), "balanced: a difference of 2 or more is not" );
}

void TestReservation( void )
{
	Check( Reserving( 0.0f ) && Reserving( 59.9f ) && !Reserving( 60.0f ) && !Reserving( 600.0f ), "reserving: the first 60 s only" );
	Check( kReserveSeconds == tf_bot::kReturnWindow, "reserving: the window is the bot quota's return window" );
	Check( FromBotTeamArg( (int)tf_bot::TeamArg::Auto ) == BotForce::Any && FromBotTeamArg( (int)tf_bot::TeamArg::Rebel ) == BotForce::Rebel
		&& FromBotTeamArg( (int)tf_bot::TeamArg::SpecialForce ) == BotForce::SpecialForce && FromBotTeamArg( 9 ) == BotForce::Any, "FromBotTeamArg: Auto, Rebel, Special Force, unknown" );
	Check( !strcmp( WhyLogName( Why::Voted ), "voted" ) && !strcmp( WhyLogName( Why::Random ), "random" ) && !strcmp( WhyLogName( Why::Moved ), "moved" ), "WhyLogName: voted, random, moved" );
	Check( !strcmp( AssignWhy( Why::Voted ), "vote" ) && !strcmp( AssignWhy( Why::Random ), "vote-random" ) && !strcmp( AssignWhy( Why::Moved ), "vote-moved" ), "AssignWhy: vote, vote-random, vote-moved" );
}

void TestShouldNotify( void )
{
	const NotifyState ok = { true, false, true, true, true, 10.0f };
	Check( ShouldNotify( ok, 10.5f ) && ShouldNotify( ok, 12.0f ), "notify: moved, not notified, human, HUD ready, alive 0.5 s" );
	Check( !ShouldNotify( ok, 10.4f ) && !ShouldNotify( ok, 10.0f ), "notify: not before 0.5 s alive" );
	NotifyState s = ok; s.moved = false;
	Check( !ShouldNotify( s, 11.0f ), "notify: not moved (voted or random)" );
	s = ok; s.notified = true;
	Check( !ShouldNotify( s, 11.0f ), "notify: already notified" );
	s = ok; s.human = false;
	Check( !ShouldNotify( s, 11.0f ), "notify: a bot never" );
	s = ok; s.hudReady = false;
	Check( !ShouldNotify( s, 11.0f ), "notify: HUD not ready" );
	s = ok; s.alive = false;
	Check( !ShouldNotify( s, 11.0f ), "notify: dead" );
	s = ok; s.aliveSince = -1.0f;
	Check( !ShouldNotify( s, 11.0f ), "notify: aliveSince none" );
}

void TestMovedText( void )
{
	Check( MovedText( tf_teams::Team::Rebel, false ) == "Teams were uneven: you were moved to Rebel", "moved text: Rebel" );
	Check( MovedText( tf_teams::Team::SpecialForce, false ) == "Teams were uneven: you were moved to Special Force", "moved text: Special Force" );
	Check( MovedText( tf_teams::Team::Rebel, true ) == "Teams were uneven: you were moved to Ghosts (Rebel)", "moved text: Ghost Rebel" );
	Check( MovedText( tf_teams::Team::SpecialForce, true ) == "Teams were uneven: you were moved to Special Force", "moved text: Ghost Special Force" );
	Check( MovedText( tf_teams::Team::Unassigned, false ).empty() && MovedText( tf_teams::Team::Unassigned, true ).empty(), "moved text: Unassigned is empty" );
	Check( kNotifySeconds == 5.0f && kNotifyDelay == 0.5f && kMovedTextChannel == 2, "notify constants: 5 s, 0.5 s, channel 2" );
}

void TestTeamVoteSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestStageApplies();
	TestLabels();
	TestDecideKeepsVotes();
	TestDecideMovesLatest();
	TestDecideForcedBots();
	TestDecideNonVoters();
	TestBalanced();
	TestReservation();
	TestShouldNotify();
	TestMovedText();
	gEngfuncs.Con_Printf( "tf_team_vote_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_TeamVote_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_team_vote_selftest", TestTeamVoteSelfTest_f );
}

#endif // TF_DEV_TESTS
