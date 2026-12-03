/*
tf_bot_selftest.cpp - tf_bot_selftest console command (Tactical Force P15o)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure bot modules in game_shared/bot: difficulty and personality rows,
names, the quota decision, steering helpers and the roam goal pick.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "bot/tf_bot_profile.h"
#include "bot/tf_bot_names.h"
#include "bot/tf_bot_quota.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_goals.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

using namespace tf_bot;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

void TestBotProfile( void )
{
	const float nan = NAN;
	const struct { Difficulty d; float r[8]; } rows[4] =
	{
		{ Difficulty::Easy,   { 0.50f, 150.0f, 20.0f, 55.0f, 1.6f,  5.0f, 85.0f, 0.6f } },
		{ Difficulty::Normal, { 0.35f, 240.0f, 35.0f, 75.0f, 1.1f, 15.0f, 80.0f, 0.8f } },
		{ Difficulty::Hard,   { 0.22f, 360.0f, 50.0f, 88.0f, 0.7f, 30.0f, 75.0f, 1.0f } },
		{ Difficulty::Expert, { 0.12f, 540.0f, 65.0f, 96.0f, 0.4f, 45.0f, 72.0f, 1.0f } },
	};
	bool all = true;
	for( int i = 0; i < 4; i++ )
	{
		const DifficultyRow &r = RowFor( rows[i].d );
		const float *e = rows[i].r;
		all = all && Near( r.reaction, e[0] ) && Near( r.turnRate, e[1] ) && Near( r.aimMin, e[2] ) && Near( r.aimMax, e[3] ) && Near( r.aimIn, e[4] ) && Near( r.headshot, e[5] ) && Near( r.tapAccuracy, e[6] ) && Near( r.hearing, e[7] );
	}
	Check( all, "profile: the four difficulty rows are the design 6.6 table" );
	Check( RowFor( (Difficulty)9 ).turnRate == RowFor( Difficulty::Normal ).turnRate, "profile: an unknown difficulty reads the normal row" );
	Check( ClampDifficulty( -1.0f ) == Difficulty::Easy && ClampDifficulty( 0.0f ) == Difficulty::Easy, "profile: clamp below and at 0 -> easy" );
	Check( ClampDifficulty( 3.0f ) == Difficulty::Expert && ClampDifficulty( 4.0f ) == Difficulty::Expert && ClampDifficulty( INFINITY ) == Difficulty::Expert, "profile: clamp at and above 3 -> expert" );
	Check( ClampDifficulty( 1.5f ) == Difficulty::Normal && ClampDifficulty( 2.9f ) == Difficulty::Hard, "profile: fractions truncate" );
	Check( ClampDifficulty( nan ) == Difficulty::Normal && ClampDifficulty( -INFINITY ) == Difficulty::Easy, "profile: NaN -> normal, -inf -> easy" );

	Difficulty d = Difficulty::Hard;
	Check( ParseDifficulty( "easy", d ) && d == Difficulty::Easy, "profile: parse easy" );
	Check( ParseDifficulty( "NORMAL", d ) && d == Difficulty::Normal, "profile: parse NORMAL (any case)" );
	Check( ParseDifficulty( "Hard", d ) && d == Difficulty::Hard, "profile: parse Hard" );
	Check( ParseDifficulty( "expert", d ) && d == Difficulty::Expert, "profile: parse expert" );
	Check( ParseDifficulty( "0", d ) && d == Difficulty::Easy && ParseDifficulty( "3", d ) && d == Difficulty::Expert, "profile: parse digits 0 and 3" );
	d = Difficulty::Hard;
	Check( !ParseDifficulty( "4", d ) && !ParseDifficulty( "", d ) && !ParseDifficulty( nullptr, d ) && !ParseDifficulty( "easyx", d ) && !ParseDifficulty( "12", d ) && d == Difficulty::Hard, "profile: junk, 4, empty, null, 12 -> false and the value is untouched" );

	TeamArg t = TeamArg::Auto;
	Check( ParseTeamArg( "t", t ) && t == TeamArg::Rebel && ParseTeamArg( "REBEL", t ) && t == TeamArg::Rebel, "profile: t / rebel -> Rebel" );
	Check( ParseTeamArg( "ct", t ) && t == TeamArg::SpecialForce && ParseTeamArg( "Sf", t ) && t == TeamArg::SpecialForce, "profile: ct / sf -> Special Force" );
	Check( ParseTeamArg( "auto", t ) && t == TeamArg::Auto && ParseTeamArg( "any", t ) && t == TeamArg::Auto, "profile: auto / any -> Auto" );
	t = TeamArg::Rebel;
	Check( !ParseTeamArg( "spec", t ) && !ParseTeamArg( "", t ) && !ParseTeamArg( nullptr, t ) && t == TeamArg::Rebel, "profile: junk team -> false, untouched" );

	Check( RowFor( Personality::Normal ).aggression == 50.0f && RowFor( Personality::Rusher ).aggression > RowFor( Personality::Careful ).aggression
		&& RowFor( Personality::Careful ).fear > RowFor( Personality::Rusher ).fear, "profile: personality rows (rusher aggressive, careful afraid)" );
	Check( RowFor( (Personality)7 ).aggression == 50.0f, "profile: an unknown personality reads the normal row" );
	Check( PersonalityFor( 0.0f ) == Personality::Normal && PersonalityFor( 0.59f ) == Personality::Normal && PersonalityFor( 0.6f ) == Personality::Rusher
		&& PersonalityFor( 0.79f ) == Personality::Rusher && PersonalityFor( 0.8f ) == Personality::Careful && PersonalityFor( 0.999f ) == Personality::Careful, "profile: personality roll edges" );
	Check( PersonalityFor( nan ) == Personality::Normal, "profile: personality NaN roll -> normal" );
	Check( !strcmp( Name( Difficulty::Expert ), "expert" ) && !strcmp( Name( Personality::Rusher ), "rusher" ) && !strcmp( Name( (Difficulty)9 ), "normal" ) && !strcmp( Name( (Personality)9 ), "normal" ), "profile: names" );
}

void TestBotNames( void )
{
	char names[kMaxNames][kNameLen];
	Check( ParseNames( nullptr, names ) == 0 && ParseNames( "", names ) == 0, "names: null and empty text -> 0" );
	int n = ParseNames( "# header\n\nAlpha\r\n  Bravo  \n#skip\nCharlie", names );
	Check( n == 3 && !strcmp( names[0], "Alpha" ) && !strcmp( names[1], "Bravo" ) && !strcmp( names[2], "Charlie" ), "names: comments, blanks, CRLF, spaces, a last line without newline" );
	n = ParseNames( "A\nB\n", names );
	Check( n == 2 && !strcmp( names[1], "B" ), "names: LF only" );
	const char *longLine = "0123456789012345678901234567890123456789\n";
	n = ParseNames( longLine, names );
	Check( n == 1 && strlen( names[0] ) == 31, "names: a 40-character name is cut to 31" );
	char many[2048] = "";
	for( int i = 0; i < 40; i++ )
		snprintf( many + strlen( many ), sizeof( many ) - strlen( many ), "N%d\n", i );
	n = ParseNames( many, names );
	Check( n == kMaxNames && !strcmp( names[31], "N31" ), "names: 40 lines keep the first 32" );

	char list[3][kNameLen] = { "Alpha", "Bravo", "Charlie" };
	char out[kNameLen];
	const char *used1[] = { "alpha", "CHARLIE" };
	PickName( list, 3, used1, 2, 0.0f, out, sizeof( out ));
	Check( !strcmp( out, "Bravo" ), "names: names in use are skipped (case-insensitive)" );
	const char *used0[] = { nullptr };
	PickName( list, 3, used0, 0, 0.0f, out, sizeof( out ));
	Check( !strcmp( out, "Alpha" ), "names: roll 0 picks the first free" );
	PickName( list, 3, used0, 0, 0.99f, out, sizeof( out ));
	Check( !strcmp( out, "Charlie" ), "names: roll 0.99 picks the last free" );
	PickName( list, 3, used0, 0, 5.0f, out, sizeof( out ));
	Check( !strcmp( out, "Charlie" ), "names: a roll above 1 is clamped" );
	PickName( list, 3, used0, 0, NAN, out, sizeof( out ));
	Check( !strcmp( out, "Alpha" ), "names: a NaN roll picks the first" );
	const char *all[] = { "Alpha", "Bravo", "Charlie" };
	PickName( list, 3, all, 3, 0.0f, out, sizeof( out ));
	Check( !strcmp( out, "Alpha (2)" ), "names: all used -> Name (2)" );
	const char *all2[] = { "Alpha", "Bravo", "Charlie", "Alpha (2)", "Bravo (2)", "Charlie (2)" };
	PickName( list, 3, all2, 6, 0.0f, out, sizeof( out ));
	Check( !strcmp( out, "Alpha (3)" ), "names: then Name (3)" );
	char wide[1][kNameLen] = { "0123456789012345678901234567890" };	// 31 characters
	const char *w1[] = { "0123456789012345678901234567890" };
	PickName( wide, 1, w1, 1, 0.0f, out, sizeof( out ));
	Check( strlen( out ) <= 31 && strstr( out, "(2)" ) != nullptr, "names: a 31-character name with a suffix still fits" );
	PickName( list, 0, used0, 0, 0.0f, out, sizeof( out ));
	Check( !strcmp( out, "Bot 1" ), "names: no list -> Bot 1" );
	const char *b1[] = { "Bot 1", "bot 2" };
	PickName( list, 0, b1, 2, 0.0f, out, sizeof( out ));
	Check( !strcmp( out, "Bot 3" ), "names: no list -> the lowest Bot n unused" );
	out[0] = 'x';
	PickName( list, 3, used0, 0, 0.0f, out, 0 );
	Check( out[0] == 'x', "names: a zero-size buffer is left alone" );
}

QuotaInput Q( int quota, QuotaMode mode, int humans, int bots, int maxp, int keep, int reb = 0, int sf = 0, bool teams = false, bool mp = true )
{
	QuotaInput in = { quota, mode, humans, bots, maxp, keep, reb, sf, teams, mp };
	return in;
}

void TestBotQuota( void )
{
	QuotaStep s = Decide( Q( 4, QuotaMode::Normal, 1, 0, 8, 1 ));
	Check( s.add == 4 && s.remove == 0, "quota: normal, 4 wanted, none yet -> add 4" );
	s = Decide( Q( 4, QuotaMode::Normal, 1, 4, 8, 1 ));
	Check( s.add == 0 && s.remove == 0, "quota: normal, the count is right -> nothing" );
	s = Decide( Q( 4, QuotaMode::Normal, 2, 4, 8, 1 ));
	Check( s.add == 0 && s.remove == 0, "quota: normal, a human joins -> still 4 bots (the keep slot is 8 - 1 - 2 = 5 free)" );
	s = Decide( Q( 6, QuotaMode::Normal, 1, 2, 8, 1 ));
	Check( s.add == 4, "quota: normal 6 with 1 human on 8 slots, keep 1 -> add 4 (6 fit)" );
	s = Decide( Q( 7, QuotaMode::Normal, 1, 0, 8, 1 ));
	Check( s.add == 6, "quota: 7 asked, 8 slots - 1 human - keep 1 = 6 -> clamped to 6" );
	s = Decide( Q( 7, QuotaMode::Normal, 1, 0, 8, 0 ));
	Check( s.add == 7, "quota: keep-slot 0 -> 7 fit" );
	s = Decide( Q( 4, QuotaMode::Normal, 1, 0, 1, 1 ));
	Check( s.add == 0 && s.remove == 0 && FreeSlots( Q( 4, QuotaMode::Normal, 1, 0, 1, 1 )) == 0, "quota: maxplayers 1 -> nothing (no slot for a bot)" );
	s = Decide( Q( 4, QuotaMode::Normal, 0, 0, 0, 1 ));
	Check( s.add == 0 && s.remove == 0, "quota: maxplayers 0 -> nothing" );
	s = Decide( Q( 0, QuotaMode::Normal, 1, 3, 8, 1 ));
	Check( s.remove == 3 && s.add == 0 && s.removeTeam == 0, "quota: quota 0 removes every bot, last added first (no teams)" );
	s = Decide( Q( -5, QuotaMode::Normal, 1, 2, 8, 1 ));
	Check( s.remove == 2, "quota: a negative quota counts as 0" );
	s = Decide( Q( 4, QuotaMode::Fill, 1, 0, 8, 1 ));
	Check( s.add == 3, "quota: fill 4 with 1 human -> add 3" );
	s = Decide( Q( 4, QuotaMode::Fill, 3, 1, 8, 1 ));
	Check( s.add == 0 && s.remove == 0, "quota: fill 4, 3 humans + 1 bot -> nothing" );
	s = Decide( Q( 4, QuotaMode::Fill, 4, 1, 8, 1 ));
	Check( s.remove == 1, "quota: fill, humans reach the quota -> every bot goes" );
	s = Decide( Q( 4, QuotaMode::Fill, 6, 0, 8, 1 ));
	Check( s.add == 0 && s.remove == 0, "quota: fill, more humans than the quota -> nothing" );
	s = Decide( Q( 0, QuotaMode::Normal, 1, 4, 8, 1, 3, 1, true ));
	Check( s.remove == 4 && s.removeTeam == 1, "quota: teams, more Rebel bots -> remove from the Rebels first" );
	s = Decide( Q( 0, QuotaMode::Normal, 1, 4, 8, 1, 1, 3, true ));
	Check( s.removeTeam == 2, "quota: teams, more Special Force bots -> remove from Special Force first" );
	s = Decide( Q( 0, QuotaMode::Normal, 1, 4, 8, 1, 2, 2, true ));
	Check( s.removeTeam == 0, "quota: teams, tie -> any" );
	s = Decide( Q( 0, QuotaMode::Normal, 1, 4, 8, 1, 3, 1, false ));
	Check( s.removeTeam == 0, "quota: no teams -> removeTeam stays 0 even with team counts" );
	Check( FreeSlots( Q( 4, QuotaMode::Normal, 1, 4, 8, 1 )) == 2 && FreeSlots( Q( 4, QuotaMode::Normal, 5, 4, 8, 1 )) == 0, "quota: FreeSlots arithmetic, never negative" );
	Check( FreeSlots( Q( 4, QuotaMode::Normal, 1, 0, 8, 9 )) == 3 && FreeSlots( Q( 4, QuotaMode::Normal, 1, 0, 8, -2 )) == 7, "quota: keepSlot clamped to 0..4" );
	Check( Wanted( Q( 3, QuotaMode::Normal, 0, 0, 1, 1 )) == 0 && Wanted( Q( 99, QuotaMode::Normal, 2, 0, 8, 1 )) == 5, "quota: Wanted clamps to what the server holds" );
	// single-player rules (also coop 1): bots are multiplayer only, every quota / mode / slot combination adds and removes nothing
	bool spNothing = true;
	for( int mode = 0; mode < 2; mode++ )
		for( int quota = -1; quota <= 9; quota += 2 )
			for( int humans = 0; humans <= 4; humans += 2 )
				for( int bots = 0; bots <= 4; bots += 2 )
					for( int maxp = 1; maxp <= 8; maxp += 3 )
						for( int keep = 0; keep <= 2; keep++ )
						{
							const QuotaInput in = Q( quota, (QuotaMode)mode, humans, bots, maxp, keep, bots, 0, ( mode & 1 ) != 0, false );
							const QuotaStep st = Decide( in );
							spNothing = spNothing && st.add == 0 && st.remove == 0 && st.removeTeam == 0 && FreeSlots( in ) == 0 && Wanted( in ) == 0;
						}
	Check( spNothing, "quota: multiplayerRules false -> add 0, remove 0, no free slot for every quota / mode / slot combination" );
	Check( Decide( Q( 3, QuotaMode::Normal, 1, 0, 8, 1, 0, 0, false, true )).add == 3 && Decide( Q( 3, QuotaMode::Normal, 1, 0, 8, 1, 0, 0, false, false )).add == 0, "quota: the same input adds under multiplayer rules and nothing under single-player rules" );
	// a map start: the engine dropped the bots, the humans are back
	s = Decide( Q( 3, QuotaMode::Normal, 1, 0, 8, 1 ));
	Check( s.add == 3 && s.remove == 0, "quota: a map start with 0 bots re-adds the quota only" );
	Check( Decide( Q( 4, QuotaMode::Normal, 8, 0, 8, 1 )).add == 0 && Decide( Q( 4, QuotaMode::Normal, 9, 2, 8, 1 )).remove == 2, "quota: a server full of humans takes no bot and drops the bots" );
}

void TestBotSteer( void )
{
	Check( Near( TurnToward( 0.0f, 90.0f, 100.0f, 0.5f ), 50.0f ), "steer: the turn is limited by rate x dt" );
	Check( Near( TurnToward( 0.0f, 30.0f, 100.0f, 0.5f ), 30.0f ), "steer: it never overshoots the wanted angle" );
	Check( Near( TurnToward( 170.0f, -170.0f, 10.0f, 1.0f ), -180.0f, 0.5f ) || Near( TurnToward( 170.0f, -170.0f, 10.0f, 1.0f ), 180.0f, 0.5f ), "steer: the shortest way across +-180" );
	Check( Near( TurnToward( -170.0f, 170.0f, 5.0f, 1.0f ), -175.0f ), "steer: the shortest way the other direction" );
	Check( Near( TurnToward( 40.0f, 10.0f, 0.0f, 1.0f ), 40.0f ) && Near( TurnToward( 40.0f, 10.0f, 100.0f, 0.0f ), 40.0f ), "steer: rate 0 or dt 0 -> no turn" );
	Check( Near( TurnToward( 33.0f, 33.0f, 100.0f, 1.0f ), 33.0f ), "steer: equal angles stay" );
	Check( Near( TurnToward( 0.0f, 90.0f, 100.0f, -1.0f ), 0.0f ), "steer: a negative dt does not turn" );
	for( int d = 0; d < 4; d++ )
	{
		const float rate = RowFor( (Difficulty)d ).turnRate;
		const float r = TurnToward( 0.0f, 180.0f, rate, 1.0f );
		char name[96];
		snprintf( name, sizeof( name ), "steer: difficulty %d turns %.0f degrees in one second", d, rate );
		Check( Near( r, rate > 180.0f ? 180.0f : rate, 0.5f ) || Near( fabsf( r ), 180.0f, 0.5f ), name );
	}
	Check( Near( NormalizeAngle( 540.0f ), 180.0f ) || Near( NormalizeAngle( 540.0f ), -180.0f ), "steer: NormalizeAngle 540" );
	Check( Near( NormalizeAngle( -190.0f ), 170.0f ) && Near( NormalizeAngle( NAN ), 0.0f ), "steer: NormalizeAngle -190, NaN" );

	struct { float view, move, f, s; const char *name; } dirs[] =
	{
		{ 0, 0, 1, 0, "ahead" }, { 0, 180, -1, 0, "behind" }, { 0, 90, 0, -1, "left" }, { 0, -90, 0, 1, "right" },
		{ 0, 45, 0.7071f, -0.7071f, "ahead-left" }, { 0, -45, 0.7071f, 0.7071f, "ahead-right" },
		{ 0, 135, -0.7071f, -0.7071f, "back-left" }, { 0, -135, -0.7071f, 0.7071f, "back-right" },
		{ 90, 90, 1, 0, "view 90, move 90" }, { 90, 180, 0, -1, "view 90, move 180 = left" }, { 90, 0, 0, 1, "view 90, move 0 = right" }, { -170, 170, 0.9397f, 0.3420f, "wrap around (20 degrees right)" },
	};
	for( const auto &c : dirs )
	{
		float f, s;
		MoveFromDirection( c.view, c.move, 1.0f, f, s );
		char name[96];
		snprintf( name, sizeof( name ), "steer: move %s -> forward %.2f side %.2f", c.name, c.f, c.s );
		Check( Near( f, c.f, 0.01f ) && Near( s, c.s, 0.01f ), name );
	}
	float f, s;
	MoveFromDirection( 0.0f, 0.0f, 0.0f, f, s );
	Check( Near( f, 0.0f ) && Near( s, 0.0f ), "steer: speed 0 -> no move" );
	MoveFromDirection( 0.0f, 0.0f, 250.0f, f, s );
	Check( Near( f, 250.0f ), "steer: the speed scales" );

	Check( ButtonsFor( 0, true, false, false, false, false ) == 0 && ButtonsFor( 1, true, false, false, false, false ) == 0, "steer: Walk and Run -> no button" );
	Check( ButtonsFor( 2, true, false, false, false, false ) == kBtnDuck, "steer: Crouch -> duck" );
	Check( ButtonsFor( 3, true, false, false, false, false ) == kBtnJump && ButtonsFor( 3, false, false, false, false, false ) == 0, "steer: Jump -> jump on the ground only" );
	Check( ButtonsFor( 4, true, false, false, false, false ) == 0 && ButtonsFor( 5, true, false, false, false, false ) == 0 && ButtonsFor( 6, true, false, false, false, false ) == 0, "steer: Ladder, Swim, Drop -> no button" );
	Check( ButtonsFor( 0, true, true, true, true, true ) == ( kBtnAttack | kBtnAttack2 | kBtnUse | kBtnDuck ), "steer: attack, attack2, use and duck flags" );
	Check( ButtonsFor( 3, true, false, false, false, true ) == ( kBtnJump | kBtnDuck ), "steer: jump plus duck (a double jump link)" );

	Check( Msec( 0.0f ) == 1 && Msec( 0.5f ) == 100 && Msec( 0.016f ) == 16 && Msec( NAN ) == 1 && Msec( -1.0f ) == 1 && Msec( 0.1f ) == 100, "steer: msec is clamped to 1..100" );
}

void TestBotGoalsRoam( void )
{
	RoamCandidate c[5] = { { 0, 100.0f, false, false }, { 1, 600.0f, false, false }, { 2, 900.0f, true, false }, { 3, 700.0f, false, true }, { 4, 200.0f, false, false } };
	Check( PickRoamNode( nullptr, 3, 0, Personality::Normal, 0.5f ) == -1 && PickRoamNode( c, 0, 0, Personality::Normal, 0.5f ) == -1, "roam: no candidates -> -1" );
	bool ok = true;
	for( int i = 0; i < 100; i++ )
	{
		const int n = PickRoamNode( c, 5, 1, Personality::Normal, i / 100.0f );
		ok = ok && ( n == 2 || n == 3 );	// 1 is the current node, 0 and 4 are too near
	}
	Check( ok, "roam: skips the current node and nodes nearer than 512 u" );
	Check( PickRoamNode( c, 5, 2, Personality::Normal, 0.0f ) == 1 && PickRoamNode( c, 5, 2, Personality::Normal, 0.999f ) == 3, "roam: the weights spread the roll over the far nodes in order" );
	RoamCandidate near2[2] = { { 0, 100.0f, false, false }, { 1, 200.0f, false, false } };
	Check( PickRoamNode( near2, 2, 0, Personality::Normal, 0.5f ) == 1, "roam: no far node -> any node but the current one" );
	RoamCandidate one[1] = { { 7, 900.0f, true, true } };
	Check( PickRoamNode( one, 1, 7, Personality::Normal, 0.5f ) == -1 && PickRoamNode( one, 1, 3, Personality::Normal, 0.5f ) == 7, "roam: only the current node -> -1; another -> it" );
	// weights: far nodes 1 (plain), 2 (goal), 3 (camp)
	int cntGoal[3] = { 0, 0, 0 }, cntCamp[3] = { 0, 0, 0 };
	const Personality ps[3] = { Personality::Normal, Personality::Rusher, Personality::Careful };
	for( int p = 0; p < 3; p++ )
		for( int i = 0; i < 1000; i++ )
		{
			const int n = PickRoamNode( c, 5, 0, ps[p], i / 1000.0f );
			if( n == 2 ) cntGoal[p]++;
			if( n == 3 ) cntCamp[p]++;
		}
	Check( cntGoal[1] > cntCamp[1] && cntCamp[2] > cntGoal[2] && abs( cntGoal[0] - cntCamp[0] ) <= 2, "roam: Rusher prefers goals, Careful camps, Normal both alike" );
	Check( PickRoamNode( c, 5, 0, Personality::Normal, NAN ) == PickRoamNode( c, 5, 0, Personality::Normal, 0.0f ) && PickRoamNode( c, 5, 0, Personality::Normal, 7.0f ) >= 0, "roam: NaN and out-of-range rolls are clamped" );

	Check( Near( PauseTime( false, Personality::Normal, 0.0f ), 1.0f ) && Near( PauseTime( false, Personality::Normal, 1.0f ), 4.0f, 0.01f ), "roam: a normal pause is 1 to 4 s" );
	Check( Near( PauseTime( true, Personality::Normal, 0.0f ), 5.0f ) && Near( PauseTime( true, Personality::Normal, 1.0f ), 12.0f, 0.01f ), "roam: a camp pause is 5 to 12 s" );
	Check( Near( PauseTime( false, Personality::Rusher, 0.0f ), 0.2f ) && Near( PauseTime( false, Personality::Careful, 0.0f ), 2.0f ), "roam: Rusher and Careful plain pauses" );
	Check( Near( PauseTime( true, Personality::Rusher, 0.0f ), 3.0f ) && Near( PauseTime( true, Personality::Careful, 0.0f ), 8.0f ), "roam: Rusher and Careful camp pauses" );
	Check( Near( PauseTime( false, Personality::Normal, NAN ), 1.0f ) && Near( PauseTime( false, Personality::Normal, -3.0f ), 1.0f ), "roam: a bad roll gives the shortest pause" );
}

void BotSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestBotProfile();
	TestBotNames();
	TestBotQuota();
	TestBotSteer();
	TestBotGoalsRoam();
	gEngfuncs.Con_Printf( "tf_bot_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Bot_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_bot_selftest", BotSelfTest_f );
}

#endif // TF_DEV_TESTS
