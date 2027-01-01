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
#include <limits>
#include "utils.h"
#include "bot/tf_bot_profile.h"
#include "bot/tf_bot_names.h"
#include "bot/tf_bot_quota.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_unstuck.h"
#include "bot/tf_bot_replan.h"
#include "bot/tf_bot_climb.h"
#include "nav/tf_nav_takeoff.h"
#include "bot/tf_bot_goals.h"
#include "bot/tf_bot_roam.h"
#include "bot/tf_bot_knowledge.h"
#include "bot/tf_bot_tasks.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_pickup.h"
#include "bot/tf_bot_weapon_tactics.h"
#include "bot/tf_bot_trace_budget.h"
#include "bot/tf_bot_fire_hold.h"
#include "bot/tf_bot_ghost.h"
#include "bot/tf_bot_ghost_sneak.h"
#include "bot/tf_bot_ghost_probe.h"
#include "bot/tf_bot_zombie.h"
#include "bot/tf_bot_reroute.h"
#include "weapons/tf_trigger_mode.h"
#include "bot/tf_bot_sites.h"
#include "bot/tf_bot_mission.h"
#include "bot/tf_bot_loadout.h"
#include "tf_loadout_choice.h"
#include "weapons/tmp.h"
#include "bot/tf_bot_vip.h"
#include "bot/tf_bot_blind.h"
#include "bot/tf_bot_grenade.h"
#include "weapons/tf_grenade.h"
#include "bot/tf_bot_shield.h"
#include "bot/tf_bot_react.h"
#include "bot/tf_bot_spacing.h"
#include "bot/tf_bot_cover.h"
#include "bot/tf_bot_aim.h"
#include "bot/tf_bot_split.h"
#include "bot/tf_bot_hostage.h"
#include "bot/tf_bot_flank.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_melee.h"
#include "bot/tf_bot_gungame.h"
#include "weapons/tf_melee.h"
#include "tf_armour.h"
#include "bot/tf_bot_route_learn.h"
#include "bot/tf_bot_route_ambush.h"
#include "bot/tf_bot_shieldcarry.h"
#include "npc/tf_npc_aim.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/ak47.h"
#include "weapons/ar10.h"
#include "weapons/dragunov.h"
#include "weapons/m3.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_shield.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/tf_flashbang.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_weapon_registry.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

using namespace tf_bot;

extern void TF_Climb_SelfTest( int &passed, int &failed );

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
	const struct { Difficulty d; float r[10]; } rows[4] =
	{
		{ Difficulty::Easy,   { 0.50f, 150.0f, 30.0f, 45.0f, 1.6f,  5.0f, 85.0f, 0.6f, 5.0f, 95.0f } },
		{ Difficulty::Normal, { 0.35f, 240.0f, 45.0f, 53.0f, 1.1f, 15.0f, 80.0f, 0.8f, 4.0f, 96.0f } },
		{ Difficulty::Hard,   { 0.22f, 360.0f, 53.0f, 64.0f, 0.7f, 30.0f, 75.0f, 1.0f, 3.0f, 98.0f } },
		{ Difficulty::Expert, { 0.12f, 540.0f, 64.0f, 68.0f, 0.4f, 45.0f, 72.0f, 1.0f, 3.0f, 99.0f } },
	};
	bool all = true;
	for( int i = 0; i < 4; i++ )
	{
		const DifficultyRow &r = RowFor( rows[i].d );
		const float *e = rows[i].r;
		all = all && Near( r.reaction, e[0] ) && Near( r.turnRate, e[1] ) && Near( r.aimMin, e[2] ) && Near( r.aimMax, e[3] ) && Near( r.aimIn, e[4] ) && Near( r.headshot, e[5] ) && Near( r.tapAccuracy, e[6] ) && Near( r.hearing, e[7] ) && Near( r.burstRounds, e[8] ) && Near( r.burstResume, e[9] );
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

// P15ca.21: tf_bot_auto_kick 0 (noAutoKick) and the connecting-human count
QuotaInput QK( int quota, QuotaMode mode, int humans, int bots, int maxp, int keep, bool noAutoKick, int reb = 0, int sf = 0, bool teams = false, bool mp = true )
{
	QuotaInput in = Q( quota, mode, humans, bots, maxp, keep, reb, sf, teams, mp );
	in.noAutoKick = noAutoKick;
	return in;
}

void TestBotQuotaAutoKick( void )
{
	QuotaStep s = Decide( QK( 8, QuotaMode::Fill, 1, 6, 8, 1, false ));
	QuotaStep u = Decide( QK( 8, QuotaMode::Fill, 1, 6, 8, 1, true ));
	Check( s.add == 0 && s.remove == 0 && s.held == 0 && u.add == 0 && u.remove == 0 && u.held == 0, "autokick: 1 human 6 bots fill 8 -> nothing in both settings" );
	s = Decide( QK( 8, QuotaMode::Fill, 2, 6, 8, 1, false ));
	u = Decide( QK( 8, QuotaMode::Fill, 2, 6, 8, 1, true ));
	Check( s.remove == 1 && s.held == 0, "autokick: checked, a second human pushes one bot out" );
	Check( u.add == 0 && u.remove == 0 && u.held == 1, "autokick: unchecked, the second human removes nothing (held 1)" );
	s = Decide( QK( 8, QuotaMode::Fill, 1, 5, 8, 1, false ));
	u = Decide( QK( 8, QuotaMode::Fill, 1, 5, 8, 1, true ));
	Check( s.add == 1 && u.add == 1 && s.remove == 0 && u.remove == 0, "autokick: a free slot beyond the kept one is filled in both settings" );
	u = Decide( QK( 8, QuotaMode::Fill, 1, 6, 8, 1, true ));
	Check( u.add == 0 && u.remove == 0 && u.held == 0, "autokick: unchecked, a human left -> no bot added into the kept slot" );
	u = Decide( QK( 0, QuotaMode::Normal, 1, 4, 8, 1, true ));
	Check( u.remove == 4 && u.held == 0, "autokick: unchecked, quota 0 still removes every bot" );
	u = Decide( QK( 3, QuotaMode::Normal, 1, 6, 8, 1, true ));
	Check( u.remove == 3 && u.held == 0, "autokick: unchecked, a lowered quota removes down to it" );
	u = Decide( QK( 6, QuotaMode::Normal, 1, 6, 4, 1, true ));
	Check( u.remove == 3 && u.held == 1, "autokick: unchecked, a smaller server removes bots down to maxPlayers - keep" );
	u = Decide( QK( 8, QuotaMode::Fill, 2, 6, 8, 1, true ));
	Check( u.add == 0 && FreeSlots( QK( 8, QuotaMode::Fill, 2, 6, 8, 1, true )) == 0, "autokick: a full server adds nothing" );
	s = Decide( QK( 8, QuotaMode::Fill, 2, 6, 8, 1, false, 4, 2, true ));
	u = Decide( QK( 8, QuotaMode::Fill, 2, 6, 8, 1, true, 4, 2, true ));
	Check( s.remove == 1 && s.removeTeam == 1 && u.remove == 0 && u.removeTeam == 0, "autokick: removeTeam only when something is removed; the P15ca.16 team rule is unchanged" );
	u = Decide( QK( 0, QuotaMode::Normal, 1, 4, 8, 1, true, 3, 1, true ));
	Check( u.remove == 4 && u.removeTeam == 1, "autokick: unchecked removal by the quota still takes the larger team" );
	Check( Kept( QK( -3, QuotaMode::Normal, 1, 0, 8, 1, false )) == 0 && Kept( QK( 20, QuotaMode::Normal, 1, 0, 8, 1, false )) == 7 && Kept( QK( 5, QuotaMode::Normal, 1, 0, 8, 1, false )) == 5, "Kept: negative quota 0, clamped to maxPlayers - keep" );
	Check( Kept( QK( 20, QuotaMode::Fill, 1, 0, 8, 9, false )) == 4 && Kept( QK( 5, QuotaMode::Fill, 1, 0, 8, -2, false )) == 5, "Kept: keepSlot clamped 0..4, both modes" );
	Check( Kept( QK( 5, QuotaMode::Normal, 1, 0, 8, 1, false, 0, 0, false, false )) == 0 && Kept( QK( 5, QuotaMode::Normal, 1, 0, 1, 1, false )) == 0, "Kept: single-player rules and maxPlayers 1 -> 0" );
	bool quiet = true;
	for( int q = -1; q <= 9; q++ )
		for( int m = 0; m < 2; m++ )
			for( int h = 0; h <= 3; h++ )
				for( int b = 0; b <= 9; b++ )
					for( int nk = 0; nk < 2; nk++ )
					{
						const QuotaStep t = Decide( QK( q, m ? QuotaMode::Fill : QuotaMode::Normal, h, b, 8, 1, nk != 0, 0, 0, false, false ));
						quiet = quiet && t.add == 0 && t.remove == 0 && t.held == 0;
					}
	Check( quiet, "autokick: single-player rules do nothing in either setting" );
	Check( HumansForQuota( 2, 1, 0, 100.0f ) == 3 && HumansForQuota( 4, 0, 3, 10.0f ) == 4 && HumansForQuota( 0, 0, 2, 0.0f ) == 2, "HumansForQuota: spawned + connecting, the floor never lowers it" );
	Check( HumansForQuota( 1, 0, 3, 59.9f ) == 3 && HumansForQuota( 1, 0, 3, 60.0f ) == 1 && HumansForQuota( 1, 0, 3, 600.0f ) == 1, "HumansForQuota: the return window floor ends at 60 s" );
}

void TestPendingHumans( void )
{
	PendingHumans ph = {};
	Check( ph.Count( 10.0f ) == 0, "pending: empty" );
	ph.Connect( 3, 10.0f );
	ph.Connect( 5, 12.0f );
	Check( ph.Count( 13.0f ) == 2, "pending: two connecting" );
	ph.Done( 3 );
	Check( ph.Count( 13.0f ) == 1, "pending: Done removes one" );
	Check( ph.Count( 12.0f + kPendingHumanTimeout ) == 1 && ph.Count( 12.5f + kPendingHumanTimeout ) == 0, "pending: counted up to exactly the timeout, not after" );
	ph.Connect( 5, 200.0f );
	Check( ph.Count( 500.0f ) == 1 && ph.Count( 500.5f ) == 0, "pending: a reconnect refreshes the time" );
	ph.Connect( 0, 1.0f );
	ph.Connect( 33, 1.0f );
	ph.Connect( -1, 1.0f );
	ph.Done( 0 );
	ph.Done( 33 );
	Check( ph.Count( 2.0f ) == 1, "pending: slots 0, 33 and -1 are ignored" );
	ph.Connect( 7, 0.0f );
	Check( ph.Count( 1.0f ) == 2, "pending: a connect at time 0 still counts" );
	ph.Clear();
	Check( ph.Count( 2.0f ) == 0, "pending: Clear" );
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
		ok = ok && ( n == 2 || n == 3 );	// 1 is the current node, 0 and 4 are too nearTo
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

Vec3 V( float x, float y, float z ) { Vec3 v = { x, y, z }; return v; }

void TestBotRoamModes( void )
{
	using tf_game_mode::Mode;
	Check( RoamsFreely( Mode::TeamDeathmatch ) && RoamsFreely( Mode::FreeForAll ) && RoamsFreely( Mode::Classic ), "roam modes: team deathmatch, free-for-all and classic roam freely" );
	Check( !RoamsFreely( Mode::BombDefuse ) && !RoamsFreely( Mode::Elimination ) && !RoamsFreely( Mode::VipAssassination ), "roam modes: bomb defuse, elimination and VIP rounds do not" );
}

void TestBotRoamNews( void )
{
	const KnowSource all[] = { KnowSource::Seen, KnowSource::LastSeen, KnowSource::Radar, KnowSource::Heard, KnowSource::Hit, KnowSource::Bomb, KnowSource::Team, KnowSource::Server };
	Check( !NewsStartsHunt( KnowSource::Server, true, true ) && NewsStartsHunt( KnowSource::Server, true, false ) && !NewsStartsHunt( KnowSource::Server, false, false ) && !NewsStartsHunt( KnowSource::Server, false, true ), "roam news: a Server entry starts a hunt only with no role and outside the roam modes" );
	bool seenNever = true, othersAlways = true;
	for( KnowSource s : all )
		for( int r = 0; r < 4; r++ )
		{
			const bool roleNone = ( r & 1 ) != 0, roam = ( r & 2 ) != 0;
			if( s == KnowSource::Seen ) seenNever = seenNever && !NewsStartsHunt( s, roleNone, roam );
			else if( s != KnowSource::Server ) othersAlways = othersAlways && NewsStartsHunt( s, roleNone, roam );
		}
	Check( seenNever && othersAlways, "roam news: a sighting never is news; heard, hit, team, last-seen entries start a hunt in every mode" );
	Check( !HuntFollows( KnowSource::Server, true ) && HuntFollows( KnowSource::Server, false ) && HuntFollows( KnowSource::Seen, true ) && HuntFollows( KnowSource::Seen, false ) && !HuntFollows( KnowSource::Heard, true ) && !HuntFollows( KnowSource::Heard, false ), "roam news: a hunt follows a live Seen entry, a Server one only outside the roam modes" );
	Memory m;
	m.Reset();
	m.Note( 3, KnowSource::Heard, V( 1, 0, 0 ), 1.0f );
	m.Note( 4, KnowSource::Server, V( 2, 0, 0 ), 2.0f );
	m.Note( 5, KnowSource::Server, V( 3, 0, 0 ), 2.0f );
	const Entry *b = m.Best( 2.5f, false ), *bt = m.Best( 2.5f, true ), *b0 = m.Best( 2.5f );
	Check( b && b->src == KnowSource::Heard && bt && bt->src == KnowSource::Server && b0 && b0->src == KnowSource::Server, "roam news: Best( now, false ) skips the newer Server entries; Best( now ) and Best( now, true ) are as before" );
	Memory s;
	s.Reset();
	s.Note( 4, KnowSource::Server, V( 2, 0, 0 ), 2.0f );
	Check( s.Best( 2.5f, false ) == nullptr && s.Best( 2.5f, true ) != nullptr, "roam news: only Server entries -> no news without them" );
	s.Note( 6, KnowSource::Seen, V( 5, 0, 0 ), 2.4f );
	Check( s.Best( 2.5f, false ) && s.Best( 2.5f, false )->src == KnowSource::Seen && s.Best( 2.5f, true )->src == KnowSource::Seen, "roam news: a fresh sighting wins either way" );
}

void TestBotRoamStuck( void )
{
	RoamStuckCount c;
	Check( kRoamStuckLimit == 3 && !c.Note( 7 ) && !c.Note( 7 ) && c.Note( 7 ), "roam stuck: the third stuck re-plan on the same destination drops it" );
	Check( c.goal == -1 && c.count == 0 && !c.Note( 7 ), "roam stuck: the count restarts after a drop" );
	RoamStuckCount d;
	d.Note( 4 ); d.Note( 4 );
	Check( !d.Note( 5 ) && d.goal == 5 && d.count == 1, "roam stuck: another destination restarts the count" );
	d.Note( 5 );
	Check( !d.Note( -1 ) && d.goal == -1 && d.count == 0 && !d.Note( 5 ), "roam stuck: no destination resets the count" );
	RoamStuckCount e;
	e.Note( 9 ); e.Note( 9 ); e.Reset();
	Check( !e.Note( 9 ) && !e.Note( 9 ) && e.Note( 9 ), "roam stuck: Reset (a new pick) clears the count" );
	RoamProgress p;
	Check( !p.Note( V( 0, 0, 0 ), 0.0f ) && !p.Note( V( 10, 0, 0 ), 7.0f ) && p.Note( V( 20, 10, 0 ), 8.0f ), "roam progress: 8 s within 64 u of one spot -> stuck" );
	Check( !p.Note( V( 20, 10, 0 ), 9.0f ) && !p.Note( V( 20, 10, 0 ), 16.0f ) && p.Note( V( 20, 10, 0 ), 17.5f ), "roam progress: the watch restarts after it fires" );
	RoamProgress q;
	q.Note( V( 0, 0, 0 ), 0.0f );
	Check( !q.Note( V( 100, 0, 0 ), 7.0f ) && !q.Note( V( 100, 0, 0 ), 14.0f ) && q.Note( V( 110, 0, 0 ), 15.5f ), "roam progress: moving 64 u or more restarts the 8 s" );
	// the pick that follows a drop: with the stuck node removed from the candidates it is never picked
	RoamCandidate c4[3] = { { 0, 900.0f, false, false, V( 0, 0, 0 ) }, { 1, 900.0f, false, false, V( 1000, 0, 0 ) }, { 2, 900.0f, false, false, V( 2000, 0, 0 ) } };
	bool never = true;
	for( int i = 0; i < 100; i++ )
		never = never && PickRoamNodeSpread( c4, 2, 7, Personality::Normal, i / 100.0f, nullptr, 0 ) != 2;
	Check( never, "roam stuck: a destination left out of the candidates is never picked" );
}

void TestBotRoamSpread( void )
{
	// the pick takes no enemy input (the contract has none): unseen enemy positions cannot change it
	RoamCandidate c[6];
	const float xs[6] = { 0, 600, 1200, 1800, 2400, 300 };
	for( int i = 0; i < 6; i++ ) { c[i].node = i; c[i].dist = xs[i]; c[i].goalFlag = ( i == 2 ); c[i].campFlag = ( i == 3 ); c[i].pos = V( xs[i], 0, 0 ); }
	const Personality ps[3] = { Personality::Normal, Personality::Rusher, Personality::Careful };
	bool same = true;
	for( int p = 0; p < 3; p++ )
		for( int i = 0; i < 100; i++ )
			same = same && PickRoamNodeSpread( c, 6, 0, ps[p], i / 100.0f, nullptr, 0 ) == PickRoamNode( c, 6, 0, ps[p], i / 100.0f );
	Check( same, "roam spread: with nothing taken the pick equals PickRoamNode (the personality weights are kept)" );
	bool farOk = true;
	for( int i = 0; i < 100; i++ )
		farOk = farOk && PickRoamNodeSpread( c, 6, 0, Personality::Normal, i / 100.0f, nullptr, 0 ) >= 1;
	RoamPickInfo inf;
	PickRoamNodeSpread( c, 6, 0, Personality::Normal, 0.3f, nullptr, 0, &inf );
	Check( farOk && inf.pass == 1 && inf.nearestTaken > 1e8f, "roam spread: nodes nearer than 512 u are skipped when a far one exists (pass 1, nothing taken)" );
	Vec3 taken1[1] = { V( 1200, 0, 0 ) };		// node 2
	bool apart = true, passOne = true;
	for( int i = 0; i < 100; i++ )
	{
		RoamPickInfo pi;
		const int n = PickRoamNodeSpread( c, 6, 0, Personality::Normal, i / 100.0f, taken1, 1, &pi );
		apart = apart && n >= 0 && fabsf( xs[n] - 1200.0f ) >= 768.0f && pi.nearestTaken >= 768.0f;
		passOne = passOne && pi.pass == 1;
	}
	Check( apart && passOne, "roam spread: every pick is at least 768 u from a taken destination when a far spread node exists (pass 1, nearest-taken reported)" );
	// pass 2: far nodes only 400..767 from the taken spot
	RoamCandidate p2[2] = { { 0, 100.0f, false, false, V( 0, 0, 0 ) }, { 1, 800.0f, false, false, V( 800, 0, 0 ) } };
	Vec3 t2[1] = { V( 800 + 500, 0, 0 ) };
	RoamPickInfo i2;
	Check( PickRoamNodeSpread( p2, 2, 0, Personality::Normal, 0.5f, t2, 1, &i2 ) == 1 && i2.pass == 2 && i2.nearestTaken == 500.0f, "roam spread: far nodes within 768 u but beyond 384 u of a taken spot -> pass 2" );
	// pass 3: a near node is spread, the only far node is within 384 u of the taken spot
	RoamCandidate p3[3] = { { 0, 100.0f, false, false, V( 0, 0, 0 ) }, { 1, 800.0f, false, false, V( 800, 0, 0 ) }, { 2, 300.0f, false, false, V( 0, 900, 0 ) } };
	Vec3 t3[1] = { V( 800, 100, 0 ) };
	RoamPickInfo i3;
	Check( PickRoamNodeSpread( p3, 3, 0, Personality::Normal, 0.5f, t3, 1, &i3 ) == 2 && i3.pass == 3, "roam spread: no far spread node -> a near node that is spread (pass 3)" );
	// pass 4: a near node 500 u from the taken spot, the far node is on it
	RoamCandidate p4[3] = { { 0, 100.0f, false, false, V( 0, 0, 0 ) }, { 1, 800.0f, false, false, V( 800, 0, 0 ) }, { 2, 300.0f, false, false, V( 0, 500, 0 ) } };
	Vec3 t4[2] = { V( 800, 0, 0 ), V( 0, 1000, 0 ) };
	RoamPickInfo i4;
	Check( PickRoamNodeSpread( p4, 3, 0, Personality::Normal, 0.5f, t4, 2, &i4 ) == 2 && i4.pass == 4, "roam spread: no spread node at all -> a half-spread near node (pass 4)" );
	// pass 5: far but not spread: every node is on a taken spot
	RoamCandidate p5[3] = { { 0, 100.0f, false, false, V( 0, 0, 0 ) }, { 1, 800.0f, false, false, V( 800, 0, 0 ) }, { 2, 300.0f, false, false, V( 100, 0, 0 ) } };
	Vec3 t5[2] = { V( 800, 0, 0 ), V( 100, 0, 0 ) };
	RoamPickInfo i5;
	Check( PickRoamNodeSpread( p5, 3, 0, Personality::Normal, 0.5f, t5, 2, &i5 ) == 1 && i5.pass == 5, "roam spread: nothing spread -> a far node (pass 5)" );
	// pass 6: only near nodes, all on taken spots
	RoamCandidate p6[2] = { { 0, 100.0f, false, false, V( 0, 0, 0 ) }, { 1, 200.0f, false, false, V( 200, 0, 0 ) } };
	Vec3 t6[1] = { V( 200, 0, 0 ) };
	RoamPickInfo i6;
	Check( PickRoamNodeSpread( p6, 2, 0, Personality::Normal, 0.5f, t6, 1, &i6 ) == 1 && i6.pass == 6, "roam spread: a small map -> any node but the current one (pass 6)" );
	RoamCandidate one[1] = { { 7, 900.0f, true, true, V( 0, 0, 0 ) } };
	Check( PickRoamNodeSpread( one, 1, 7, Personality::Normal, 0.5f, nullptr, 0 ) == -1 && PickRoamNodeSpread( one, 1, 3, Personality::Normal, 0.5f, nullptr, 0 ) == 7, "roam spread: only the current node -> -1; another -> it" );
	Check( PickRoamNodeSpread( nullptr, 3, 0, Personality::Normal, 0.5f, nullptr, 0 ) == -1 && PickRoamNodeSpread( c, 0, 0, Personality::Normal, 0.5f, nullptr, 0 ) == -1, "roam spread: no candidates -> -1" );
	Check( PickRoamNodeSpread( c, 6, 0, Personality::Normal, NAN, taken1, 1 ) == PickRoamNodeSpread( c, 6, 0, Personality::Normal, 0.0f, taken1, 1 ) && PickRoamNodeSpread( c, 6, 0, Personality::Normal, 7.0f, taken1, 1 ) >= 0, "roam spread: NaN and out-of-range rolls are clamped" );
	Check( PickRoamNodeSpread( c, 6, 0, Personality::Rusher, 0.37f, taken1, 1 ) == PickRoamNodeSpread( c, 6, 0, Personality::Rusher, 0.37f, taken1, 1 ), "roam spread: the same inputs give the same pick" );
}

void TestBotKnowledge( void )
{
	Memory m;
	m.Reset();
	m.Note( 5, KnowSource::Seen, V( 1, 2, 3 ), 10.0f );
	const Entry *e = m.LastKnown( 5 );
	Check( m.Count() == 1 && e && e->src == KnowSource::Seen && Near( e->time, 10.0f ) && Near( e->firstSeen, 10.0f ) && Near( e->pos.x, 1.0f ), "knowledge: a sighting is stored with its time and first-seen time" );
	m.Note( 5, KnowSource::Seen, V( 4, 5, 6 ), 10.1f );
	Check( m.Count() == 1 && Near( m.LastKnown( 5 )->firstSeen, 10.0f ) && Near( m.LastKnown( 5 )->time, 10.1f ) && Near( m.LastKnown( 5 )->pos.x, 4.0f ), "knowledge: a continuing sighting keeps the first-seen time" );
	Check( !m.CanAimAt( 5, 10.1f, 0.35f ) && m.CanAimAt( 5, 10.1f, 0.05f ), "knowledge: CanAimAt waits `reaction` seconds after the first sighting" );
	m.Note( 5, KnowSource::Seen, V( 4, 5, 6 ), 10.2f );
	m.Note( 5, KnowSource::Seen, V( 4, 5, 6 ), 10.3f );
	m.Note( 5, KnowSource::Seen, V( 4, 5, 6 ), 10.4f );
	Check( m.CanAimAt( 5, 10.4f, 0.35f ), "knowledge: CanAimAt true once first seen reaction ago (edge 0.4 >= 0.35)" );
	Check( !m.CanAimAt( 5, 11.0f, 0.35f ), "knowledge: a stale Seen entry (0.6 s not refreshed) cannot be aimed at" );
	m.Age( 10.9f );
	Check( m.LastKnown( 5 ) && m.LastKnown( 5 )->src == KnowSource::LastSeen, "knowledge: Seen -> LastSeen when not refreshed for kSeenStale" );
	Check( !m.CanAimAt( 5, 10.9f, 0.0f ), "knowledge: LastSeen is never aimed at" );
	m.Age( 10.4f + kForgetSeen - 0.01f );
	Check( m.Count() == 1, "knowledge: LastSeen is kept just before 8 s" );
	m.Age( 10.4f + kForgetSeen + 0.01f );
	Check( m.Count() == 0, "knowledge: LastSeen is forgotten after 8 s" );

	m.Reset();
	m.Note( -1, KnowSource::Hit, V( 1, 0, 0 ), 0.0f );
	m.Note( -1, KnowSource::Heard, V( 2, 0, 0 ), 0.0f );
	m.Note( 7, KnowSource::Radar, V( 3, 0, 0 ), 0.0f );
	Check( m.Count() == 3, "knowledge: Hit, Heard and Radar are separate entries" );
	Check( !m.CanAimAt( 7, 0.0f, 0.0f ) && !m.CanAimAt( -1, 0.0f, 0.0f ), "knowledge: Radar, Heard and Hit are never aimed at" );
	m.Age( kForgetHit + 0.01f );
	Check( m.Count() == 2 && m.LastKnown( 7 ) != nullptr, "knowledge: Hit is forgotten after 3 s" );
	m.Age( kForgetHeard + 0.01f );
	Check( m.Count() == 1 && m.LastKnown( 7 ), "knowledge: Heard is forgotten after 5 s, Radar stays" );
	m.Age( kForgetSeen + 0.01f );
	Check( m.Count() == 0, "knowledge: Radar is forgotten after 8 s" );

	m.Reset();
	m.Note( -1, KnowSource::Heard, V( 1, 0, 0 ), 0.0f );
	m.Note( -1, KnowSource::Heard, V( 9, 0, 0 ), 1.0f );
	Check( m.Count() == 1 && Near( m.At( 0 ).pos.x, 9.0f ), "knowledge: a new Heard replaces the old Heard" );

	m.Reset();
	m.Note( 3, KnowSource::Seen, V( 0, 0, 0 ), 5.0f );
	m.Note( 3, KnowSource::Radar, V( 7, 0, 0 ), 5.05f );
	Check( m.LastKnown( 3 )->src == KnowSource::Seen && Near( m.LastKnown( 3 )->pos.x, 0.0f ), "knowledge: a fresh sighting is not downgraded by a radar note" );
	m.Note( 3, KnowSource::Radar, V( 7, 0, 0 ), 6.0f );
	Check( m.LastKnown( 3 )->src == KnowSource::Radar && Near( m.LastKnown( 3 )->pos.x, 7.0f ) && Near( m.LastKnown( 3 )->firstSeen, 0.0f ), "knowledge: a stale sighting is replaced by a radar note" );
	m.Note( 3, KnowSource::Seen, V( 8, 0, 0 ), 6.5f );
	Check( m.LastKnown( 3 )->src == KnowSource::Seen && Near( m.LastKnown( 3 )->firstSeen, 6.5f ), "knowledge: a new sighting after a gap restarts the first-seen time" );

	m.Reset();
	for( int i = 0; i < 16; i++ )
		m.Note( i, KnowSource::Seen, V( (float)i, 0, 0 ), (float)i * 0.01f );
	Check( m.Count() == 16, "knowledge: 16 entries fit" );
	m.Note( 99, KnowSource::Seen, V( 99, 0, 0 ), 1.0f );
	Check( m.Count() == 16 && m.LastKnown( 0 ) == nullptr && m.LastKnown( 99 ) != nullptr && m.LastKnown( 1 ) != nullptr, "knowledge: the 17th entry drops the oldest" );

	m.Reset();
	Check( m.Best( 0.0f ) == nullptr, "knowledge: Best of an empty memory is null" );
	m.Note( 1, KnowSource::Radar, V( 1, 0, 0 ), 3.0f );
	m.Note( 2, KnowSource::Seen, V( 2, 0, 0 ), 2.9f );
	Check( m.Best( 3.0f ) && m.Best( 3.0f )->ent == 2, "knowledge: Best prefers a fresh Seen over a newer Radar" );
	m.Note( 4, KnowSource::Seen, V( 4, 0, 0 ), 3.0f );
	Check( m.Best( 3.0f )->ent == 4, "knowledge: Best takes the newest fresh Seen" );
	Check( m.Best( 9.0f ) && m.Best( 9.0f )->ent == 1, "knowledge: with no fresh Seen, the newest other entry (an equal time keeps the first)" );

	m.Reset();
	Vec3 p;
	Vec3 bp = V( 10, 20, 30 );
	m.NoteBomb( BombKind::Planted, &bp, true, 1.0f );
	Check( m.Bomb() == BombKind::Planted && m.BombPos( p ) && Near( p.y, 20.0f ), "knowledge: an allowed bomb note stores the position" );
	bp = V( 11, 21, 31 );
	m.NoteBomb( BombKind::Planted, &bp, true, 2.0f );
	Check( m.Bomb() == BombKind::Planted && m.BombPos( p ) && Near( p.y, 21.0f ), "knowledge (Q-B12): a bomb note always stores the position, a later note replaces it" );
	m.NoteBomb( BombKind::Carried, nullptr, true, 3.0f );
	Check( !m.BombPos( p ), "knowledge: no position offered -> none" );
	m.NoteBomb( BombKind::None, &bp, true, 4.0f );
	Check( !m.BombPos( p ), "knowledge: BombKind::None stores nothing" );
	m.NoteBomb( BombKind::Dropped, &bp, true, 5.0f );
	m.Reset();
	Check( !m.BombPos( p ) && m.Bomb() == BombKind::None && m.Count() == 0, "knowledge: Reset forgets the bomb" );

	// Q-B12: Server entries (every enemy's position) never allow aim or fire and are forgotten after 0.5 s
	m.Note( 5, KnowSource::Server, V( 1, 0, 0 ), 10.0f );
	Check( m.Count() == 1 && m.LastKnown( 5 ) && m.LastKnown( 5 )->src == KnowSource::Server, "knowledge: a Server note is stored" );
	Check( !m.CanAimAt( 5, 10.0f, 0.0f ) && !m.CanAimAt( 5, 12.0f, 0.0f ), "knowledge: a Server entry never allows aim or fire (Q-B13)" );
	m.Note( 5, KnowSource::Server, V( 9, 0, 0 ), 10.1f );
	Check( m.Count() == 1 && Near( m.LastKnown( 5 )->pos.x, 9.0f ), "knowledge: a Server note replaces the entry each tick" );
	m.Age( 10.4f );
	Check( m.Count() == 1, "knowledge: a Server entry lives 0.5 s" );
	m.Age( 10.7f );
	Check( m.Count() == 0, "knowledge: a Server entry is forgotten after 0.5 s" );
	m.Note( 6, KnowSource::Seen, V( 2, 0, 0 ), 20.0f );
	m.Note( 6, KnowSource::Server, V( 8, 0, 0 ), 20.05f );
	Check( m.LastKnown( 6 )->src == KnowSource::Seen && Near( m.LastKnown( 6 )->pos.x, 2.0f ) && m.CanAimAt( 6, 20.05f, 0.0f ), "knowledge: a Server note does not downgrade a fresh own sighting" );
	for( int i = 0; i < 20; i++ )
		m.Note( 100 + i, KnowSource::Server, V( 0, 0, 0 ), 21.0f + i * 0.01f );
	Check( m.Count() == 16, "knowledge: the 16-entry limit holds with Server entries" );

	// P15y: eviction by rank (Server < Heard < Radar / Team < LastSeen / stale Seen < Hit < fresh Seen), the oldest within a rank
	m.Reset();
	for( int i = 0; i < 16; i++ )
		m.Note( i, KnowSource::Seen, V( (float)i, 0, 0 ), 50.0f + i * 0.001f );
	const int dropsBefore = m.Drops();
	m.Note( 99, KnowSource::Server, V( 0, 0, 0 ), 50.02f );
	Check( m.Count() == 16 && m.LastKnown( 99 ) == nullptr && m.LastKnown( 0 ) != nullptr && m.CanAimAt( 0, 50.02f, 0.0f ) && m.Drops() == dropsBefore + 1 && m.LastDropped() == KnowSource::Server,
		"knowledge: full of fresh Seen, a Server note is dropped, the sightings stay and CanAimAt holds (P15y)" );
	m.Note( 98, KnowSource::Heard, V( 0, 0, 0 ), 50.02f );
	Check( m.LastKnown( 98 ) == nullptr && m.Count() == 16, "knowledge: full of fresh Seen, a Heard note is dropped too" );
	m.Note( 97, KnowSource::Seen, V( 0, 0, 0 ), 50.02f );
	Check( m.LastKnown( 97 ) != nullptr && m.LastKnown( 0 ) == nullptr && m.Count() == 16 && m.LastDropped() == KnowSource::Seen, "knowledge: full of fresh Seen, a Seen note evicts the oldest Seen" );

	m.Reset();
	m.Note( 1, KnowSource::Server, V( 0, 0, 0 ), 60.0f );
	for( int i = 2; i <= 16; i++ )
		m.Note( i, KnowSource::Seen, V( 0, 0, 0 ), 60.0f );
	m.Note( 50, KnowSource::Seen, V( 0, 0, 0 ), 60.01f );
	Check( m.Count() == 16 && m.LastKnown( 1 ) == nullptr && m.LastKnown( 50 ) != nullptr && m.LastKnown( 2 ) != nullptr, "knowledge: full with one Server entry, a Seen note evicts the Server entry" );

	m.Reset();
	m.Note( 1, KnowSource::Seen, V( 0, 0, 0 ), 70.0f );		// stale at 71: ranks as LastSeen
	m.Note( 2, KnowSource::Hit, V( 0, 0, 0 ), 70.5f );
	for( int i = 3; i <= 16; i++ )
		m.Note( i, KnowSource::Seen, V( 0, 0, 0 ), 71.0f );
	m.Note( 60, KnowSource::Seen, V( 0, 0, 0 ), 71.0f );
	Check( m.Count() == 16 && m.LastKnown( 1 ) == nullptr && m.LastKnown( 2 ) != nullptr, "knowledge: a stale Seen entry ranks as LastSeen and is evicted before a Hit" );

	m.Reset();
	for( int i = 0; i < 16; i++ )
		m.Note( 100 + i, KnowSource::Radar, V( 0, 0, 0 ), 80.0f - i * 0.1f );
	m.Note( 7, KnowSource::Radar, V( 0, 0, 0 ), 80.0f );
	Check( m.Count() == 16 && m.LastKnown( 7 ) != nullptr && m.LastKnown( 115 ) == nullptr && m.LastKnown( 114 ) != nullptr, "knowledge: equal rank: the oldest entry goes first" );
}

void TestBotNearestK( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	int out[8];
	{ const float d[] = { 30, 10, 20 };
	  Check( NearestK( d, 3, 8, out ) == 3 && out[0] == 1 && out[1] == 2 && out[2] == 0, "NearestK: n < k gives all, nearest first" ); }
	{ const float d[] = { 90, 10, 70, 20, 60, 30, 50, 40, 80, 5 };
	  Check( NearestK( d, 10, 3, out ) == 3 && out[0] == 9 && out[1] == 1 && out[2] == 3, "NearestK: n > k picks the k nearest" ); }
	{ const float d[] = { 5, 5, 5, 9 };
	  Check( NearestK( d, 4, 2, out ) == 2 && out[0] == 0 && out[1] == 1, "NearestK: ties go to the lower index" ); }
	{ const float d[] = { nan, 50, nan, 10 };
	  Check( NearestK( d, 4, 3, out ) == 3 && out[0] == 3 && out[1] == 1 && out[2] == 0, "NearestK: NaN ranks last (the lower index first among NaNs)" ); }
	{ const float d[] = { 1, 2 };
	  Check( NearestK( d, 2, 0, out ) == 0 && NearestK( d, 0, 3, out ) == 0 && NearestK( nullptr, 2, 3, out ) == 0 && NearestK( d, 2, -1, out ) == 0, "NearestK: k 0, n 0, no array or a negative k -> none" ); }
	{ const float d[] = { 2, 1 };
	  Check( NearestK( d, 2, 2, out ) == 2 && out[0] == 1 && out[1] == 0 && kServerKnowMax == 8, "NearestK: n == k; kServerKnowMax is 8" ); }
}

void TestBotTasks( void )
{
	TaskStack t;
	t.Reset();
	Check( t.Current().id == TaskId::Normal && t.Count() == 0 && Near( t.Current().desire, 10.0f ), "tasks: an empty stack runs Normal" );
	t.Push( TaskStack::Make( TaskId::Camp ));
	t.Push( TaskStack::Make( TaskId::FightEnemy, 4 ));
	Check( t.Current().id == TaskId::FightEnemy && t.Current().data == 4, "tasks: the highest desire runs" );
	t.Complete();
	Check( t.Current().id == TaskId::Camp, "tasks: Complete pops the current one, the interrupted task resumes (canContinue)" );
	t.Push( TaskStack::Make( TaskId::Camp, 9 ));
	Check( t.Count() == 1 && t.Current().data == 9, "tasks: a push with the same id replaces" );
	t.Reset();
	t.Push( TaskStack::Make( TaskId::PickupItem, 0, 0.0f, false ));
	t.Push( TaskStack::Make( TaskId::FightEnemy ));
	Check( !t.Has( TaskId::PickupItem ) && t.Has( TaskId::FightEnemy ), "tasks: a lower task that cannot continue is dropped by a higher push" );
	t.Reset();
	t.Push( TaskStack::Make( TaskId::FightEnemy, 0, 0.0f, false ));
	t.Push( TaskStack::Make( TaskId::Camp ));
	Check( t.Has( TaskId::FightEnemy ) && t.Has( TaskId::Camp ) && t.Current().id == TaskId::FightEnemy, "tasks: a higher task that cannot continue stays under a lower push" );
	t.Remove( TaskId::FightEnemy );
	Check( !t.Has( TaskId::FightEnemy ) && t.Current().id == TaskId::Camp, "tasks: Remove drops one id" );
	t.Remove( TaskId::Pause );
	Check( t.Count() == 1, "tasks: Remove of an absent id changes nothing" );
	t.Complete();
	t.Complete();
	Check( t.Count() == 0 && t.Current().id == TaskId::Normal, "tasks: Complete on an empty stack is harmless" );
	t.Push( TaskStack::Make( TaskId::Camp ));
	t.Reset();
	Check( t.Count() == 0, "tasks: Reset empties the stack" );
	for( int i = 0; i < 12; i++ )
		t.Push( TaskStack::Make( (TaskId)( 1 + ( i % 10 )) ));
	Check( t.Count() <= TaskStack::kMax, "tasks: the stack never grows past its capacity" );
	// a full stack drops its lowest desire to make room
	t.Reset();
	const TaskId ids[8] = { TaskId::Pause, TaskId::MoveToPosition, TaskId::PickupItem, TaskId::Camp, TaskId::HuntEnemy, TaskId::SeekCover, TaskId::FightEnemy, TaskId::PlantBomb };
	for( int i = 0; i < 8; i++ )
		t.Push( TaskStack::Make( ids[i] ));
	t.Push( TaskStack::Make( TaskId::EscapeFromBomb ));
	Check( t.Count() == 8 && !t.Has( TaskId::Pause ) && t.Has( TaskId::EscapeFromBomb ), "tasks: a full stack drops the lowest desire for a new task" );

	Check( Near( TaskStack::DefaultDesire( TaskId::EscapeFromBomb ), 100.0f ) && Near( TaskStack::DefaultDesire( TaskId::DefuseBomb ), 95.0f ) && Near( TaskStack::DefaultDesire( TaskId::PlantBomb ), 89.0f )
		&& Near( TaskStack::DefaultDesire( TaskId::FightEnemy ), 85.0f ) && Near( TaskStack::DefaultDesire( TaskId::SeekCover ), 75.0f ) && Near( TaskStack::DefaultDesire( TaskId::HuntEnemy ), 60.0f ), "tasks: desire table 100 95 89 85 75 60" );
	Check( Near( TaskStack::DefaultDesire( TaskId::PickupItem ), 50.0f ) && Near( TaskStack::DefaultDesire( TaskId::Camp ), 40.0f ) && Near( TaskStack::DefaultDesire( TaskId::MoveToPosition ), 30.0f )
		&& Near( TaskStack::DefaultDesire( TaskId::Normal ), 10.0f ) && Near( TaskStack::DefaultDesire( TaskId::Pause ), 5.0f ) && Near( TaskStack::DefaultDesire( TaskId::DestroyBreakable ), 35.0f ), "tasks: desire table 50 40 30 10 5 35" );
	t.Reset();
	Task hit = TaskStack::Make( TaskId::FightEnemy );
	hit.desire = 90.0f;
	t.Push( TaskStack::Make( TaskId::SeekCover ));
	t.Push( hit );
	Check( Near( t.Current().desire, 90.0f ) && t.Current().id == TaskId::FightEnemy, "tasks: a pushed desire override (90 when hit) is kept" );
	Task low = TaskStack::Make( TaskId::FightEnemy );
	low.desire = 70.0f;
	t.Push( low );
	Check( t.Current().id == TaskId::SeekCover, "tasks: a fight at 70 (low health) yields to SeekCover at 75" );
}

void TestBotCombat( void )
{
	TargetInfo a = { 1, 500.0f, false, false, false, false }, b = { 2, 300.0f, false, false, false, false };
	TargetInfo list[2] = { a, b };
	Check( PickTarget( list, 2 ) == 2, "combat: the nearer target wins" );
	list[0].facingMe = true;
	Check( PickTarget( list, 2 ) == 1 && PickTarget( nullptr, 2 ) == -1 && PickTarget( list, 0 ) == -1, "combat: facing me outweighs 200 u; null / empty -> -1" );
	list[0].facingMe = false;
	list[0].shooting = true;
	Check( PickTarget( list, 2 ) == 1, "combat: shooting at me outweighs 200 u" );
	list[0].shooting = false;
	list[0].dist = 1500.0f;
	list[0].carriesC4 = true;
	Check( PickTarget( list, 2 ) == 2, "combat: the C4 carrier at 1500 u (score 1000) is still behind a nearTo target (1700)" );
	list[0].dist = 600.0f;
	Check( PickTarget( list, 2 ) == 1, "combat: the C4 carrier scores double" );
	list[0].carriesC4 = false;
	list[0].defusing = true;
	Check( PickTarget( list, 2 ) == 1, "combat: a defuser scores double" );
	TargetInfo same[2] = { { 7, 400.0f, false, false, false, false }, { 8, 400.0f, false, false, false, false } };
	Check( PickTarget( same, 2 ) == 7, "combat: ties go to the first" );
	TargetInfo far1[1] = { { 3, 5000.0f, false, false, false, false } };
	Check( PickTarget( far1, 1 ) == 3, "combat: a very far single target is still picked" );

	FireInput in = {};
	in.canAim = true; in.inCone = true; in.dist = 500.0f; in.weaponAccuracy = 100.0f; in.tapAccuracy = 80.0f;
	Check( DecideFire( in ).attack, "fire: aimed, in the cone -> fire" );
	FireInput x = in; x.canAim = false;
	Check( !DecideFire( x ).attack, "fire: cannot aim (no own sighting) -> no fire" );
	x = in; x.inCone = false;
	Check( !DecideFire( x ).attack, "fire: outside the cone -> no fire" );
	x = in; x.friendInLine = true;
	Check( !DecideFire( x ).attack, "fire: a teammate in the line -> no fire (also with friendly fire on: the bot never shoots one)" );
	x = in; x.frozen = true;
	Check( !DecideFire( x ).attack, "fire: frozen -> no fire" );
	x = in; x.semi = true; x.triggerWasDown = true;
	Check( !DecideFire( x ).attack, "fire: Semi releases between rounds" );
	x.triggerWasDown = false;
	Check( DecideFire( x ).attack, "fire: Semi fires again after the release" );
	x = in; x.burst = true; x.triggerWasDown = true;
	Check( !DecideFire( x ).attack, "fire: Burst is one press per burst" );
	x = in; x.dist = 1200.0f; x.weaponAccuracy = 70.0f;
	Check( !DecideFire( x ).attack, "fire: a tap above 1000 u waits for the accuracy (70 < 80)" );
	x.weaponAccuracy = 80.0f;
	Check( DecideFire( x ).attack, "fire: the tap fires once the accuracy is back (edge 80)" );
	x = in; x.dist = 1000.0f; x.weaponAccuracy = 10.0f;
	Check( DecideFire( x ).attack, "fire: at exactly 1000 u there is no tap rule" );
	// P15bb.3a: burst control of a full-auto, non-scoped gun
	{
		FireInput b = in; b.burstLimit = 3; b.resumeAccuracy = 98.0f;
		b.roundsInBurst = 2;
		Check( DecideFire( b ).attack && !DecideFire( b ).wait, "burst: under the limit the gun keeps firing" );
		b.roundsInBurst = 3;
		FireOutput bo = DecideFire( b );
		Check( !bo.attack && bo.startWait && bo.wait, "burst: at the limit the trigger is released and the pause starts" );
		b.waiting = true; b.roundsInBurst = 0; b.weaponAccuracy = 94.0f; b.waited = 0.3f;
		bo = DecideFire( b );
		Check( !bo.attack && bo.wait && !bo.startWait, "burst: waiting while the weapon's accuracy is below the resume value" );
		b.weaponAccuracy = 98.0f;
		bo = DecideFire( b );
		Check( bo.attack && !bo.wait, "burst: the next burst starts once the accuracy is back (edge 98)" );
		b.weaponAccuracy = 90.0f; b.waited = kBurstMaxPause;
		Check( DecideFire( b ).attack, "burst: never waits longer than kBurstMaxPause" );
		b.waited = kBurstMaxPause - 0.01f;
		Check( !DecideFire( b ).attack, "burst: still waiting just under kBurstMaxPause" );
		FireInput c = in; c.burstLimit = 0; c.roundsInBurst = 99;
		Check( DecideFire( c ).attack, "burst: a limit of 0 switches the rule off" );
		c = in; c.burstLimit = 3; c.roundsInBurst = 9; c.semi = true; c.triggerWasDown = false;
		Check( DecideFire( c ).attack && !DecideFire( c ).startWait, "burst: a semi-auto gun is unchanged" );
		c = in; c.burstLimit = 3; c.roundsInBurst = 9; c.scoped = true; c.zoomed = true; c.dist = 500.0f;
		Check( DecideFire( c ).attack && !DecideFire( c ).startWait, "burst: a scoped gun is unchanged" );
		c = in; c.burstLimit = 3; c.roundsInBurst = 9; c.burst = true;
		Check( DecideFire( c ).attack && !DecideFire( c ).startWait, "burst: a weapon's own burst mode is unchanged" );
		c = in; c.burstLimit = 3; c.roundsInBurst = 9; c.canAim = false;
		Check( !DecideFire( c ).attack && !DecideFire( c ).startWait, "burst: no sighting -> no fire and no pause started" );
		c = in; c.burstLimit = 3; c.roundsInBurst = 0; c.dist = 1200.0f; c.weaponAccuracy = 70.0f;
		Check( !DecideFire( c ).attack, "burst: the kTapDist rule still applies on top" );
		bool order = true;
		const Difficulty dd[4] = { Difficulty::Easy, Difficulty::Normal, Difficulty::Hard, Difficulty::Expert };
		for( int i = 1; i < 4; i++ )
			order = order && RowFor( dd[i] ).burstRounds <= RowFor( dd[i - 1] ).burstRounds && RowFor( dd[i] ).burstResume >= RowFor( dd[i - 1] ).burstResume;
		Check( order && RowFor( Difficulty::Easy ).burstRounds == 5.0f && RowFor( Difficulty::Expert ).burstRounds == 3.0f, "burst: a better bot fires shorter bursts and waits for more accuracy" );
	}
	x = in; x.scoped = true; x.dist = 1200.0f; x.weaponAccuracy = 10.0f; x.zoomed = true;
	Check( DecideFire( x ).attack && !DecideFire( x ).attack2, "fire: a scoped weapon zoomed at range fires (no tap rule for snipers)" );
	x.zoomed = false;
	FireOutput o = DecideFire( x );
	Check( !o.attack && o.attack2, "fire: a scoped weapon above 800 u zooms first, no shot before the zoom" );
	x = in; x.scoped = true; x.dist = 500.0f; x.zoomed = true;
	o = DecideFire( x );
	Check( o.attack2 && o.attack, "fire: a scoped weapon zoomed in at 500 u unzooms (attack2) and may fire" );
	x = in; x.scoped = true; x.dist = 500.0f; x.zoomed = false;
	o = DecideFire( x );
	Check( !o.attack2 && o.attack, "fire: a scoped weapon below 800 u fires from the hip, no zoom" );
	x = in; x.scoped = false; x.dist = 1500.0f; x.zoomed = false; x.weaponAccuracy = 100.0f;
	Check( !DecideFire( x ).attack2, "fire: only scoped weapons zoom" );
	x = in; x.scoped = true; x.canAim = false; x.dist = 1500.0f;
	Check( !DecideFire( x ).attack2 && !DecideFire( x ).attack, "fire: no zoom and no fire without a sighting" );

	Check( RateWeapon( kClassShotgun, 100.0f, Difficulty::Normal, Personality::Normal ) > RateWeapon( kClassShotgun, 1200.0f, Difficulty::Normal, Personality::Normal ), "rate: a shotgun is best up close" );
	Check( RateWeapon( kClassSniper, 1500.0f, Difficulty::Normal, Personality::Normal ) > RateWeapon( kClassSniper, 100.0f, Difficulty::Normal, Personality::Normal ), "rate: a sniper rifle is best far away" );
	Check( RateWeapon( kClassRifle, 600.0f, Difficulty::Normal, Personality::Normal ) > RateWeapon( kClassPistol, 600.0f, Difficulty::Normal, Personality::Normal ), "rate: a rifle beats a pistol at mid range" );
	Check( Near( RateWeapon( kClassEquipment, 500.0f, Difficulty::Normal, Personality::Normal ), 0.0f ) && Near( RateWeapon( 9, 500.0f, Difficulty::Normal, Personality::Normal ), 0.0f ) && Near( RateWeapon( -1, 500.0f, Difficulty::Normal, Personality::Normal ), 0.0f )
		&& Near( RateWeapon( kClassRifle, NAN, Difficulty::Normal, Personality::Normal ), 0.0f ), "rate: the C4, an unknown class and NaN rate 0" );
	{
		bool melee = true;
		for( float dist : { 100.0f, 600.0f, 1500.0f } )
			melee = melee && Near( RateWeapon( kClassMelee, dist, Difficulty::Hard, Personality::Rusher ), 0.0f ) && Near( RateWeapon( kClassMelee, dist, Difficulty::Easy, Personality::Careful ), 0.0f ) && Near( RateWeapon( 10, dist, Difficulty::Normal, Personality::Normal ), 0.0f );
		Check( melee && kClassMelee == 9, "P15as.3 rate: the knife (class 9) is rated 0 at every range, class 10 is out of range" );
	}
	Check( RateWeapon( kClassSniper, 500.0f, Difficulty::Hard, Personality::Careful ) > RateWeapon( kClassSniper, 500.0f, Difficulty::Easy, Personality::Careful ) && Near( RateWeapon( kClassSniper, 1500.0f, Difficulty::Hard, Personality::Careful ), 100.0f ), "rate: a careful bot of difficulty 2+ likes the sniper rifle (capped at 100)" );
	Check( RateWeapon( kClassSmg, 100.0f, Difficulty::Normal, Personality::Rusher ) > RateWeapon( kClassSmg, 100.0f, Difficulty::Normal, Personality::Normal ), "rate: a rusher likes close weapons" );
	Check( RateWeapon( kClassShotgun, 100.0f, Difficulty::Normal, Personality::Rusher ) > RateWeapon( kClassShotgun, 100.0f, Difficulty::Normal, Personality::Careful ), "rate: a rusher likes the shotgun more than a careful bot" );

	Check( ShouldPickUp( kClassPistol, kClassRifle, Difficulty::Normal, Personality::Normal, false ), "pickup: a rifle replaces a pistol" );
	Check( ShouldPickUp( -1, kClassSmg, Difficulty::Normal, Personality::Normal, false ), "pickup: any primary when none is carried" );
	Check( !ShouldPickUp( kClassRifle, kClassRifle, Difficulty::Normal, Personality::Normal, false ), "pickup: the same class is not better" );
	Check( !ShouldPickUp( kClassRifle, kClassSmg, Difficulty::Normal, Personality::Normal, false ) && !ShouldPickUp( kClassRifle, kClassShotgun, Difficulty::Normal, Personality::Normal, false )
		&& !ShouldPickUp( kClassRifle, kClassSniper, Difficulty::Normal, Personality::Normal, false ) && !ShouldPickUp( kClassRifle, kClassMarksman, Difficulty::Normal, Personality::Normal, false ), "pickup: never a worse class than a rifle" );
	Check( ShouldPickUp( kClassSmg, kClassMarksman, Difficulty::Easy, Personality::Normal, false ) && !ShouldPickUp( kClassMarksman, kClassSmg, Difficulty::Easy, Personality::Normal, false ), "pickup: marksman > SMG" );
	Check( ShouldPickUp( kClassShotgun, kClassSmg, Difficulty::Normal, Personality::Normal, false ) && ShouldPickUp( kClassSniper, kClassShotgun, Difficulty::Normal, Personality::Normal, false ), "pickup: SMG > shotgun > sniper (easy / normal)" );
	Check( ShouldPickUp( kClassRifle, kClassSniper, Difficulty::Hard, Personality::Careful, false ) && !ShouldPickUp( kClassRifle, kClassSniper, Difficulty::Easy, Personality::Careful, false ), "pickup: a careful bot of difficulty 2+ ranks the sniper rifle first" );
	Check( !ShouldPickUp( kClassPistol, kClassRifle, Difficulty::Normal, Personality::Normal, true ), "pickup: never while an enemy is known" );
	Check( !ShouldPickUp( kClassRifle, kClassPistol, Difficulty::Normal, Personality::Normal, false ) && !ShouldPickUp( kClassPistol, kClassEquipment, Difficulty::Normal, Personality::Normal, false ) && !ShouldPickUp( kClassPistol, -1, Difficulty::Normal, Personality::Normal, false ) && !ShouldPickUp( kClassPistol, 9, Difficulty::Normal, Personality::Normal, false ), "pickup: a pistol, the C4 and unknown classes are never picked up" );

	// the aim: the bot's error is added on top, never instead of the weapon's
	const DifficultyRow &easy = RowFor( Difficulty::Easy ), &expert = RowFor( Difficulty::Expert );
	Check( Near( AimAccuracy( easy, 0.0f ), easy.aimMin, 0.01f ) && Near( AimAccuracy( easy, 100.0f ), easy.aimMax, 0.01f ), "aim: accuracy runs from the minimum to the maximum with the time on target" );
	Check( AimAccuracy( expert, 0.2f ) > AimAccuracy( easy, 0.2f ), "aim: an expert settles faster and higher than an easy bot" );
	const Vec3 axis = V( 1, 0, 0 );
	const Vec3 d0 = AimDirection( axis, expert, 0.0f, 0.5f, 0.25f );
	Check( fabsf( sqrtf( d0.x * d0.x + d0.y * d0.y + d0.z * d0.z ) - 1.0f ) < 0.001f, "aim: the shot direction is a unit vector" );
	const DifficultyRow perfect = { 0.1f, 300.0f, 100.0f, 100.0f, 1.0f, 0.0f, 80.0f, 1.0f };
	const Vec3 dp = AimDirection( axis, perfect, 1.0f, 0.9f, 0.3f );
	Check( Near( dp.x, 1.0f, 0.001f ) && Near( dp.y, 0.0f, 0.001f ) && Near( dp.z, 0.0f, 0.001f ), "aim: at 100 % accuracy the shot goes straight at the target" );
	const Vec3 dw = AimDirection( axis, easy, 0.0f, 1.0f, 0.0f );
	Check( dw.x < 0.9999f, "aim: an easy bot with no time on target is off the axis" );
}

NodePt NP( float x, float y, float z, bool goal = false, bool camp = false, bool sniper = false, bool usable = true )
{
	NodePt n = { { x, y, z }, goal, camp, sniper, usable, 0 };
	return n;
}

SiteBox SB( float x, float y, float z, float half = 128.0f )
{
	SiteBox b = { { x, y, z }, { x - half, y - half, z - 64.0f }, { x + half, y + half, z + 64.0f } };
	return b;
}

void TestBotMelee( void )
{
	// P15as.4: the knife fight decision. P15cz.8 (G20): DecideMeleeFire decides reach and approach; the slash or stab is tf_bot_melee::DecideMeleeButtons.
	static_assert( sizeof( MeleeFireOutput ) == 2 * sizeof( bool ), "MeleeFireOutput holds attack and approach only: the buttons are DecideMeleeButtons'" );
	MeleeFireInput in = {};
	in.canAim = true; in.inCone = true; in.friendInLine = false; in.frozen = false; in.reach = 48.0f; in.reachDist = 40.0f;
	MeleeFireOutput o = DecideMeleeFire( in );
	Check( o.attack && !o.approach, "melee: in reach, aimed, in the cone -> attack" );
	in.reachDist = 48.0f;
	o = DecideMeleeFire( in );
	Check( o.attack && !o.approach, "melee: exactly at the reach -> attack" );
	in.reachDist = 48.5f;
	o = DecideMeleeFire( in );
	Check( !o.attack && o.approach, "melee: just out of reach -> approach" );
	in.reachDist = 40.0f; in.inCone = false;
	o = DecideMeleeFire( in );
	Check( !o.attack && !o.approach, "melee: in reach but out of the cone -> neither (the bot turns first)" );
	in.inCone = true; in.friendInLine = true;
	o = DecideMeleeFire( in );
	Check( !o.attack && !o.approach, "melee: a friend in line -> no attack" );
	in.friendInLine = false; in.frozen = true;
	o = DecideMeleeFire( in );
	Check( !o.attack && !o.approach, "melee: a frozen round -> neither" );
	in.reachDist = 400.0f;
	o = DecideMeleeFire( in );
	Check( !o.attack && !o.approach, "melee: frozen and far -> neither (no walking during the freeze)" );
	in.frozen = false; in.canAim = false;
	o = DecideMeleeFire( in );
	Check( !o.attack && !o.approach, "melee: cannot aim yet (reaction time) -> neither" );
	in.canAim = true; in.reachDist = NAN;
	o = DecideMeleeFire( in );
	Check( !o.attack && !o.approach, "melee: a NaN reach distance -> neither" );
	Check( kMeleeChaseDirect == 300.0f, "melee: the direct chase distance is 300 u" );

	// WeaponUsable: a gun with no rounds at all is not a weapon while a knife is carried
	Check( !WeaponUsable( kClassRifle, 0, 30, 0, true ), "usable: an empty gun (0 / 0) with a melee weapon carried -> false" );
	Check( WeaponUsable( kClassRifle, 0, 30, 0, false ), "usable: an empty gun without a melee weapon -> true (the existing behaviour)" );
	Check( WeaponUsable( kClassRifle, 0, 30, 60, true ) && WeaponUsable( kClassRifle, 5, 30, 0, true ), "usable: a gun with rounds in the clip or the reserve -> true" );
	Check( WeaponUsable( kClassMelee, 0, 0, 0, true ) && WeaponUsable( kClassPistol, 0, 0, 0, true ), "usable: a melee weapon, and a weapon with no magazine -> true" );

	// ShouldSwitchWeapon
	Check( ShouldSwitchWeapon( kClassRifle, 50.0f, kClassSniper, 65.0f ) && !ShouldSwitchWeapon( kClassRifle, 50.0f, kClassSniper, 64.0f ), "switch: gun to gun keeps the +15 rule" );
	Check( ShouldSwitchWeapon( kClassMelee, -1.0f, kClassPistol, 5.0f ) && ShouldSwitchWeapon( kClassMelee, 0.0f, kClassPistol, 0.0f ), "switch: the knife in hand gives way to any usable gun, rated 5 or 0" );
	Check( !ShouldSwitchWeapon( kClassRifle, 10.0f, kClassMelee, 100.0f ) && !ShouldSwitchWeapon( kClassMelee, 0.0f, kClassMelee, 0.0f ) && !ShouldSwitchWeapon( kClassMelee, 0.0f, -1, 0.0f ), "switch: a gun in hand never goes to the knife by rating; no best -> stay" );
}

// ---- P15cz.8 (G20): a bot slashes and stabs ----
void TestStabStrikeDistance( void )
{
	using namespace tf_bot_melee;
	const tf_melee::Def *k = tf_melee::DefFor( 38 );
	Check( k != nullptr, "stab: the knife row exists" );
	if( !k )
		return;
	Check( Near( StrikeDistance( 5.0f, *k ), k->stabMinReach ) && Near( StrikeDistance( 30.0f, *k ), 30.0f ) && Near( StrikeDistance( 200.0f, *k ), k->stabReach ) && Near( StrikeDistance( NAN, *k ), k->stabReach ),
		"stab: the strike distance is clamped to the blade's reach (NaN -> the full reach)" );
	const float fps = k->stabFps;
	Check( PredictStabDamage( *k, 16.0f, fps ) == 40 && PredictStabDamage( *k, 24.0f, fps ) == 50 && PredictStabDamage( *k, 32.0f, fps ) == 60 && PredictStabDamage( *k, 40.0f, fps ) == 70 && PredictStabDamage( *k, 48.0f, fps ) == 80,
		"stab: the knife's predicted damage at 16 / 24 / 32 / 40 / 48 u is 40 / 50 / 60 / 70 / 80" );
	tf_melee::Def nem = *k;
	nem.stabMaxDamage *= 2.0f;
	Check( PredictStabDamage( nem, 48.0f, fps ) == 160, "stab: the nemesis hand (x 2) predicts 160 at full reach" );
	Check( !strcmp( StabWhyName( StabWhy::Kills ), "kills" ) && !strcmp( StabWhyName( StabWhy::TooHealthy ), "too-healthy" ) && !strcmp( StabWhyName( StabWhy::Infects ), "infects" )
		&& !strcmp( StabWhyName( StabWhy::Shield ), "shield" ) && !strcmp( StabWhyName( StabWhy::NoDamage ), "no-damage" ) && !strcmp( StabWhyName( (StabWhy)99 ), "" ), "stab: the why names" );
}

void TestJudgeStab( void )
{
	using namespace tf_bot_melee;
	using tf_loadout_choice::ArmorKind;
	OneHitIn in = {};
	in.stabDamage = 80; in.botVsHuman = true; in.rearMult = 1.0f; in.health = 96.0f; in.armour = 0.0f; in.armourKind = ArmorKind::None; in.takesDamage = true;
	OneHitOut o = JudgeStab( in );
	Check( o.stab && o.why == StabWhy::Kills && Near( o.healthDamage, 96.0f ), "judge: a bot's 80 x 1.2 = 96 kills a 96 HP human" );
	in.health = 97.0f;
	o = JudgeStab( in );
	Check( !o.stab && o.why == StabWhy::TooHealthy, "judge: one point too healthy (97 HP) -> slash" );
	in.botVsHuman = false; in.health = 80.0f;
	Check( JudgeStab( in ).stab, "judge: a bot against a bot: 80 kills 80" );
	in.health = 81.0f;
	Check( !JudgeStab( in ).stab, "judge: a bot against a bot: 80 does not kill 81" );
	in.botVsHuman = true; in.armour = 100.0f; in.armourKind = ArmorKind::Kevlar; in.health = 86.0f;
	o = JudgeStab( in );
	Check( o.stab && Near( floorf( o.healthDamage ), 86.0f ), "judge: Kevlar: 96 x 0.9 = 86.4 kills 86" );
	in.health = 87.0f;
	Check( !JudgeStab( in ).stab, "judge: Kevlar: 86.4 does not kill 87" );
	in.armourKind = ArmorKind::KevlarHelmet; in.health = 86.0f;
	Check( JudgeStab( in ).stab, "judge: Kevlar + Helmet the same (generic group)" );
	in.armourKind = ArmorKind::Kevlar; in.armour = 2.0f; in.health = 90.0f;
	o = JudgeStab( in );
	Check( o.healthDamage > 90.0f && o.stab, "judge: 2 points of armour run out: the health share rises (96 - 2 x 0.45.. > 90)" );
	in.botVsHuman = true; in.rearMult = 1.5f; in.armour = 100.0f; in.health = 100.0f;
	Check( JudgeStab( in ).stab, "judge: a ghost from behind: 144 x 0.9 = 129.6 kills 100 HP + Kevlar" );
	in.rearMult = 1.0f;
	Check( !JudgeStab( in ).stab, "judge: the same from the front (96 x 0.9) does not" );
	in.stabDamage = 160; in.rearMult = 1.0f;
	o = JudgeStab( in );
	Check( o.stab && o.healthDamage > 172.0f && o.healthDamage < 173.0f, "judge: the nemesis: 160 x 1.2 x 0.9 = 172.8 kills 100 HP + Kevlar" );
	in.stabDamage = 80; in.health = 1.0f; in.infects = true;
	o = JudgeStab( in );
	Check( !o.stab && o.why == StabWhy::Infects, "judge: an infecting hit keeps the slash, even on 1 HP" );
	in.infects = false; in.armour = 0.0f; in.shieldCrossed = true; in.shieldReduction = 200.0f; in.health = 1.0f;
	o = JudgeStab( in );
	Check( !o.stab && o.why == StabWhy::Shield, "judge: a shield that stops it all -> shield, no stab" );
	in.shieldReduction = 30.0f; in.health = 66.0f;
	Check( JudgeStab( in ).stab, "judge: a partial shield counts: 96 - 30 = 66 kills 66" );
	in.health = 67.0f;
	o = JudgeStab( in );
	Check( !o.stab && o.why == StabWhy::Shield, "judge: a partial shield that leaves too much -> slash (why shield)" );
	in.shieldCrossed = false; in.takesDamage = false; in.health = 1.0f;
	o = JudgeStab( in );
	Check( !o.stab && o.why == StabWhy::NoDamage, "judge: a target that takes no damage -> no-damage" );
	in.takesDamage = true; in.botVsHuman = false; in.health = 100.0f;
	Check( !JudgeStab( in ).stab, "judge: a hostage (100 HP, no armour, no bonus) is too healthy" );
	in.health = 80.0f;
	Check( JudgeStab( in ).stab, "judge: a hostage at 80 HP dies to the stab" );
	in.health = NAN;
	o = JudgeStab( in );
	Check( !o.stab && o.why == StabWhy::TooHealthy, "judge: NaN health -> no stab" );
	in.health = 50.0f; in.rearMult = NAN;
	Check( !JudgeStab( in ).stab, "judge: NaN multiplier -> no stab" );
	in.rearMult = 1.0f; in.health = 0.0f;
	Check( !JudgeStab( in ).stab && JudgeStab( in ).why == StabWhy::NoDamage, "judge: a dead target (0 HP) -> no-damage" );
	in.health = 50.0f; in.armour = 10.0f; in.armourKind = ArmorKind::None;
	Check( JudgeStab( in ).stab, "judge: armour with kind None counts as Kevlar" );
}

// P15cz.4 (G18, D-GG6): the knife-stage rush target and strafe
void TestPickRushTarget( void )
{
	using namespace tf_bot;
	const float nan = NAN;
	RushCand c[4] = { { 5, 900.0f, 300.0f, true }, { 3, 400.0f, 500.0f, true }, { 7, 99999.0f, 100.0f, false }, { 2, 400.0f, 450.0f, true } };
	Check( PickRushTarget( c, 4 ) == 2, "rush: the nearest reachable by route wins over a nearer unreachable; a tie takes the lower ent" );
	c[1].reachable = false; c[3].reachable = false; c[0].reachable = false;
	Check( PickRushTarget( c, 4 ) == 7, "rush: none reachable -> the nearest by straight line" );
	RushCand d[2] = { { 4, nan, 200.0f, true }, { 6, 800.0f, 100.0f, true } };
	Check( PickRushTarget( d, 2 ) == 6, "rush: a NaN route is unreachable" );
	RushCand e[2] = { { 4, nan, nan, false }, { 6, nan, 90.0f, false } };
	Check( PickRushTarget( e, 2 ) == 6, "rush: a NaN straight distance is never the nearest" );
	Check( PickRushTarget( e, 0 ) == -1 && PickRushTarget( nullptr, 3 ) == -1, "rush: n == 0 or no list -> -1" );
	RushCand f[1] = { { 9, nan, nan, true } };
	Check( PickRushTarget( f, 1 ) == -1, "rush: every distance NaN -> -1" );
	RushCand g[2] = { { 8, 500.0f, 500.0f, true }, { 3, 500.0f, 500.0f, true } };
	Check( PickRushTarget( g, 2 ) == 3, "rush: an exact tie by route -> the lower ent" );
}

void TestRushStrafe( void )
{
	using namespace tf_bot;
	Check( RushStrafe( 301.0f, 1.0f, 0 ) == 0.0f && RushStrafe( 60.0f, 1.0f, 0 ) == 0.0f && RushStrafe( 10.0f, 1.0f, 0 ) == 0.0f, "strafe: 0 beyond 300 u and inside 60 u" );
	const float a = RushStrafe( 200.0f, 1.0f, 0 ), b = RushStrafe( 200.0f, 1.0f + kRushStrafePeriodS, 0 );
	Check(( a == 1.0f || a == -1.0f ) && b == -a, "strafe: alternates sign across one period" );
	Check( RushStrafe( 200.0f, 1.0f, 0 ) == -RushStrafe( 200.0f, 1.0f, 1 ), "strafe: two seeds differ in phase" );
	Check( RushStrafe( 300.0f, 2.0f, 2 ) != 0.0f && RushStrafe( 60.1f, 2.0f, 2 ) != 0.0f, "strafe: the band is ( 60, 300 ]" );
	Check( RushStrafe( NAN, 1.0f, 0 ) == 0.0f && RushStrafe( 200.0f, NAN, 0 ) == 0.0f, "strafe: NaN -> 0" );
	Check( RushStrafe( 200.0f, 1.0f, -3 ) != 0.0f, "strafe: a negative seed is fine" );
}

void TestDecideMeleeButtons( void )
{
	using namespace tf_bot_melee;
	using tf_melee::State;
	ButtonsIn in = {};
	in.fire.attack = true; in.fire.approach = false;
	in.canAim = true; in.inCone = true; in.friendInLine = false; in.frozen = false;
	in.state = State::Idle; in.attack2Latched = false; in.stabKills = true; in.stabAllowed = true;
	in.reachDist = 40.0f; in.stabReach = 48.0f; in.holdFor = 0.0f; in.targetGone = false;
	ButtonsOut o = DecideMeleeButtons( in );
	Check( o.attack2 && !o.attack && o.step == Step::Windup, "buttons: Idle + stab kills in reach -> attack2 (the wind-up), never attack" );
	in.reachDist = 68.0f; in.fire.attack = false; in.fire.approach = true;
	o = DecideMeleeButtons( in );
	Check( o.attack2 && !o.attack, "buttons: 20 u beyond the reach, in the cone -> the wind-up starts while it closes" );
	in.reachDist = 78.0f;
	o = DecideMeleeButtons( in );
	Check( !o.attack2 && !o.attack && o.step == Step::None, "buttons: 30 u beyond -> the slash rule (approach, no button)" );
	in.reachDist = 40.0f; in.fire.attack = true; in.fire.approach = false; in.stabKills = false;
	o = DecideMeleeButtons( in );
	Check( o.attack && !o.attack2 && o.step == Step::Slash, "buttons: no stab kills -> the slash (AC3)" );
	in.stabKills = true; in.attack2Latched = true;
	o = DecideMeleeButtons( in );
	Check( o.attack && !o.attack2, "buttons: latched -> the slash rule" );
	in.attack2Latched = false; in.stabAllowed = false;
	o = DecideMeleeButtons( in );
	Check( o.attack && !o.attack2, "buttons: stab not allowed (tf_dev_bot_stab 0) -> the slash whatever the judgement" );
	in.stabAllowed = true; in.friendInLine = true; in.fire.attack = false;
	o = DecideMeleeButtons( in );
	Check( !o.attack && !o.attack2, "buttons: a friend in line -> no stab start" );
	in.friendInLine = false; in.inCone = false;
	o = DecideMeleeButtons( in );
	Check( !o.attack && !o.attack2, "buttons: out of the cone -> no stab start" );
	in.inCone = true; in.canAim = false;
	o = DecideMeleeButtons( in );
	Check( !o.attack2, "buttons: cannot aim yet -> no stab start" );
	in.canAim = true; in.frozen = true; in.fire.attack = true;
	o = DecideMeleeButtons( in );
	Check( !o.attack && !o.attack2, "buttons: frozen -> nothing" );
	in.frozen = false;
	in.state = State::Windup; in.reachDist = 200.0f; in.stabKills = false;
	o = DecideMeleeButtons( in );
	Check( o.attack2 && !o.attack && o.step == Step::Windup, "buttons: the wind-up keeps attack2 held even when the target left reach (no cancel)" );
	in.state = State::Hold; in.reachDist = 30.0f; in.holdFor = 0.1f;
	o = DecideMeleeButtons( in );
	Check( !o.attack && !o.attack2 && o.step == Step::Release, "buttons: Hold + in reach -> release" );
	in.reachDist = 90.0f; in.holdFor = 0.2f;
	o = DecideMeleeButtons( in );
	Check( o.attack2 && o.step == Step::Hold, "buttons: Hold out of reach 0.2 s -> keep holding" );
	in.holdFor = 0.5f;
	o = DecideMeleeButtons( in );
	Check( !o.attack2 && o.step == Step::HoldTimeout, "buttons: Hold 0.5 s -> the timeout releases" );
	in.holdFor = 0.1f; in.targetGone = true;
	o = DecideMeleeButtons( in );
	Check( !o.attack2 && o.step == Step::GiveUp, "buttons: target gone -> release" );
	in.targetGone = false; in.reachDist = 161.0f;
	o = DecideMeleeButtons( in );
	Check( !o.attack2 && o.step == Step::GiveUp, "buttons: beyond 160 u -> give up" );
	in.reachDist = 30.0f; in.friendInLine = true; in.holdFor = 1.0f;
	o = DecideMeleeButtons( in );
	Check( o.attack2 && o.step == Step::FriendWait, "buttons: Hold + a friend in line -> keep the hold (friend-wait)" );
	in.holdFor = 1.5f;
	o = DecideMeleeButtons( in );
	Check( !o.attack2 && o.step == Step::HoldTimeout, "buttons: the friend wait ends at 1.5 s" );
	in.state = State::Reverse;
	o = DecideMeleeButtons( in );
	Check( !o.attack && !o.attack2 && o.step == Step::Busy, "buttons: Reverse -> no button" );
	in.state = State::Thrust;
	o = DecideMeleeButtons( in );
	Check( !o.attack && !o.attack2 && o.step == Step::Busy, "buttons: Thrust -> no button" );
	in.state = State::Hold; in.friendInLine = false; in.reachDist = 30.0f; in.holdFor = 0.1f; in.releaseKills = false;
	o = DecideMeleeButtons( in );
	Check( o.attack2 && o.step == Step::Hold, "buttons: Hold in reach but a release now would not kill -> keep the hold" );
	in.holdFor = 0.5f;
	o = DecideMeleeButtons( in );
	Check( !o.attack2 && o.step == Step::HoldTimeout, "buttons: ... until the hold timeout, then the release" );
	in.releaseKills = true;
	Check( Near( StabSpacing( true, 30.0f, 48.0f, 150.0f, 100.0f ), -90.0f ) && Near( StabSpacing( true, 44.0f, 48.0f, 150.0f, 100.0f ), 0.0f ) && Near( StabSpacing( true, 70.0f, 48.0f, 150.0f, 100.0f ), 100.0f )
		&& Near( StabSpacing( false, 30.0f, 48.0f, 150.0f, 100.0f ), 100.0f ) && Near( StabSpacing( true, NAN, 48.0f, 150.0f, 100.0f ), 100.0f ), "spacing: a running stab backs off inside 40 u, holds 40-48 u, leaves the approach beyond; no stab / NaN -> unchanged" );
	// never both together, over a grid
	bool both = false;
	const State states[5] = { State::Idle, State::Windup, State::Hold, State::Reverse, State::Thrust };
	for( int st = 0; st < 5; st++ )
		for( int bits = 0; bits < 256; bits++ )
			for( int d = 0; d < 4; d++ )
			{
				ButtonsIn g = {};
				g.state = states[st];
				g.fire.attack = ( bits & 1 ) != 0; g.canAim = ( bits & 2 ) != 0; g.inCone = ( bits & 4 ) != 0; g.friendInLine = ( bits & 8 ) != 0;
				g.frozen = ( bits & 16 ) != 0; g.attack2Latched = ( bits & 32 ) != 0; g.stabKills = ( bits & 64 ) != 0; g.targetGone = ( bits & 128 ) != 0;
				g.stabAllowed = true; g.stabReach = 48.0f; g.reachDist = d == 0 ? 20.0f : d == 1 ? 60.0f : d == 2 ? 100.0f : 300.0f; g.holdFor = d * 0.4f;
				const ButtonsOut r = DecideMeleeButtons( g );
				if( r.attack && r.attack2 )
					both = true;
			}
	Check( !both, "buttons: never attack and attack2 together (grid of 5 x 256 x 4 inputs)" );
	Check( !strcmp( StepName( Step::Windup ), "windup" ) && !strcmp( StepName( Step::GiveUp ), "give-up" ) && !strcmp( StepName( (Step)99 ), "" ), "buttons: the step names" );
}

void TestBotSites( void )
{
	SiteBox sites[2] = { SB( 0, 0, 0 ), SB( 2000, 0, 0 ) };
	NodePt nodes[8] = { NP( 10, 10, 0, true ), NP( 100, 0, 0, true ), NP( 2000, 50, 0, true ), NP( 4000, 0, 0, true ), NP( 300, 0, 0 ), NP( 2050, 0, 0 ), NP( 9000, 0, 0 ), NP( 0, 0, 0, false, true ) };
	SiteNodes out[2];
	int ign[4];
	int n = ClassifySites( sites, 2, nodes, 8, out, ign, 4, false );
	Check( out[0].count == 2 && out[0].source == SiteSource::Pwf && out[1].count == 1 && out[1].source == SiteSource::Pwf, "sites: goal waypoints inside a site belong to it (source pwf)" );
	Check( n == 1 && ign[0] == 3, "sites: a goal waypoint that matches no site is ignored and listed" );
	NodePt nearTo[1] = { NP( 300, 0, 100, true ) };
	SiteBox one[1] = { SB( 0, 0, 0, 50.0f ) };
	SiteNodes o1[1];
	ClassifySites( one, 1, nearTo, 1, o1, ign, 4, false );
	Check( o1[0].count == 1 && o1[0].source == SiteSource::Pwf, "sites: a goal within 384 u of the centre belongs to the site" );
	NodePt far1[1] = { NP( 390, 0, 0, true ) };
	n = ClassifySites( one, 1, far1, 1, o1, ign, 4, false );
	Check( n == 1 && o1[0].count == 0 || o1[0].source == SiteSource::None || o1[0].source == SiteSource::Derived, "sites: a goal beyond 384 u is not taken" );
	// derived: no goal flags
	NodePt noGoal[3] = { NP( 10, 0, 0 ), NP( 20, 20, 0 ), NP( 5000, 0, 0 ) };
	ClassifySites( one, 1, noGoal, 3, o1, ign, 4, false );
	Check( o1[0].count == 2 && o1[0].source == SiteSource::Derived && !o1[0].straight, "sites: no goal -> the usable nodes inside the box (derived)" );
	NodePt nearOnly[2] = { NP( 300, 0, 0 ), NP( 700, 0, 0 ) };
	ClassifySites( one, 1, nearOnly, 2, o1, ign, 4, false );
	Check( o1[0].count == 1 && o1[0].nodes[0] == 0 && o1[0].source == SiteSource::Derived && o1[0].straight, "sites: none inside -> the nearest within 512 u and a straight last step" );
	NodePt unusable[1] = { NP( 10, 0, 0, false, false, false, false ) };
	ClassifySites( one, 1, unusable, 1, o1, ign, 4, false );
	Check( o1[0].count == 0 && o1[0].source == SiteSource::None, "sites: an unreachable node never counts; no node at all -> none" );
	NodePt tooFar[1] = { NP( 600, 0, 0 ) };
	ClassifySites( one, 1, tooFar, 1, o1, ign, 4, false );
	Check( o1[0].count == 0, "sites: a node beyond 512 u is not derived" );
	ClassifySites( sites, 2, nodes, 8, out, ign, 4, true );
	Check( out[0].source == SiteSource::Derived && out[1].source == SiteSource::Derived, "sites: ignoreGoals (the test switch) derives every site" );
	Check( ClassifySites( nullptr, 2, nodes, 8, out, ign, 4, false ) == 0 && ClassifySites( sites, 0, nodes, 8, out, ign, 4, false ) == 0, "sites: no sites or null -> nothing" );
	char nm[8];
	SiteName( 0, nullptr, nm );
	Check( !strcmp( nm, "A" ), "sites: the first site without a label is A" );
	SiteName( 2, "", nm );
	Check( !strcmp( nm, "C" ), "sites: an empty label falls back to the letter" );
	SiteName( 1, "Mid", nm );
	Check( !strcmp( nm, "Mid" ), "sites: the label key wins" );
	SiteName( 30, nullptr, nm );
	Check( !strcmp( nm, "S30" ), "sites: beyond Z the name is S<n>" );
	Check( InBox( sites[0], V( 0, 0, 0 )) && !InBox( sites[0], V( 500, 0, 0 )), "sites: InBox" );
	// camp candidates
	NodePt cn[4] = { NP( 0, 0, 0, false, true ), NP( 10, 0, 0 ), NP( 20, 0, 0, false, false, true ), NP( 30, 0, 0, false, true, false, false ) };
	float pd[4] = { 500, 100, 1100, 100 };
	bool lc[4] = { true, true, true, true };
	int out2[4];
	int k = CampCandidates( cn, pd, lc, 4, V( 0, 0, 0 ), out2, 4 );
	Check( k == 1 && out2[0] == 0, "camp: camp / sniper nodes within 1024 u of path distance, usable only" );
	NodePt cn2[3] = { NP( 300, 0, 0 ), NP( 100, 0, 0 ), NP( 2000, 0, 0 ) };
	float pd2[3] = { 300, 100, 2000 };
	bool lc2[3] = { true, true, true };
	k = CampCandidates( cn2, pd2, lc2, 3, V( 0, 0, 0 ), out2, 4 );
	Check( k == 1 && out2[0] == 0, "camp: none flagged -> usable nodes 256..1024 u from the centre with a clear line" );
	lc2[0] = false;
	Check( CampCandidates( cn2, pd2, lc2, 3, V( 0, 0, 0 ), out2, 4 ) == 0 && CampCandidates( nullptr, pd2, lc2, 3, V( 0, 0, 0 ), out2, 4 ) == 0, "camp: no line -> none; null -> 0" );
}

void TestBotGoalsMission( void )
{
	const float d[3] = { 900.0f, 300.0f, 600.0f };
	float w[3];
	PickAttackSite( d, 3, Personality::Normal, nullptr, nullptr, 0.5f, w );
	Check( Near( w[0] + w[1] + w[2], 1.0f ) && w[1] > w[2] && w[1] > w[0] && Near( w[0], 0.3f ) && Near( w[2], 0.3f ) && Near( w[1], 0.4f ), "goals: weights follow 1 / path distance (nearest highest), sum 1, floor 30 %" );
	const float two[2] = { 300.0f, 3000.0f };
	float w2[2];
	PickAttackSite( two, 2, Personality::Normal, nullptr, nullptr, 0.5f, w2 );
	Check( Near( w2[0], 0.7f ) && Near( w2[1], 0.3f ), "goals: a far site keeps 30 % (a 10x distance would give 9 %)" );
	int count0 = 0, count1 = 0;
	for( int i = 0; i < 1000; i++ )
	{
		const int pick = PickAttackSite( two, 2, Personality::Normal, nullptr, nullptr, ( i + 0.5f ) / 1000.0f );
		if( pick == 0 ) count0++; else if( pick == 1 ) count1++;
	}
	Check( count0 > 0 && count1 > 0 && count1 >= 290 && count1 <= 310, "goals: over 1000 seeded rolls both sites are picked (the far one about 30 %)" );
	float wr[2];
	PickAttackSite( two, 2, Personality::Rusher, nullptr, nullptr, 0.5f, wr );
	Check( wr[0] > 0.7f - 0.001f && wr[1] >= 0.3f - 0.001f && wr[1] <= 0.3f + 0.001f, "goals: a Rusher doubles the nearest site (still 30 % for the other)" );
	const float near2[2] = { 500.0f, 500.0f };
	const int sf[2] = { 3, 1 };
	float wc[2];
	PickAttackSite( near2, 2, Personality::Careful, sf, nullptr, 0.5f, wc );
	Check( wc[1] > wc[0] && Near( wc[0] + wc[1], 1.0f ), "goals: a Careful bot doubles the site with fewer living Special Force" );
	const int same[2] = { 2, 2 };
	PickAttackSite( near2, 2, Personality::Careful, same, nullptr, 0.5f, wc );
	Check( Near( wc[0], 0.5f ) && Near( wc[1], 0.5f ), "goals: a Careful bot with equal Special Force on both keeps the weights" );
	const int rec[2] = { 0, -1 };
	float wh[2];
	PickAttackSite( near2, 2, Personality::Normal, nullptr, rec, 0.5f, wh );
	Check( wh[1] > wh[0] && Near( wh[0], 1.0f / 3.0f ) , "goals: a site planted at in the last two rounds counts half" );
	const int rec2[2] = { 1, 0 };
	PickAttackSite( near2, 2, Personality::Normal, nullptr, rec2, 0.5f, wh );
	Check( Near( wh[0], 0.5f ) && Near( wh[1], 0.5f ), "goals: both sites recent -> equal again" );
	const float partly[3] = { -1.0f, -1.0f, 50.0f };
	Check( PickAttackSite( partly, 3, Personality::Careful, nullptr, nullptr, 0.1f ) == 2 && PickAttackSite( partly, 3, Personality::Rusher, nullptr, nullptr, 0.1f ) == 2, "goals: unreachable sites are skipped" );
	const float none[2] = { -1.0f, -1.0f };
	Check( PickAttackSite( none, 2, Personality::Normal, nullptr, nullptr, 0.5f ) == -1 && PickAttackSite( nullptr, 2, Personality::Normal, nullptr, nullptr, 0.5f ) == -1 && PickAttackSite( d, 0, Personality::Normal, nullptr, nullptr, 0.5f ) == -1, "goals: no reachable site -> -1" );
	Check( PickAttackSite( d, 3, Personality::Normal, nullptr, nullptr, NAN ) >= 0 && PickAttackSite( d, 3, Personality::Normal, nullptr, nullptr, 7.0f ) >= 0, "goals: a NaN or too large roll is safe" );

	Candidate c[5] = { { 10, 100, true, false, false, false, false, true }, { 11, 100, true, false, true, false, false, true }, { 12, 100, true, false, false, true, false, true },
		{ 13, 100, false, true, false, false, false, true }, { 14, 100, true, false, false, false, true, true } };
	bool seen[20] = {};
	for( int i = 0; i < 20; i++ )
		seen[PickDefendNode( c, 5, Team::SpecialForce, false, i / 20.0f )] = true;
	Check( seen[10] && seen[12] && !seen[11] && !seen[13] && !seen[14], "goals: an SF defender never takes a Terrorist-only node, a used node or an unscoped sniper node" );
	memset( seen, 0, sizeof( seen ));
	for( int i = 0; i < 20; i++ )
		seen[PickCampNode( c, 5, Team::Rebel, false, i / 20.0f )] = true;
	Check( seen[10] && seen[11] && !seen[12], "goals: a Rebel camp is never a Counter-only node" );
	int sn = PickDefendNode( c, 5, Team::SpecialForce, true, 0.99f );
	Check( sn == 10 || sn == 12, "goals: camp-flagged nodes come first even for a scoped bot" );
	Candidate onlySniper[1] = { { 20, 100, false, true, false, false, false, true } };
	Check( PickDefendNode( onlySniper, 1, Team::SpecialForce, false, 0.5f ) == -1 && PickDefendNode( onlySniper, 1, Team::SpecialForce, true, 0.5f ) == 20, "goals: sniper nodes only with a scoped weapon" );
	Candidate noLine[2] = { { 30, 100, true, false, false, false, false, false }, { 31, 100, true, false, false, false, false, false } };
	Check( PickDefendNode( noLine, 2, Team::SpecialForce, false, 0.0f ) == 30, "goals: with no clear line any eligible node is taken" );
	Candidate mixed[2] = { { 40, 100, true, false, false, false, false, false }, { 41, 100, true, false, false, false, false, true } };
	Check( PickDefendNode( mixed, 2, Team::SpecialForce, false, 0.0f ) == 41 && PickCampNode( mixed, 2, Team::SpecialForce, false, 0.0f ) == 40, "goals: PickDefendNode wants the line, PickCampNode does not" );
	Check( PickDefendNode( nullptr, 3, Team::Rebel, false, 0.0f ) == -1 && PickDefendNode( c, 0, Team::Rebel, false, 0.0f ) == -1, "goals: no candidates -> -1" );

	const float sd[3] = { 500.0f, 200.0f, 900.0f };
	Check( PickSearchSite( sd, 3, 0 ) == 1, "goals: the nearest site is searched first" );
	Check( PickSearchSite( sd, 3, 1u << 1 ) == 0, "goals: a searched site is skipped" );
	Check( PickSearchSite( sd, 3, 7 ) == 1, "goals: all searched -> start over at the nearest" );
	const float sr[3] = { -1.0f, 300.0f, -1.0f };
	Check( PickSearchSite( sr, 3, 2 ) == 1 && PickSearchSite( nullptr, 3, 0 ) == -1 && PickSearchSite( sr, 0, 0 ) == -1, "goals: unreachable sites are skipped; null -> -1" );
	Check( PickRoamTactic( Personality::Rusher, 0.9f, 0, 0, 0 ) == 3 && PickRoamTactic( Personality::Rusher, 0.3f, 0, 0, 0 ) == 2 && PickRoamTactic( Personality::Careful, 0.5f, 0, 0, 0 ) == 1
		&& PickRoamTactic( Personality::Careful, 0.1f, 0, 0, 0 ) == 0 && PickRoamTactic( Personality::Normal, 0.99f, 0, 0, 0 ) == 3 && PickRoamTactic( Personality::Normal, NAN, 0, 0, 0 ) == 0, "goals: roam tactics by personality" );
}

MissionFacts LiveFacts( int bombState = 0, float roundLeft = 100.0f, float bombLeft = 0.0f )
{
	MissionFacts f = { true, Phase::Live, 1, roundLeft, bombState, bombLeft };
	return f;
}

SelfState Rebel( bool carries = false, bool inZone = false )
{
	SelfState s = { Team::Rebel, true, carries, inZone, false, 0.0f, Personality::Normal, -1, 0.0f, false };
	return s;
}

SelfState Sf( int defend = 0 )
{
	SelfState s = { Team::SpecialForce, true, false, false, false, 0.0f, Personality::Normal, defend, 0.0f, false };
	return s;
}

TeamState Ts( void )
{
	TeamState t = { 2, 1, false, false, false, false, 5.0f };
	return t;
}

void TestBotMissionRebel( void )
{
	const TeamState t = Ts();
	Order o = Decide( LiveFacts(), Rebel( true, false ), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Carry && o.task == TaskId::MoveToPosition && o.site == 1 && o.wantC4 && !o.pressAttack, "rebel R1: the carrier outside the zone walks to the plan site" );
	o = Decide( LiveFacts(), Rebel( true, true ), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Carry && o.task == TaskId::PlantBomb && o.pressAttack && o.wantC4, "rebel R1: inside the zone the carrier plants (select the C4, hold attack)" );
	SelfState runner = Rebel( true, false );
	o = Decide( LiveFacts(), runner, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.task == TaskId::MoveToPosition && Near( o.desire, kCarryRunDesire ), "rebel R1: no enemy in view: the carrier runs above FightEnemy" );
	runner.enemySeen = true;
	runner.enemyDist = 1200.0f;
	o = Decide( LiveFacts(), runner, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.task == TaskId::MoveToPosition && Near( o.desire, kCarryRunDesire ), "rebel R1: an enemy beyond 800 u does not stop the carrier" );
	runner.enemyDist = 500.0f;
	o = Decide( LiveFacts(), runner, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.task == TaskId::MoveToPosition && Near( o.desire, 0.0f ), "rebel R1: an enemy within 800 u is fought (default MoveToPosition desire, under FightEnemy)" );
	SelfState fighter = Rebel( true, true );
	fighter.enemySeen = true;
	fighter.enemyDist = 500.0f;
	o = Decide( LiveFacts(), fighter, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.task == TaskId::PlantBomb && Near( o.desire, kPlantDesireLowered ), "rebel R1: a SEEN enemy within 600 u lowers the plant below FightEnemy (fight, then resume)" );
	fighter.arming = true;
	fighter.plantLeft = 0.5f;
	o = Decide( LiveFacts(), fighter, t, BombKind::None, false, 0.0f, 10.0f );
	Check( Near( o.desire, 0.0f ), "rebel R1: a plant that finishes in under a second keeps its full desire" );
	fighter.enemyDist = 700.0f;
	fighter.arming = false;
	o = Decide( LiveFacts(), fighter, t, BombKind::None, false, 0.0f, 10.0f );
	Check( Near( o.desire, 0.0f ), "rebel R1 commit: inside the zone an enemy seen beyond 600 u does not stop the plant" );
	fighter.enemySeen = false;
	o = Decide( LiveFacts(), fighter, t, BombKind::None, false, 0.0f, 10.0f );
	Check( Near( o.desire, 0.0f ), "rebel R1 commit: an enemy that is only known (not seen) never stops the plant" );
	fighter.hit = true;
	o = Decide( LiveFacts(), fighter, t, BombKind::None, false, 0.0f, 10.0f );
	Check( Near( o.desire, kPlantDesireLowered ), "rebel R1 commit: a hit carrier fights first" );
	fighter.arming = true;
	fighter.plantLeft = 0.5f;
	o = Decide( LiveFacts(), fighter, t, BombKind::None, false, 0.0f, 10.0f );
	Check( Near( o.desire, 0.0f ), "rebel R1 commit: a hit carrier whose plant ends in under a second plants on" );
	Check( ReplanOnDefenders( 3, 1 ) && ReplanOnDefenders( 2, 0 ) && !ReplanOnDefenders( 2, 1 ) && !ReplanOnDefenders( 0, 0 ), "rebel R1: the plan moves when 2+ more Special Force stand at the planned site" );
	Check( RelocateAfterAborts( 3 ) && RelocateAfterAborts( 5 ) && !RelocateAfterAborts( 2 ) && !RelocateAfterAborts( 0 ), "rebel R1: three aborted plants -> another node of the site" );
	o = Decide( LiveFacts( 0, 30.0f ), Rebel( true, false ), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Rush && o.task == TaskId::MoveToPosition, "rebel rush: under 40 s the carrier hurries (Rush)" );
	o = Decide( LiveFacts( 0, 30.0f ), Rebel( true, true ), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Rush && o.task == TaskId::PlantBomb, "rebel rush: and plants at once inside any zone" );
	o = Decide( LiveFacts( 0, 30.0f ), Rebel(), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::None, "rebel rush: the escort stops under 40 s" );
	TeamState drop = t;
	drop.c4Dropped = true;
	drop.iAmFetcher = true;
	o = Decide( LiveFacts(), Rebel(), drop, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Fetch && o.task == TaskId::PickupItem && o.wantC4, "rebel R2: the nearest Rebel fetches a dropped C4" );
	drop.iAmFetcher = false;
	o = Decide( LiveFacts(), Rebel(), drop, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Escort, "rebel R2: the others escort" );
	o = Decide( LiveFacts(), Rebel(), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Escort && o.task == TaskId::MoveToPosition && o.site == 1 && !o.wantC4, "rebel R3: escort toward the plan site" );
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Rebel(), t, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Guard && o.task == TaskId::Camp, "rebel R4: guard the planted bomb" );
	o = Decide( LiveFacts( 1, 100.0f, 9.0f ), Rebel(), t, BombKind::Planted, true, 9.0f, 10.0f );
	Check( o.role == Role::Escape && o.task == TaskId::EscapeFromBomb, "rebel R5: escape when the bomb left is at or under the escape time" );
	o = Decide( LiveFacts( 1, 100.0f, 10.0f ), Rebel(), t, BombKind::Planted, true, 10.0f, 10.0f );
	Check( o.role == Role::Escape, "rebel R5: the edge (10 <= 10) escapes" );
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Rebel( true ), t, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Guard && !o.wantC4, "rebel: after the plant the carrier guards too (nobody picks anything up)" );

	MissionFacts f = LiveFacts();
	f.phase = Phase::Freeze;
	Check( Decide( f, Rebel( true, true ), t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "rebel: no mission task in Freeze" );
	f.phase = Phase::Ended;
	Check( Decide( f, Rebel( true, true ), t, BombKind::None, false, 0.0f, 10.0f ).task == TaskId::Normal, "rebel: no mission task after the round ended" );
	f.phase = Phase::Idle;
	Check( Decide( f, Rebel( true, true ), t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "rebel: no mission task in Idle" );
	f = LiveFacts();
	f.hasMission = false;
	Check( Decide( f, Rebel( true, true ), t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "rebel: classic (no mission) -> nothing" );
	TeamState nosite = t;
	nosite.sites = 0;
	Check( Decide( LiveFacts(), Rebel( true, true ), nosite, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "rebel: no usable site -> classic behaviour" );
	SelfState dead = Rebel( true, true );
	dead.alive = false;
	Check( Decide( LiveFacts(), dead, t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "rebel: the dead do nothing" );
	Check( Decide( LiveFacts( 2 ), Rebel( true, true ), t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None && Decide( LiveFacts( 3 ), Rebel(), t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "rebel: defused or blown -> nothing more this round" );
	SelfState unk = Rebel();
	unk.team = Team::None;
	Check( Decide( LiveFacts(), unk, t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "mission: a player without a team does nothing" );

	// the helpers
	Check( ShouldFetch( 100.0f, -1.0f, false ) && !ShouldFetch( -1.0f, 100.0f, false ) && ShouldFetch( 100.0f, 100.0f, false ) && !ShouldFetch( 120.0f, 100.0f, false ), "fetch: the nearest fetches (an equal distance too)" );
	Check( ShouldFetch( 120.0f, 100.0f, true ) && !ShouldFetch( 120.0f, 80.0f, true ) && ShouldFetch( 100.0f, 75.0f, true ), "fetch: hysteresis 25 % (a fetcher keeps it until another is nearer by 25 %)" );
	Check( ShouldReplan( 1000.0f, 690.0f ) && !ShouldReplan( 1000.0f, 710.0f ) && !ShouldReplan( -1.0f, 10.0f ) && !ShouldReplan( 10.0f, -1.0f ), "plan: re-pick only when the other site is nearer by 30 %" );
	Check( Near( EscapeTime( 300.0f, 250.0f ), 4.2f ) && EscapeTime( 300.0f, 0.0f ) > 100.0f && EscapeTime( NAN, 250.0f ) > 100.0f && EscapeTime( -1.0f, 250.0f ) > 100.0f, "escape: path time out of the radius + 3 s; unknown -> large" );
}

void TestBotMissionSf( void )
{
	TeamState t = Ts();
	Order o = Decide( LiveFacts(), Sf( 1 ), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Defend && o.task == TaskId::Camp && o.site == 1, "sf S1: a dealt defender camps at its site" );
	SelfState rusher = Sf( 1 );
	rusher.pers = Personality::Rusher;
	o = Decide( LiveFacts(), rusher, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Hunt && o.task == TaskId::HuntEnemy, "sf S2: a Rusher hunts instead of defending" );
	o = Decide( LiveFacts(), Sf( -1 ), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Hunt, "sf S2: a bot with no site hunts" );
	Check( !o.wantC4 && !Decide( LiveFacts(), Sf( 0 ), t, BombKind::Dropped, true, 0.0f, 10.0f ).wantC4, "sf: a Special Force bot never wants the C4 (not even a dropped one it knows)" );
	t.iAmDefuser = true;
	t.travelToBomb = 8.0f;
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf(), t, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Defuse && o.task == TaskId::DefuseBomb && o.pressUse && Near( o.desire, 0.0f ), "sf S3: a defuser who knows the bomb defuses it (hold use)" );
	SelfState nearTo = Sf();
	nearTo.enemySeen = true;
	nearTo.enemyDist = 500.0f;
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), nearTo, t, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.task == TaskId::DefuseBomb && Near( o.desire, kPlantDesireLowered ), "sf S3: an enemy within 800 u with time to spare -> fight first" );
	TeamState closeBy = t;
	closeBy.travelToBomb = 2.0f;
	o = Decide( LiveFacts( 1, 100.0f, 14.0f ), nearTo, closeBy, BombKind::Planted, true, 14.0f, 10.0f );
	Check( o.task == TaskId::DefuseBomb && Near( o.desire, 0.0f ), "sf S3: bomb left 14 s (under defuse + 5 s): no fight first, the defuse still fits (14 > 2 + 10 + 1)" );
	SelfState midDefuse = Sf();
	midDefuse.defuseLeft = 3.0f;
	TeamState onIt = t;
	onIt.travelToBomb = 0.0f;
	o = Decide( LiveFacts( 1, 100.0f, 5.0f ), midDefuse, onIt, BombKind::Planted, true, 5.0f, 10.0f );
	Check( o.role == Role::Defuse && o.task == TaskId::DefuseBomb, "sf S3: a defuse in progress (3 s still needed, 5 s left) is carried on, not given up" );
	midDefuse.defuseLeft = 9.0f;
	o = Decide( LiveFacts( 1, 100.0f, 5.0f ), midDefuse, onIt, BombKind::Planted, true, 5.0f, 10.0f );
	Check( o.role != Role::Defuse, "sf S3: a defuse that can no longer finish is given up" );
	Check( DefuseFeasible( 20.0f, 8.0f, 10.0f ) && !DefuseFeasible( 19.0f, 8.0f, 10.0f ) && !DefuseFeasible( 10.0f, 8.0f, 10.0f ), "sf S3: DefuseFeasible needs bomb left > travel + defuse + 1 s" );
	o = Decide( LiveFacts( 1, 100.0f, 15.0f ), Sf(), t, BombKind::Planted, true, 15.0f, 10.0f );
	Check( o.role == Role::Cover && o.task == TaskId::Camp, "sf: a defuser who cannot finish covers (when the blast is not yet nearTo)" );
	o = Decide( LiveFacts( 1, 100.0f, 9.0f ), Sf(), t, BombKind::Planted, true, 9.0f, 10.0f );
	Check( o.role == Role::Escape && o.task == TaskId::EscapeFromBomb, "sf S5: the defuse cannot finish before the blast -> escape" );
	TeamState cover = Ts();
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf(), cover, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Cover && o.task == TaskId::Camp, "sf S3: the others cover around the bomb" );
	o = Decide( LiveFacts( 1, 100.0f, 8.0f ), Sf(), cover, BombKind::Planted, true, 8.0f, 10.0f );
	Check( o.role == Role::Escape, "sf S5: a cover bot escapes in time too" );
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf(), cover, BombKind::None, false, 40.0f, 10.0f );
	Check( o.role != Role::Search && o.role == Role::Cover, "sf S4 removed (Q-B12): a planted bomb without a position never makes a Special Force bot search" );
	TeamState second = Ts();
	second.iAmDefuser = false;
	second.travelToBomb = 6.0f;
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf(), second, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Cover && o.task == TaskId::Camp, "sf S3: the second nearest covers while the first defuses" );
	second.iAmDefuser = true;
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf(), second, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Defuse, "sf S3: the second takes over (the board names him the defuser) when the first dies" );
	Check( RotateCount( 4 ) == 2 && RotateCount( 3 ) == 1 && RotateCount( 1 ) == 0 && RotateCount( 0 ) == 0 && RotateCount( -2 ) == 0, "sf S1: half of the other site's defenders rotate when the carrier nears a site" );
	SelfState rushSf = Sf();
	rushSf.pers = Personality::Rusher;
	rushSf.defendSite = -1;
	o = Decide( LiveFacts(), rushSf, Ts(), BombKind::Carried, true, 0.0f, 10.0f );
	Check( o.role == Role::Hunt && o.task == TaskId::HuntEnemy, "sf S2: a Rusher hunts (the carrier's current position is chosen by the bot)" );
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf(), cover, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Cover, "sf S3: planted -> every Special Force bot acts at once (cover or defuse), none hunts" );
	MissionFacts f = LiveFacts( 1, 100.0f, 40.0f );
	f.phase = Phase::Freeze;
	Check( Decide( f, Sf(), t, BombKind::Planted, true, 40.0f, 10.0f ).role == Role::None, "sf: no mission task in Freeze" );
	f.phase = Phase::Ended;
	Check( Decide( f, Sf(), t, BombKind::Planted, true, 40.0f, 10.0f ).task == TaskId::Normal, "sf: no mission task after the round ended" );
	f.phase = Phase::Idle;
	Check( Decide( f, Sf(), t, BombKind::Planted, true, 40.0f, 10.0f ).role == Role::None, "sf: no mission task in Idle" );
	Check( Decide( LiveFacts( 2 ), Sf(), t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None && Decide( LiveFacts( 3 ), Sf(), t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "sf: defused or blown -> nothing more" );
	const float dists[4] = { 300.0f, 100.0f, -1.0f, 100.0f };
	Check( AmongNearest( dists, 4, 1, 2 ) && AmongNearest( dists, 4, 3, 2 ) && !AmongNearest( dists, 4, 0, 2 ) && !AmongNearest( dists, 4, 2, 2 ), "sf S3: the nearest by path (and the two nearest for k = 2: ties to the lower index, unreachable never)" );
	Check( AmongNearest( dists, 4, 0, 3 ) && !AmongNearest( nullptr, 4, 0, 2 ) && !AmongNearest( dists, 4, 9, 2 ) && !AmongNearest( dists, 4, 0, 0 ), "sf S3: k and index bounds" );
}

// ---- phase D ----
int IdOf( const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	return e ? e->weaponId : -1;
}

PrimaryPool RegistryPool( void )
{
	PrimaryPool pool = {};
	for( int i = 0; i < tf_weapon_registry::Count() && pool.count < kPoolMax; i++ )
	{
		const int c = (int)tf_weapon_registry::At( i ).weaponClass;
		if( c >= 1 && c <= 5 )
			pool.ids[pool.count++] = tf_weapon_registry::At( i ).weaponId;
	}
	return pool;
}

bool InCat( BotClass c, const PrimaryPool &pool, int id )
{
	PrimaryPool cat;
	CategoryOf( c, pool, cat );
	for( int i = 0; i < cat.count; i++ )
		if( cat.ids[i] == id ) return true;
	return false;
}

// P15bn.1: the bot secondary roll
void TestBotSecondaryRoll( void )
{
	const int tmp = IdOf( "weapon_tmp" ), usp = IdOf( "weapon_hkusp" );
	Check( kTmpSecondaryChance == 0.25f, "P15bn.1 bot secondary: the TMP chance is 0.25" );
	Check( RollSecondary( 0.0f ) == tmp && RollSecondary( 0.2499f ) == tmp, "P15bn.1 bot secondary: rolls 0 and 0.2499 give the TMP" );
	Check( RollSecondary( 0.25f ) == usp && RollSecondary( 0.9999f ) == usp, "P15bn.1 bot secondary: rolls 0.25 (boundary) and 0.9999 give the HK USP" );
	Check( RollSecondary( -1.0f ) == tmp && RollSecondary( 2.0f ) == usp && RollSecondary( NAN ) == usp, "P15bn.1 bot secondary: -1 clamps to 0 (TMP), 2 to 1 (USP), NaN gives the HK USP" );
	bool ok = true;
	for( int k = 0; k < 100; k++ )
	{
		const int id = RollSecondary( (float)k / 100.0f );
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( id );
		const tf_loadout_choice::Choice *c = e ? tf_loadout_choice::FindByClassname( e->classname ) : nullptr;
		ok = ok && c && c->slot == tf_loadout_choice::Slot::Secondary && id != IdOf( "weapon_fiveseven" ) && id != IdOf( "weapon_elite" ) && id != IdOf( "weapon_glock18" ) && id != IdOf( "weapon_coltpython" ) && id != IdOf( "weapon_deagle" ) && id != IdOf( "weapon_serbu" ) && id != IdOf( "weapon_p228" );
	}
	Check( ok, "P15bn.1 bot secondary: every result is a catalogue Secondary row, never the Five-seveN, Glock 18, Colt Python or Desert Eagle" );
}

// P15bv.2 (human 2026-12-16): hard and expert bots always wear armour; easy and normal ones with chance 0.70 per spawn; the kind is a coin flip
void TestBotArmorRoll( void )
{
	using tf_loadout_choice::ArmorKind;
	bool hard = true, expert = true, easy = true, normal = true, kinds[2] = { false, false };
	for( int c = 0; c < 100; c++ )
		for( int k = 0; k < 100; k += 7 )
		{
			const float rc = (float)c / 100.0f, rk = (float)k / 100.0f;
			const ArmorKind want = rk < kBotHelmetChance ? ArmorKind::Kevlar : ArmorKind::KevlarHelmet;
			hard = hard && RollBotArmor( Difficulty::Hard, rc, rk ) == want;
			expert = expert && RollBotArmor( Difficulty::Expert, rc, rk ) == want;
			const ArmorKind e = RollBotArmor( Difficulty::Easy, rc, rk ), n = RollBotArmor( Difficulty::Normal, rc, rk );
			easy = easy && e == ( rc < kBotEasyArmorChance ? want : ArmorKind::None );
			normal = normal && n == ( rc < kBotEasyArmorChance ? want : ArmorKind::None );
			kinds[0] = kinds[0] || e == ArmorKind::Kevlar;
			kinds[1] = kinds[1] || e == ArmorKind::KevlarHelmet;
		}
	Check( hard && expert, "P15bv.2 bot armor: hard and expert bots always wear armour whatever the chance roll; kind roll below 0.5 Kevlar, else Kevlar + Helmet" );
	Check( easy && normal, "P15bv.2 bot armor: easy and normal bots wear armour when the chance roll is below 0.70, none otherwise" );
	Check( kBotEasyArmorChance == 0.70f && kBotHelmetChance == 0.5f && kinds[0] && kinds[1], "P15bv.2 bot armor: the constants are 0.70 and 0.5; both kinds are reachable by an easy bot" );
	Check( RollBotArmor( Difficulty::Easy, 0.6999f, 0.0f ) == ArmorKind::Kevlar && RollBotArmor( Difficulty::Easy, 0.70f, 0.0f ) == ArmorKind::None && RollBotArmor( Difficulty::Normal, 0.0f, 0.5f ) == ArmorKind::KevlarHelmet && RollBotArmor( Difficulty::Normal, 0.0f, 0.4999f ) == ArmorKind::Kevlar, "P15bv.2 bot armor: the boundaries (chance 0.70, kind 0.5)" );
	Check( RollBotArmor( Difficulty::Expert, 0.9f, -1.0f ) == ArmorKind::Kevlar && RollBotArmor( Difficulty::Expert, 0.9f, 2.0f ) == ArmorKind::KevlarHelmet && RollBotArmor( Difficulty::Expert, 0.9f, NAN ) == ArmorKind::Kevlar, "P15bv.2 bot armor: kind roll -1 clamps to Kevlar, 2 to the helmet, NaN gives Kevlar" );
	Check( RollBotArmor( Difficulty::Easy, NAN, 0.0f ) == ArmorKind::None && RollBotArmor( Difficulty::Easy, -1.0f, 0.0f ) == ArmorKind::Kevlar && RollBotArmor( Difficulty::Easy, 2.0f, 0.0f ) == ArmorKind::None, "P15bv.2 bot armor: a NaN chance roll fails, -1 clamps to 0 (armour), 2 to 1 (none)" );
	Check( RollBotArmor( (Difficulty)9, 0.0f, 0.7f ) == ArmorKind::None, "P15bv.2 bot armor: an out-of-range difficulty wears none" );
}

void TestBotLoadout( void )
{
	const PrimaryPool pool = RegistryPool();
	Check( pool.count == 17, "loadout: the registry has 17 primaries (P15bn.1: the TMP is a secondary) (a new primary needs a class: update the table)" );
	bool allFound = true, exactlyOne = true;
	for( int i = 0; i < pool.count; i++ )
	{
		bool f = false;
		ClassForPrimary( pool.ids[i], f );
		allFound = allFound && f;
		int n = 0;
		for( int c = 0; c < kClassCount; c++ ) n += InCat( (BotClass)c, pool, pool.ids[i] ) ? 1 : 0;
		exactlyOne = exactlyOne && n == 1;
	}
	Check( allFound && exactlyOne, "loadout: every registry primary is in exactly one class" );
	Check( InCat( BotClass::Shotgunner, pool, IdOf( "weapon_m3" )) && InCat( BotClass::Shotgunner, pool, IdOf( "weapon_xm1014" )), "loadout: Shotgunner = M3, XM1014" );
	Check( InCat( BotClass::Rifleman, pool, IdOf( "weapon_ak47" )) && InCat( BotClass::Rifleman, pool, IdOf( "weapon_famasg2" )) && InCat( BotClass::Rifleman, pool, IdOf( "weapon_aug" )) && InCat( BotClass::Rifleman, pool, IdOf( "weapon_m4a1" )) && InCat( BotClass::Rifleman, pool, IdOf( "weapon_galil" )), "loadout: Rifleman = AK-47, FAMAS G2, AUG A3, Galil (P15ay.2), M4A1" );
	Check( InCat( BotClass::Sniper, pool, IdOf( "weapon_awp" )) && InCat( BotClass::Sniper, pool, IdOf( "weapon_dragunov" )) && InCat( BotClass::Sniper, pool, IdOf( "weapon_ar10" )) && InCat( BotClass::Sniper, pool, IdOf( "weapon_scout" )), "loadout: Sniper = AWP, Dragunov, AR-10, Scout" );
	Check( InCat( BotClass::SubMachineGunner, pool, IdOf( "weapon_mp7" )) && InCat( BotClass::SubMachineGunner, pool, IdOf( "weapon_p90" )) && InCat( BotClass::SubMachineGunner, pool, IdOf( "weapon_mac10" )) && InCat( BotClass::SubMachineGunner, pool, IdOf( "weapon_ump45" )), "loadout: Sub-machine gunner = MP7, P90, MAC-10, UMP-45 (P15bf.1); the TMP left it in P15bn.1" );
	{
		bool found = true;
		ClassForPrimary( WEAPON_TMP, found );
		Check( !found, "P15bn.1 loadout: the TMP is in no bot class (it is a secondary)" );
	}
	bool f = true;
	ClassForPrimary( IdOf( "weapon_hkusp" ), f );
	bool f2 = true;
	ClassForPrimary( IdOf( "weapon_c4" ), f2 );
	Check( !f && !f2, "loadout: a pistol and the C4 are in no class" );
	PrimaryPool small = {};
	small.ids[0] = IdOf( "weapon_m3" ); small.ids[1] = IdOf( "weapon_ak47" ); small.count = 2;
	PrimaryPool cat;
	CategoryOf( BotClass::Shotgunner, small, cat );
	PrimaryPool cat2;
	CategoryOf( BotClass::Sniper, small, cat2 );
	Check( cat.count == 1 && cat.ids[0] == small.ids[0] && cat2.count == 0, "loadout: a category entry missing from the pool is skipped; an empty category stays empty" );
	// the preference
	Check( Near( DrawPreference( 40, 70, 0.0f ), 40.0f ) && Near( DrawPreference( 40, 70, 1.0f ), 70.0f ) && Near( DrawPreference( 40, 70, 0.5f ), 55.0f ), "pref: min, max and the middle of 40..70" );
	Check( Near( DrawPreference( 70, 40, 0.0f ), 40.0f ) && Near( DrawPreference( -20, 300, 0.0f ), 0.0f ) && Near( DrawPreference( -20, 300, 1.0f ), 100.0f ), "pref: min > max swapped, both clamped to 0..100" );
	// the roll: shares over seeded rolls
	for( int pi = 0; pi < 3; pi++ )
	{
		const float p = pi == 0 ? 40.0f : ( pi == 1 ? 55.0f : 70.0f );
		int pref = 0, bad = 0;
		unsigned seed = 12345u + (unsigned)pi;
		const int N = 10000;
		for( int i = 0; i < N; i++ )
		{
			seed = seed * 1664525u + 1013904223u; const float r1 = (float)( seed >> 8 ) / 16777216.0f;
			seed = seed * 1664525u + 1013904223u; const float r2 = (float)( seed >> 8 ) / 16777216.0f;
			bool preferred = false;
			const int id = RollPrimary( BotClass::Rifleman, p, pool, r1, r2, preferred );
			const bool inCat = InCat( BotClass::Rifleman, pool, id );
			if( preferred ) pref++;
			if( preferred != inCat ) bad++;
		}
		const float share = 100.0f * (float)pref / (float)N;
		char name[96];
		snprintf( name, sizeof( name ), "loadout: p = %.0f %% -> preferred share %.1f %% (within 2 points); a roll never crosses the category", p, share );
		Check( fabsf( share - p ) <= 2.0f && bad == 0, name );
	}
	bool pr = false;
	Check( RollPrimary( BotClass::Sniper, 50, PrimaryPool{}, 0.1f, 0.1f, pr ) == -1 && !pr, "loadout: an empty pool rolls -1" );
	const int any = RollPrimary( BotClass::Sniper, 100, small, 0.1f, 0.5f, pr );
	Check( ( any == small.ids[0] || any == small.ids[1] ) && !pr, "loadout: p = 100 with an empty category picks from the whole pool, not preferred" );
	{	// P15ba.4: a VIP round removes the sniper rifles from the pool: the Sniper class rolls a pool member (another primary), whatever the preference
		PrimaryPool noSnipers = {};
		const char *rest[] = { "weapon_ak47", "weapon_m4a1", "weapon_m3", "weapon_mp5navy" };
		for( const char *r : rest ) noSnipers.ids[noSnipers.count++] = IdOf( r );
		bool member = true;
		for( int i = 0; i < 20; i++ )
		{
			bool p2 = false;
			const int id = RollPrimary( BotClass::Sniper, i % 2 ? 100.0f : 0.0f, noSnipers, (float)i / 20.0f, (float)( 19 - i ) / 20.0f, p2 );
			bool in = false;
			for( int k = 0; k < noSnipers.count; k++ ) in = in || noSnipers.ids[k] == id;
			member = member && in;
		}
		Check( member, "P15ba.4 loadout: RollPrimary( Sniper, pool without sniper rifles ) always returns a pool member" );
	}
	PrimaryPool onlyCat = {};
	onlyCat.ids[0] = IdOf( "weapon_m3" ); onlyCat.count = 1;
	Check( RollPrimary( BotClass::Shotgunner, 0, onlyCat, 0.9f, 0.5f, pr ) == onlyCat.ids[0] && pr, "loadout: nothing outside the category -> the category" );
	// balanced assignment
	const float w1[4] = { 1, 1, 1, 1 };
	int c0[4] = { 2, 1, 2, 2 };
	Check( AssignBalanced( c0, w1, 0.5f ) == BotClass::Rifleman, "assign: the class with the fewest bots" );
	int c1[4] = { 1, 1, 1, 1 };
	const float w2[4] = { 1, 3, 2, 1 };
	Check( AssignBalanced( c1, w2, 0.0f ) == BotClass::Rifleman, "assign: ties go to the larger weight" );
	Check( AssignBalanced( c1, w1, 0.0f ) == BotClass::Shotgunner && AssignBalanced( c1, w1, 0.99f ) == BotClass::SubMachineGunner, "assign: equal weights tie by the roll" );
	const float w3[4] = { 0, 1, 1, 1 };
	int c2[4] = { 0, 3, 3, 3 };
	Check( AssignBalanced( c2, w3, 0.0f ) != BotClass::Shotgunner, "assign: a 0 weight is never assigned automatically" );
	const float w0[4] = { 0, 0, 0, 0 };
	Check( AssignBalanced( c2, w0, 0.0f ) == BotClass::Shotgunner, "assign: all weights 0 -> the counts decide" );
	int tally[4] = { 0, 0, 0, 0 };
	for( int i = 0; i < 8; i++ ) tally[(int)AssignBalanced( tally, w1, (float)( i % 4 ) / 4.0f + 0.01f )]++;
	Check( tally[0] == 2 && tally[1] == 2 && tally[2] == 2 && tally[3] == 2, "assign: 8 bots of a team take two of each class" );
	float out[4];
	Check( ParseClassWeights( "1 2 3 4", out ) && out[0] == 1 && out[3] == 4 && ParseClassWeights( " 0 1 1 1", out ) && out[0] == 0, "weights: a valid string" );
	Check( !ParseClassWeights( "1 2 3", out ) && out[0] == 1 && out[3] == 1 && !ParseClassWeights( "1 -2 3 4", out ) && !ParseClassWeights( "a b c d", out ) && !ParseClassWeights( "", out ) && !ParseClassWeights( nullptr, out ), "weights: fewer than 4, a negative, junk, empty, null -> false and the default" );
	// parse (a name is never a class: the command takes the name from its own position, tests below)
	BotClass bc = BotClass::Rifleman;
	Check( ParseBotClass( "Shotgunner", bc ) && bc == BotClass::Shotgunner && ParseBotClass( "RIFLEMAN", bc ) && bc == BotClass::Rifleman && ParseBotClass( "sniper", bc ) && bc == BotClass::Sniper
		&& ParseBotClass( "smg", bc ) && bc == BotClass::SubMachineGunner && ParseBotClass( "SubMachineGunner", bc ) && bc == BotClass::SubMachineGunner, "class: the five spellings, any case" );
	bc = BotClass::Sniper;
	Check( !ParseBotClass( "pistol", bc ) && !ParseBotClass( "", bc ) && !ParseBotClass( nullptr, bc ) && bc == BotClass::Sniper, "class: junk, empty and null -> false, the output is untouched" );
	Check( !strcmp( ClassName( BotClass::SubMachineGunner ), "smg" ) && !strcmp( ClassName( BotClass::Count ), "?" ), "class: names" );
	// a bot named "Sniper": the name is independent of the class chosen (the class comes from the balance, never from the name)
	const char *botName = "Sniper";
	const int cntsByTeam[4] = { 1, 0, 1, 1 };
	const BotClass chosen = AssignBalanced( cntsByTeam, w1, 0.5f );
	Check( !strcmp( botName, "Sniper" ) && chosen == BotClass::Rifleman, "name: a bot named \"Sniper\" keeps the name; its class is the balanced one (Rifleman), not read from the name" );
}

void TestBotAmmo( void )
{
	Check( MagazineLow( 6, 30 ) && !MagazineLow( 7, 30 ), "ammo: AK-47 is low at 6 of 30 (20 %), not at 7" );
	Check( MagazineLow( 2, 10 ) && !MagazineLow( 3, 10 ) && MagazineLow( 0, 10 ), "ammo: AWP (10) is low at 2 (20 % of 10; the design text says 1 of 10, the formula gives 2)" );
	Check( MagazineLow( 1, 8 ) && !MagazineLow( 2, 8 ), "ammo: M3 is low at 1 of 8 (the floor of 1)" );
	Check( MagazineLow( 1, 3 ) && !MagazineLow( 2, 3 ) && MagazineLow( 0, 1 ) && !MagazineLow( 5, 0 ) && !MagazineLow( 0, -3 ), "ammo: the max( 1, ... ) floor; no magazine is never low" );
	Check( LowAmmoPickupWon( 0.0f ) && LowAmmoPickupWon( 0.79f ) && !LowAmmoPickupWon( 0.80f ) && !LowAmmoPickupWon( 0.99f ) && !LowAmmoPickupWon( NAN ), "pickup roll: below 80 % wins, 80 % and above loses, NaN loses" );
	int wins = 0;
	unsigned seed = 777u;
	for( int i = 0; i < 10000; i++ )
	{
		seed = seed * 1664525u + 1013904223u;
		wins += LowAmmoPickupWon( (float)( seed >> 8 ) / 16777216.0f ) ? 1 : 0;
	}
	Check( wins >= 7800 && wins <= 8200, "pickup roll: over 10 000 seeded rolls the win share is 80 % +- 2 points" );
	AmmoInput in = {};
	in.low = false;
	Check( DecideAmmo( in ) == AmmoAction::None, "action: not low -> none" );
	in = AmmoInput{}; in.low = true; in.enemySeenRecently = true; in.enemyKnownNear = true; in.enemyDist = 600; in.otherLoaded = true;
	Check( DecideAmmo( in ) == AmmoAction::Switch, "action: low, fighting, a loaded secondary within 1200 u -> switch" );
	in.enemyDist = 1300;
	Check( DecideAmmo( in ) == AmmoAction::Cover, "action: the enemy is farther than 1200 u -> cover" );
	in = AmmoInput{}; in.low = true; in.enemySeenRecently = true; in.enemyKnownNear = true; in.enemyDist = 700; in.otherLoaded = false; in.pickupWon = true; in.pickupAvailable = true;
	Check( DecideAmmo( in ) == AmmoAction::Pickup, "action: low, fighting, nothing to switch to, roll won, a weapon in reach -> pickup" );
	in.otherLow = true;
	Check( DecideAmmo( in ) == AmmoAction::Pickup, "action: the secondary is low too -> still pickup" );
	in.pickupWon = false;
	Check( DecideAmmo( in ) == AmmoAction::Cover, "action: roll lost (20 %) -> cover and reload" );
	in.pickupWon = true; in.pickupAvailable = false;
	Check( DecideAmmo( in ) == AmmoAction::Cover, "action: nothing in reach -> the fall-back is cover and reload" );
	in.enemyDist = 300;
	Check( DecideAmmo( in ) == AmmoAction::LastStand, "action: nothing to switch to, nothing to fetch, an enemy within 400 u -> last stand" );
	in.pickupAvailable = true; in.pickupWon = true;
	Check( DecideAmmo( in ) == AmmoAction::Pickup, "action: the human's pickup rule beats the last stand when a weapon is in reach" );
	in = AmmoInput{}; in.low = true; in.enemySeenRecently = false; in.enemyKnownNear = true; in.enemyDist = 900; in.otherLoaded = false; in.pickupWon = true; in.pickupAvailable = true;
	Check( DecideAmmo( in ) == AmmoAction::Cover, "action: an enemy known but not fighting (not seen) -> cover, no pickup walk" );
	in.enemyKnownNear = false;
	Check( DecideAmmo( in ) == AmmoAction::Reload, "action: no enemy near -> reload in place" );
	// P15t: the bot reserve, 1 or 2 magazines at spawn and when it reaches 0
	Check( BotReserveRefill( 0, 30, 90, true, 1 ) == 30 && BotReserveRefill( 0, 30, 90, true, 2 ) == 60, "reserve: 0 -> 1 or 2 magazines (SG 552: 30 or 60)" );
	Check( BotReserveRefill( 10, 30, 90, true, 2 ) == 10 && BotReserveRefill( 90, 30, 90, true, 1 ) == 90, "reserve: above 0 -> no refill" );
	Check( BotReserveRefill( 0, 30, 90, false, 2 ) == 0 && BotReserveRefill( 5, 30, 90, false, 2 ) == 5 && BotSpawnReserve( 70, 30, 90, false, 2 ) == 70, "reserve: tf_bot_unlimited_ammo 0 -> unchanged" );
	Check( BotReserveRefill( 0, 30, 40, true, 2 ) == 40 && BotReserveRefill( 0, 30, 12, true, 1 ) == 12, "reserve: the carry limit is never exceeded" );
	Check( BotReserveRefill( 0, 30, 90, true, 0 ) == 30 && BotReserveRefill( 0, 30, 90, true, 5 ) == 60, "reserve: magazines clamped to 1..2" );
	Check( BotReserveRefill( 7, 0, 90, true, 2 ) == 7 && BotReserveRefill( 0, -1, 90, true, 2 ) == 0, "reserve: no magazine -> unchanged" );
	Check( BotSpawnReserve( 90, 30, 90, true, 1 ) == 30 && BotSpawnReserve( 0, 30, 90, true, 2 ) == 60, "reserve: spawn sets 1 or 2 magazines whatever the reserve was" );
	// the table of registry rows: every primary and pistol has a magazine, the C4 has none (the caller skips what has no ammo type)
	bool primariesOk = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const int c = (int)tf_weapon_registry::At( i ).weaponClass;
		if( c == 6 || c == 7 || c == 8 || c == 9 || c == 10 ) continue;		// equipment (the C4) and grenades: no magazine, the caller skips them (P15ac, flagged)
		primariesOk = primariesOk && c >= 0 && c <= 5;
	}
	Check( primariesOk, "reserve: every registry row except the C4 is a weapon the top-up covers" );
}

void TestBotLastSeen( void )
{
	LastSeenInput in = {};
	in.ownSighting = true; in.sinceLost = 0.5f; in.window = 1.0f; in.dist = 800; in.tracePasses = true; in.phaseAllowsFire = true; in.roundBudget = 5;
	LastSeenStop why = LastSeenStop::Blocked;
	Check( DecideLastSeenFire( in, why ) && why == LastSeenStop::None, "lastseen: an own sighting, inside the window, the trace passes -> fire" );
	LastSeenInput x = in; x.ownSighting = false;
	Check( !DecideLastSeenFire( x, why ) && why == LastSeenStop::None, "lastseen: a Server-only enemy (no own sighting) never" );
	x = in; x.window = 0.0f;
	Check( !DecideLastSeenFire( x, why ), "lastseen: easy (window 0) never fires" );
	Check( LastSeenWindow( Difficulty::Easy ) == 0.0f && Near( LastSeenWindow( Difficulty::Normal ), 1.0f ) && Near( LastSeenWindow( Difficulty::Hard ), 1.5f ) && Near( LastSeenWindow( Difficulty::Expert ), 2.0f ) && Near( LastSeenWindow( (Difficulty)9 ), 1.0f ), "lastseen: the window per difficulty (an unknown one reads normal)" );
	x = in; x.sinceLost = 1.0f;
	Check( DecideLastSeenFire( x, why ), "lastseen: the window edge still fires" );
	x.sinceLost = 1.01f;
	Check( !DecideLastSeenFire( x, why ) && why == LastSeenStop::Window, "lastseen: past the window -> stop: window" );
	x = in; x.dist = 2000;
	Check( DecideLastSeenFire( x, why ), "lastseen: 2000 u is the edge" );
	x.dist = 2001;
	Check( !DecideLastSeenFire( x, why ) && why == LastSeenStop::None, "lastseen: beyond 2000 u no fire" );
	x = in; x.tracePasses = false;
	Check( !DecideLastSeenFire( x, why ) && why == LastSeenStop::Blocked, "lastseen: a solid wall -> stop: blocked" );
	x = in; x.friendInLine = true;
	Check( !DecideLastSeenFire( x, why ), "lastseen: a teammate in line -> no fire" );
	x = in; x.magazineLow = true;
	Check( !DecideLastSeenFire( x, why ) && why == LastSeenStop::Ammo, "lastseen: a low magazine -> stop: ammo" );
	x = in; x.phaseAllowsFire = false;
	Check( !DecideLastSeenFire( x, why ), "lastseen: the round phase does not allow fire" );
	x = in; x.roundsFired = 5;
	Check( !DecideLastSeenFire( x, why ) && why == LastSeenStop::Budget, "lastseen: the round budget is spent -> stop: budget" );
	x = in; x.roundsFired = 4;
	Check( DecideLastSeenFire( x, why ), "lastseen: one round left in the budget fires" );
	x = in; x.seenAgain = true;
	Check( !DecideLastSeenFire( x, why ) && why == LastSeenStop::Seen, "lastseen: seen again -> stop: seen (normal fire takes over)" );
	Check( LastSeenRounds( true, false, false ) == 5 && LastSeenRounds( false, true, false ) == 3 && LastSeenRounds( false, false, true ) == 1 && LastSeenRounds( true, true, true ) == 1, "lastseen: budget 5 automatic, 3 semi / burst, 1 sniper and shotgun" );
}

void TestBotPickupSetting( void )
{
	// the pickup rule itself is unchanged (TestBotCombat); the setting only gates the call. The default is off (Q-B18): nothing here to run without the server,
	// the checked rule is the pure one the brain asks when tf_bot_pickup_weapons is 1
	Check( ShouldPickUp( kClassPistol, kClassRifle, Difficulty::Normal, Personality::Normal, false ), "pickup (setting on): a rifle replaces a pistol" );
	Check( kLowAmmoPickupRadius == 800.0f && kLowAmmoPickupChance == 0.80f, "pickup: the low-ammo rule searches 800 u and rolls 80 %" );
}

// P15cq.1 (D1.7): which weapon in view a Rebel bot of a hostage round goes for
void TestPickBestItem( void )
{
	const Difficulty N = Difficulty::Normal;
	const Personality P = Personality::Normal;
	constexpr float M = kHostageRebelPickupRoute;
	Check( kHostageRebelPickupRoute > 590.0f && kHostageRebelPickupRoute < 591.0f, "pickbest: the route limit is 15 m" );
	Check( PickBestItem( nullptr, 0, kClassSmg, N, P, M ) == -1, "pickbest: no item -> -1" );
	{
		const ItemSeen it[1] = { { 1, kClassPistol, 100.0f } };
		Check( PickBestItem( it, 1, -1, N, P, M ) == -1, "pickbest: a pistol never wins, even with nothing carried" );
	}
	{
		const ItemSeen it[2] = { { 1, kClassSmg, 100.0f }, { 2, kClassRifle, 400.0f } };
		Check( PickBestItem( it, 2, kClassPistol, N, P, M ) == 1, "pickbest: a rifle at a longer route beats an SMG" );
	}
	{
		const ItemSeen it[2] = { { 1, kClassRifle, M + 1.0f }, { 2, kClassShotgun, 100.0f } };
		Check( PickBestItem( it, 2, kClassPistol, N, P, M ) == 1, "pickbest: a rifle beyond the route limit is skipped" );
		const ItemSeen at[1] = { { 3, kClassRifle, M } };
		Check( PickBestItem( at, 1, kClassPistol, N, P, M ) == 0, "pickbest: a route exactly at the limit is accepted" );
	}
	{
		const ItemSeen it[2] = { { 1, kClassRifle, -1.0f }, { 2, kClassRifle, NAN } };
		Check( PickBestItem( it, 2, kClassPistol, N, P, M ) == -1, "pickbest: no route (-1) and a NaN route are skipped" );
	}
	{
		const ItemSeen it[3] = { { 1, kClassSmg, 50.0f }, { 2, kClassShotgun, 50.0f }, { 3, kClassSniper, 50.0f } };
		Check( PickBestItem( it, 3, kClassRifle, N, P, M ) == -1, "pickbest: nothing better than the carried rifle -> -1" );
		Check( PickBestItem( it, 3, kClassSmg, N, P, M ) == -1, "pickbest: the same class and worse are not better" );
		Check( PickBestItem( it, 3, -1, N, P, M ) == 0, "pickbest: empty-handed takes the best (the SMG)" );
	}
	{
		const ItemSeen it[2] = { { 1, kClassRifle, 500.0f }, { 2, kClassRifle, 200.0f } };
		Check( PickBestItem( it, 2, kClassSmg, N, P, M ) == 1, "pickbest: a tie goes to the shorter route" );
	}
	{
		const ItemSeen it[2] = { { 1, kClassSniper, 100.0f }, { 2, kClassRifle, 100.0f } };
		Check( PickBestItem( it, 2, kClassSmg, N, P, M ) == 1, "pickbest: a normal bot ranks the rifle over the sniper rifle" );
		Check( PickBestItem( it, 2, kClassSmg, Difficulty::Hard, Personality::Careful, M ) == 0, "pickbest: a careful bot of difficulty 2+ ranks the sniper rifle first" );
		const ItemSeen sh[1] = { { 3, kClassSmg, 10.0f } };
		Check( PickBestItem( sh, 1, kClassPistol, N, P, 5.0f ) == -1, "pickbest: a smaller maxRoute applies" );
	}
	// the rank ShouldPickUp compares is pinned
	Check( PickUpRank( kClassRifle, N, P ) == 5 && PickUpRank( kClassMarksman, N, P ) == 4 && PickUpRank( kClassSmg, N, P ) == 3 && PickUpRank( kClassShotgun, N, P ) == 2 && PickUpRank( kClassSniper, N, P ) == 1
		&& PickUpRank( kClassSniper, Difficulty::Hard, Personality::Careful ) == 6 && PickUpRank( kClassSniper, Difficulty::Easy, Personality::Careful ) == 1 && PickUpRank( kClassPistol, N, P ) == 0 && PickUpRank( -1, N, P ) == 0 && PickUpRank( 9, N, P ) == 0, "pickup rank: Rifle 5, Marksman 4, SMG 3, Shotgun 2, Sniper 1 (6 for a careful bot of difficulty 2+), the rest 0" );
}

// ---- P15ba.6: the VIP round ----
MissionFacts VipFacts( bool round = true, Phase ph = Phase::Live, bool vipAlive = true, int vipEnt = 3 )
{
	MissionFacts f = { false, ph, 1, 100.0f, 0, 0.0f };
	f.vipRound = round;
	f.vipEnt = vipEnt;
	f.vipAlive = vipAlive;
	return f;
}

VipSelf SelfOf( Team t, bool isVip = false )
{
	VipSelf s = {};
	s.team = t;
	s.alive = true;
	s.isVip = isVip;
	s.hasZone = true;
	return s;
}

void TestBotVipDecide( void )
{
	VipOrder o = DecideVip( VipFacts( false ), SelfOf( Team::SpecialForce, true ));
	Check( o.role == Role::None && o.task == TaskId::Normal, "vip: no VIP round -> no order (the bomb table is untouched)" );
	Check( DecideVip( VipFacts( true, Phase::Freeze ), SelfOf( Team::SpecialForce, true )).role == Role::None, "vip: Freeze -> no order" );
	Check( DecideVip( VipFacts( true, Phase::Ended ), SelfOf( Team::Rebel )).role == Role::None && DecideVip( VipFacts( true, Phase::Idle ), SelfOf( Team::Rebel )).role == Role::None, "vip: Ended and Idle -> no order" );
	VipSelf dead = SelfOf( Team::SpecialForce, true );
	dead.alive = false;
	Check( DecideVip( VipFacts(), dead ).role == Role::None, "vip: a dead bot -> no order" );
	VipSelf noZone = SelfOf( Team::SpecialForce, true );
	noZone.hasZone = false;
	Check( DecideVip( VipFacts(), noZone ).role == Role::None, "vip: the VIP without a zone -> no order" );
	noZone.isVip = false;
	Check( DecideVip( VipFacts(), noZone ).role == Role::None, "vip: an escort without a zone -> no order" );
	VipSelf rebelNoZone = SelfOf( Team::Rebel );
	rebelNoZone.hasZone = false;
	Check( DecideVip( VipFacts(), rebelNoZone ).role == Role::Hunt, "vip: a Rebel hunts even without a zone" );

	o = DecideVip( VipFacts(), SelfOf( Team::SpecialForce, true ));
	Check( o.role == Role::VipEscape && o.task == TaskId::MoveToPosition && o.goal == VipOrder::Goal::Zone && o.desire == kCarryRunDesire, "vip: the bot VIP -> VipEscape / MoveToPosition / Zone at 88" );
	VipSelf vipFight = SelfOf( Team::SpecialForce, true );
	vipFight.enemyNear = true;
	o = DecideVip( VipFacts(), vipFight );
	Check( o.role == Role::VipEscape && o.desire == kVipFightDesire && kVipFightDesire < 85.0f && kCarryRunDesire > 85.0f, "vip: an enemy within 800 u (or a hit) lowers the desire below FightEnemy 85" );
	VipSelf vipDuel = SelfOf( Team::SpecialForce, true );
	vipDuel.enemyNear = true;
	vipDuel.duelLong = true;
	o = DecideVip( VipFacts(), vipDuel );
	Check( o.role == Role::VipEscape && o.desire == kVipRunOnDesire && kVipRunOnDesire > 90.0f && kVipDuelTime == 5.0f, "vip: a duel that lasts 5 s -> he runs on at 92 (above FightEnemy even when hit, 90)" );
	Check( DecideVip( VipFacts( true, Phase::Live, false ), SelfOf( Team::SpecialForce, true )).role == Role::VipEscape, "vip: the VIP himself keeps walking whatever the facts say about vipAlive" );

	VipSelf farVip = SelfOf( Team::SpecialForce );
	farVip.distToVip = 900.0f;
	o = DecideVip( VipFacts(), farVip );
	Check( o.role == Role::Escort && o.goal == VipOrder::Goal::Vip && o.task == TaskId::MoveToPosition, "vip: a Special Force bot farther than 500 u -> Escort / Vip" );
	VipSelf edge = SelfOf( Team::SpecialForce );
	edge.distToVip = kVipEscortFar;
	Check( DecideVip( VipFacts(), edge ).goal == VipOrder::Goal::VipRoute, "vip: exactly 500 u -> the route (the farVip rule is strictly above)" );
	VipSelf nearVip = SelfOf( Team::SpecialForce );
	nearVip.distToVip = 200.0f;
	o = DecideVip( VipFacts(), nearVip );
	Check( o.role == Role::Escort && o.goal == VipOrder::Goal::VipRoute, "vip: a Special Force bot nearVip him -> Escort / VipRoute" );
	VipSelf rush = SelfOf( Team::SpecialForce );
	rush.rusher = true;
	rush.distToVip = 900.0f;
	o = DecideVip( VipFacts(), rush );
	Check( o.role == Role::Guard && o.goal == VipOrder::Goal::Zone, "vip: a rusher -> Guard / Zone" );
	VipSelf still = SelfOf( Team::SpecialForce );
	still.distToVip = 200.0f;
	still.vipStillFor = kVipStillTime;
	o = DecideVip( VipFacts(), still );
	Check( o.role == Role::Guard && o.goal == VipOrder::Goal::Zone, "vip: a human VIP still for 3 s -> Guard / Zone" );
	still.vipStillFor = 2.9f;
	Check( DecideVip( VipFacts(), still ).role == Role::Escort, "vip: still for 2.9 s -> still an escort" );
	Check( DecideVip( VipFacts( true, Phase::Live, false ), farVip ).role == Role::None, "vip: Special Force with the VIP dead -> no VIP role" );
	Check( DecideVip( VipFacts( true, Phase::Live, true, 0 ), farVip ).role == Role::None, "vip: Special Force with no VIP -> no VIP role" );

	o = DecideVip( VipFacts(), SelfOf( Team::Rebel ));
	Check( o.role == Role::Hunt && o.task == TaskId::HuntEnemy && o.goal == VipOrder::Goal::None, "vip: a Rebel -> Hunt" );
	Check( DecideVip( VipFacts( true, Phase::Live, false ), SelfOf( Team::Rebel )).role == Role::None, "vip: a Rebel with the VIP dead -> no order" );
	Check( DecideVip( VipFacts(), SelfOf( Team::None )).role == Role::None, "vip: no team -> no order" );

	Check( !strcmp( RoleName( Role::VipEscape ), "vip-escape" ) && !strcmp( RoleName( Role::None ), "none" ) && !strcmp( RoleName( Role::Carry ), "carry" )
		&& !strcmp( RoleName( Role::Escort ), "escort" ) && !strcmp( RoleName( Role::Guard ), "guard" ) && !strcmp( RoleName( Role::Hunt ), "hunt" )
		&& !strcmp( RoleName( Role::Search ), "search" ) && !strcmp( RoleName( (Role)99 ), "?" ), "vip: RoleName, VipEscape = vip-escape, the others keep their log names" );
	// the existing six-value facts initialiser still compiles and means "no VIP round"
	const MissionFacts old = { true, Phase::Live, 1, 50.0f, 0, 0.0f };
	Check( !old.vipRound && old.vipEnt == 0 && !old.vipAlive, "vip: a six-value MissionFacts has no VIP round" );
}

void TestBotVipTarget( void )
{
	TargetInfo a = { 1, 500.0f, false, false, false, false }, b = { 2, 300.0f, false, false, false, false };
	TargetInfo list[2] = { a, b };
	Check( PickTarget( list, 2 ) == 2, "vip target: the nearer one without a VIP" );
	list[0].isVip = true;
	Check( PickTarget( list, 2 ) == 1, "vip target: two seen enemies at 500 and 300 u, the farther one the VIP -> the VIP is picked" );
	list[0].isVip = false;
	list[0].carriesC4 = true;
	Check( PickTarget( list, 2 ) == 1, "vip target: a C4 carrier doubles as before" );
	list[0].isVip = true;
	TargetInfo c = { 7, 400.0f, false, false, false, false, true }, d = { 8, 400.0f, false, false, true, false, false };
	TargetInfo eq[2] = { c, d };
	Check( PickTarget( eq, 2 ) == 7, "vip target: equal VIP and C4 flags -> a tie keeps the first" );
	TargetInfo veryFar = { 9, 1900.0f, false, false, false, false, true }, close = { 10, 100.0f, true, true, false, false, false };
	TargetInfo mix[2] = { veryFar, close };
	Check( PickTarget( mix, 2 ) == 10, "vip target: the double is not unbounded: a VIP at 1900 u loses to a shooter at 100 u" );
}

void TestBotShieldNeverUsable( void )
{
	bool all = true;
	for( int clip = 0; clip <= 1; clip++ )
		for( int maxClip = 0; maxClip <= 1; maxClip++ )
			for( int reserve = 0; reserve <= 1; reserve++ )
				for( int melee = 0; melee <= 1; melee++ )
					if( WeaponUsable( kClassShield, clip, maxClip, reserve, melee != 0 ))
						all = false;
	Check( all, "shield: WeaponUsable( shield, ... ) is false in every combination" );
	Check( kClassShield == 10 && RateWeapon( kClassShield, 100.0f, Difficulty::Normal, Personality::Normal ) == 0.0f
		&& RateWeapon( kClassShield, 1500.0f, Difficulty::Expert, Personality::Careful ) == 0.0f, "shield: RateWeapon( 10, ... ) is 0 (out of the table)" );
	Check( WeaponUsable( kClassPistol, 7, 7, 35, true ) && WeaponUsable( kClassMelee, 0, 0, 0, true ) && WeaponUsable( kClassRifle, 0, 30, 0, false ), "shield: every other class keeps its rule" );
	Check( !tf_weapon_registry::BotMayCarry( tf_weapon_registry::WeaponClass::Shield ), "shield: a bot never carries one by default (BotMayCarry stays false)" );
}

// P15ba.9: the blind rules, the blind fire, the retreat pick, the facing
void TestBotBlindLevel( void )
{
	const float img = 1.0f, T = 5.0f;		// a full-strength flash: 5 s
	Check( Near( BlindLevel( 0.0f, img, T ), 1.0f ) && Near( BlindLevel( 0.15f * 5.0f - 0.01f, img, T ), 1.0f ), "blind: level 1 at 0 and through the 15 % hold" );
	Check( BlindLevel( 0.4f * 5.0f, img, T ) > 0.2f && BlindLevel( 0.4f * 5.0f, img, T ) < 0.9f, "blind: the level at 40 % of the duration is between the white and the frame" );
	Check( BlindLevel( 0.99f * 5.0f, img, T ) > 0.0f && BlindLevel( 0.99f * 5.0f, img, T ) < 0.1f, "blind: the level at 99 % is almost 0" );
	Check( Near( BlindLevel( 5.0f, img, T ), 0.0f ) && Near( BlindLevel( 7.0f, img, T ), 0.0f ) && Near( BlindLevel( -1.0f, img, T ), 0.0f ), "blind: 0 at 100 %, after the duration and before the flash" );
	Check( Near( BlindLevel( 0.0f, 0.01f, T ), 0.0f ) && Near( BlindLevel( 0.0f, 0.0f, T ), 0.0f ), "blind: a strength below kMinStrength (0.01) has no level" );
	// the same curve as the human's: max( white, frame ) of the overlay
	bool same = true;
	for( int i = 0; i <= 20; i++ )
	{
		const float t = 0.25f * i * 0.9f;
		const tf_flashbang::Overlay o = tf_flashbang::OverlayAt( t, 0.8f, T );
		if( !Near( BlindLevel( t, 0.8f, T ), o.white > o.frame ? o.white : o.frame, 0.0001f ))
			same = false;
	}
	Check( same, "blind: BlindLevel is max( white, frame ) of the human overlay at every sampled time" );
	Check( SightAt( 0.5f ) == Sight::Blind && SightAt( 1.0f ) == Sight::Blind && SightAt( 0.4999f ) == Sight::Dazzled && SightAt( 0.15f ) == Sight::Dazzled
		&& SightAt( 0.1499f ) == Sight::Clear && SightAt( 0.0f ) == Sight::Clear, "blind: SightAt boundaries 0.5 and 0.15" );
	Check( DeafAt( 1.0f, 2.0f ) && !DeafAt( 2.0f, 2.0f ) && !DeafAt( 3.0f, 2.0f ) && !DeafAt( 0.0f, 0.0f ), "blind: DeafAt before, at and after the muffle end" );
	Check( Near( kDazzleReactionScale, 2.0f ) && TaskStack::DefaultDesire( TaskId::Retreat ) == 96.0f, "blind: the dazzle reaction x 2 and the Retreat desire 96" );
	Check( TaskStack::DefaultDesire( TaskId::Retreat ) > 90.0f && TaskStack::DefaultDesire( TaskId::Retreat ) < TaskStack::DefaultDesire( TaskId::EscapeFromBomb )
		&& TaskStack::DefaultDesire( TaskId::Retreat ) > TaskStack::DefaultDesire( TaskId::DefuseBomb ), "blind: Retreat 96 is above a fight while hit (90) and the defuse (95), below the bomb escape (100)" );
	TaskStack ts;
	ts.Push( TaskStack::Make( TaskId::FightEnemy, 3 ));
	ts.Push( TaskStack::Make( TaskId::Retreat, 3 ));
	Check( ts.Current().id == TaskId::Retreat, "blind: a pushed Retreat runs over the fight" );
	ts.Remove( TaskId::Retreat );
	Check( ts.Current().id == TaskId::FightEnemy, "blind: ... and the fight resumes when it is removed" );
}

void TestBotBlindFire( void )
{
	BlindFireIn in = { true, 30, 30, 0.0f, Personality::Normal };
	Check( BlindFireAllowed( in ), "blindfire: a 30-round rifle with a full clip and a winning roll fires" );
	in.maxClip = 20;
	Check( BlindFireAllowed( in ), "blindfire: a 20-round magazine is enough (kBlindFireMinMag)" );
	in.maxClip = 17;
	Check( !BlindFireAllowed( in ), "blindfire: a 17-round magazine (Glock) is not many bullets" );
	in.maxClip = 7;
	Check( !BlindFireAllowed( in ), "blindfire: a 7-round pistol does not" );
	in.maxClip = 1;
	Check( !BlindFireAllowed( in ), "blindfire: a 1-round weapon does not" );
	in = { true, 30, 10, 0.0f, Personality::Normal };
	Check( BlindFireAllowed( in ), "blindfire: clip 10 is enough" );
	in.clip = 9;
	Check( !BlindFireAllowed( in ), "blindfire: clip 9 is not" );
	in = { false, 30, 30, 0.0f, Personality::Normal };
	Check( !BlindFireAllowed( in ), "blindfire: not a gun (knife, grenade) never fires" );
	const Personality ps[3] = { Personality::Rusher, Personality::Normal, Personality::Careful };
	const float ch[3] = { 0.8f, 0.5f, 0.25f };
	bool rolls = true;
	for( int i = 0; i < 3; i++ )
	{
		BlindFireIn a = { true, 30, 30, ch[i] - 0.001f, ps[i] }, b = { true, 30, 30, ch[i], ps[i] };
		if( !Near( BlindFireChance( ps[i] ), ch[i] ) || !BlindFireAllowed( a ) || BlindFireAllowed( b ))
			rolls = false;
	}
	Check( rolls, "blindfire: Rusher 0.8, Normal 0.5, Careful 0.25: a roll just under wins, at the chance loses" );

	BlindBurstIn bi = { true, false, false, 30, 0.0f, 0, 4, 0.0f };
	BlindBurstOut o = DecideBlindBurst( bi );
	Check( o.attack && !o.stop && !o.startPause, "blindburst: blind, a clip, no friend: attack" );
	bi.blind = false;
	o = DecideBlindBurst( bi );
	Check( !o.attack && o.stop, "blindburst: not blind any more: stop" );
	bi = { true, true, false, 30, 0.0f, 0, 4, 0.0f };
	o = DecideBlindBurst( bi );
	Check( !o.attack && !o.stop, "blindburst: the round freeze: no attack (and no stop)" );
	bi = { true, false, true, 30, 0.0f, 0, 4, 0.0f };
	o = DecideBlindBurst( bi );
	Check( !o.attack && !o.stop, "blindburst: a friend in the line: no attack" );
	bi = { true, false, false, 4, 0.0f, 0, 4, 0.0f };
	o = DecideBlindBurst( bi );
	Check( !o.attack && o.stop, "blindburst: clip 4 (< 5): stop" );
	bi = { true, false, false, 5, 0.0f, 0, 4, 0.0f };
	Check( DecideBlindBurst( bi ).attack, "blindburst: clip 5 still fires" );
	bi = { true, false, false, 30, 1.0f, 4, 4, 0.0f };
	o = DecideBlindBurst( bi );
	Check( !o.attack && o.startPause, "blindburst: the burst count reached: start the pause" );
	bi = { true, false, false, 30, 0.2f, 0, 4, 0.6f };
	Check( !DecideBlindBurst( bi ).attack, "blindburst: the pause is running: no attack" );
	bi = { true, false, false, 30, 0.7f, 0, 4, 0.6f };
	Check( DecideBlindBurst( bi ).attack, "blindburst: the pause is over: attack" );
	Check( kBlindBurstMin == 3 && kBlindBurstMax == 5 && Near( kBlindPauseMin, 0.4f ) && Near( kBlindPauseMax, 0.8f ) && Near( kBlindSpreadDeg, 6.0f ), "blindburst: bursts of 3 to 5, pauses 0.4 to 0.8 s, spread 6 degrees" );
}

void TestBotRetreatPick( void )
{
	// dist, reachable, ladderOnPath, blockedFromThreat, awayDeg, threatDist
	RetreatCand c[6] = {};
	c[0] = { 30.0f, true, false, true, 10.0f, 500.0f };		// too near
	c[1] = { 300.0f, true, true, true, 10.0f, 600.0f };		// a ladder
	c[2] = { 300.0f, false, false, true, 10.0f, 600.0f };		// unreachable
	c[3] = { 300.0f, true, false, true, 120.0f, 100.0f };		// toward the threat
	Check( PickRetreatNode( c, 4 ) == -1, "retreat pick: too near, a ladder, unreachable and toward the threat are all rejected -> none" );
	c[4] = { 500.0f, true, false, true, 40.0f, 700.0f };		// cover, far
	c[5] = { 200.0f, true, false, true, 60.0f, 400.0f };		// cover, nearer
	Check( PickRetreatNode( c, 6 ) == 5, "retreat pick: the nearest cover wins" );
	c[4].blockedFromThreat = false;
	c[5].blockedFromThreat = false;
	Check( PickRetreatNode( c, 6 ) == 4, "retreat pick: no cover -> the largest distance from the threat" );
	c[4].blockedFromThreat = true;
	Check( PickRetreatNode( c, 6 ) == 4, "retreat pick: a cover node beats a nearer open one" );
	Check( PickRetreatNode( c, 0 ) == -1 && PickRetreatNode( nullptr, 0 ) == -1, "retreat pick: no candidates -> -1" );
	RetreatCand e = { 64.0f, true, false, false, 100.0f, 10.0f };
	Check( PickRetreatNode( &e, 1 ) == 0, "retreat pick: 64 u and away 100 degrees are the inclusive limits" );
	e.awayDeg = 100.5f;
	Check( PickRetreatNode( &e, 1 ) == -1, "retreat pick: away 100.5 degrees is toward the threat" );
}

void TestBotFacedLook( void )
{
	bool all = true;
	for( int mv = 0; mv < 360; mv += 10 )
		if( !Near( FacedLookYaw( true, true, 77.0f, (float)mv ), 77.0f ) || !Near( FacedLookYaw( false, true, 77.0f, (float)mv ), (float)mv ) || !Near( FacedLookYaw( true, false, 77.0f, (float)mv ), (float)mv ))
			all = false;
	Check( all, "faced look: the threat yaw when on and known, the move yaw otherwise (every move yaw 0..350)" );
	// a retreat: the threat fixed, the path turning through 360 degrees, the view turning at the Easy rate in 0.05 s steps for 4 s
	const float rate = RowFor( Difficulty::Easy ).turnRate;
	const float threatYaw = 0.0f;
	float view = 180.0f;		// the worst start: its back to the threat
	bool backed = false, backward = true;
	for( int i = 0; i < 80; i++ )
	{
		const float t = 0.05f * ( i + 1 );
		const float moveYaw = NormalizeAngle( 360.0f * t / 4.0f );
		view = TurnToward( view, FacedLookYaw( true, true, threatYaw, moveYaw ), rate * 1.5f, 0.05f );
		if( t > 1.0f && BackTurned( view, threatYaw ))
			backed = true;
		float fwd, side;
		MoveFromDirection( view, NormalizeAngle( threatYaw + 180.0f ), 147.5f, fwd, side );
		if( t > 1.0f && !( fwd < 0.0f ))
			backward = false;
	}
	Check( !backed, "faced look: the view is never more than 90 degrees off the threat after 1 s of a retreat (Easy turn rate)" );
	Check( backward, "faced look: walking away from the threat while facing him is backward input (forward < 0)" );
	Check( BackTurned( 180.0f, 0.0f ) && BackTurned( -91.0f, 0.0f ) && !BackTurned( 90.0f, 0.0f ) && !BackTurned( 0.0f, 0.0f ) && !BackTurned( 350.0f, 10.0f ), "faced look: BackTurned above 90 degrees only, across the wrap" );
}

// P15ba.10: bots carry and throw grenades
void TestBotGrenadeDecide( void )
{
	GrenadeIn base = {};
	base.live = true;
	base.opp = Opportunity::Hunt;
	base.willRoll = true;
	base.hasFrag = base.fragLanding = base.hasFlash = base.flashLanding = true;
	base.willPush = true;
	Check( DecideGrenade( base ) == GrenadeKind::Flash, "grenade decide: a hunt with both landings and a push after it throws the flashbang first" );
	GrenadeIn g = base;
	g.live = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: not a live round: none" );
	g = base; g.frozen = true;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: the round is frozen: none" );
	g = base; g.blind = true;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: the bot is blind: none" );
	g = base; g.busyTask = true;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: a task that must not be interrupted runs: none" );
	g = base; g.opp = Opportunity::None;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: no opportunity: none" );
	g = base; g.willRoll = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: the roll was lost: none" );
	g = base; g.flashLanding = false;
	Check( DecideGrenade( g ) == GrenadeKind::Frag, "grenade decide: no flash landing: the frag" );
	g = base; g.flashCooldown = true;
	Check( DecideGrenade( g ) == GrenadeKind::Frag, "grenade decide: the flashbang cools down: the frag" );
	g = base; g.hasFlash = false;
	Check( DecideGrenade( g ) == GrenadeKind::Frag, "grenade decide: no flashbang carried: the frag" );
	g = base; g.fragLanding = false;
	Check( DecideGrenade( g ) == GrenadeKind::Flash, "grenade decide: no frag landing: the flashbang" );
	g = base; g.fragLanding = false; g.flashLanding = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: no landing at all: none" );
	g = base; g.willPush = false;
	Check( DecideGrenade( g ) == GrenadeKind::Frag, "grenade decide: no push follows: the frag, never the flashbang" );
	g = base; g.willPush = false; g.fragCooldown = true;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: no push and the frag cools down: none" );
	g = base; g.opp = Opportunity::Group; g.willPush = false;
	Check( DecideGrenade( g ) == GrenadeKind::Frag, "grenade decide: a group is a frag even with both landings" );
	g.hasFrag = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: a group and no M61: none (never a flashbang at a group in view)" );
	g = base; g.opp = Opportunity::Shield;
	Check( DecideGrenade( g ) == GrenadeKind::Flash, "grenade decide: the shield opportunity (P15ba.8) decides like a hunt" );
	g = base; g.opp = Opportunity::Entry; g.fragLanding = false;
	Check( DecideGrenade( g ) == GrenadeKind::Flash, "grenade decide: an entry (P15ba.11) with a flash landing throws the flashbang" );
	g.flashLanding = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "grenade decide: an entry with no flash landing: none" );
	Check( !strcmp( OpportunityName( Opportunity::Entry ), "entry" ), "opportunity name: entry" );
	Check( !strcmp( OpportunityName( Opportunity::Route ), "route" ) && !strcmp( OpportunityName( Opportunity::Duel ), "duel" ) && !strcmp( GrenadeKindName( GrenadeKind::Flash ), "flash" ) && !strcmp( OpportunityName( Opportunity::None ), "none" ), "grenade decide: the log names" );
}

void TestBotFragSafe( void )
{
	const float r = 8.0f * 39.37f;		// the M61 blast radius, 314.96 u
	const float none[1] = { 9999.0f };
	Check( !FragSafe( 346.0f, r, none, 0 ), "frag safe: the bot at 346 u (radius + 32 = 346.96) is not safe" );
	Check( FragSafe( 347.0f, r, none, 0 ), "frag safe: the bot at 347 u is safe" );
	const float in1[1] = { 340.0f }, out1[1] = { 350.0f }, two[2] = { 400.0f, 300.0f };
	Check( !FragSafe( 400.0f, r, in1, 1 ), "frag safe: a teammate inside radius + 32 of the landing: not safe" );
	Check( FragSafe( 400.0f, r, out1, 1 ), "frag safe: a teammate outside: safe" );
	Check( !FragSafe( 400.0f, r, two, 2 ), "frag safe: the second teammate inside: not safe" );
	const float nanv[1] = { std::numeric_limits<float>::quiet_NaN() };
	Check( !FragSafe( std::numeric_limits<float>::quiet_NaN(), r, none, 0 ) && !FragSafe( 400.0f, r, nanv, 1 ), "frag safe: a NaN distance (the bot's or a teammate's) is never safe" );
}

void TestBotFlashLanding( void )
{
	const float R = 15.0f * 39.37f;		// the flashbang's 590.55 u
	FlashCand good = { true, 300.0f, true, false, true, 100.0f };
	FlashCand c[4];
	c[0] = good;
	Check( PickFlashLanding( c, 1, R ) == 0, "flash landing: bot eye blocked, enemy eye clear, no teammate, reachable: valid" );
	c[0] = good; c[0].botEyeBlocked = false; c[0].botEyeDist = 400.0f;
	Check( PickFlashLanding( c, 1, R ) == -1, "flash landing: the bot's eye is clear within 590 u: the bot would see the flash" );
	c[0].botEyeDist = 600.0f;
	Check( PickFlashLanding( c, 1, R ) == 0, "flash landing: the bot's eye is clear but beyond 590.55 u: valid" );
	c[0] = good; c[0].enemyEyeClear = false;
	Check( PickFlashLanding( c, 1, R ) == -1, "flash landing: the enemy's eye does not see the burst: not valid" );
	c[0] = good; c[0].teammateClearWithin = true;
	Check( PickFlashLanding( c, 1, R ) == -1, "flash landing: a teammate within 590 u with a clear eye line: not valid" );
	c[0] = good; c[0].reachable = false;
	Check( PickFlashLanding( c, 1, R ) == -1, "flash landing: the flight does not reach it: not valid" );
	c[0] = good; c[0].toEnemy = 200.0f;
	c[1] = good; c[1].toEnemy = 60.0f;
	c[2] = good; c[2].toEnemy = 30.0f; c[2].reachable = false;
	c[3] = good; c[3].toEnemy = 120.0f;
	Check( PickFlashLanding( c, 4, R ) == 1, "flash landing: the nearest valid one to the enemy wins (an unreachable nearer one is skipped)" );
	c[0] = good; c[0].toEnemy = std::numeric_limits<float>::quiet_NaN();
	Check( PickFlashLanding( c, 1, R ) == -1 && PickFlashLanding( c, 0, R ) == -1, "flash landing: a NaN distance and an empty list: none" );
}

// P15cj.1 (D11): a living ghost and his teammates are immune to the flash, so the self-safety tests (the thrower's own eye, a teammate's eye) are skipped; the enemy's eye and the reach stay
void TestFlashLandingImmune( void )
{
	const float R = 15.0f * 39.37f;
	FlashCand nearC = { false, 200.0f, true, true, true, 100.0f };		// the bot's eye is open 200 u away (within 590 u) and a teammate's eye is open too
	FlashCand c[4];
	c[0] = nearC;
	Check( PickFlashLanding( c, 1, R ) == -1 && PickFlashLanding( c, 1, R, false ) == -1, "flash landing immune: an open bot eye and an open teammate eye refuse the landing for an ordinary thrower" );
	Check( PickFlashLanding( c, 1, R, true ) == 0, "flash landing immune: a ghost thrower (immune, immune teammates) takes it" );
	c[0] = nearC; c[0].enemyEyeClear = false;
	Check( PickFlashLanding( c, 1, R, true ) == -1 && PickFlashLanding( c, 1, R, false ) == -1, "flash landing immune: the enemy's eye must still see the burst, immune or not" );
	c[0] = nearC; c[0].reachable = false;
	Check( PickFlashLanding( c, 1, R, true ) == -1 && PickFlashLanding( c, 1, R, false ) == -1, "flash landing immune: the flight must still reach it, immune or not" );
	c[0] = nearC; c[0].toEnemy = std::numeric_limits<float>::quiet_NaN();
	Check( PickFlashLanding( c, 1, R, true ) == -1, "flash landing immune: a NaN distance is never picked" );
	c[0] = nearC; c[0].toEnemy = 200.0f;
	c[1] = nearC; c[1].toEnemy = 60.0f;
	c[2] = nearC; c[2].toEnemy = 30.0f; c[2].reachable = false;
	c[3] = nearC; c[3].toEnemy = 120.0f;
	Check( PickFlashLanding( c, 4, R, true ) == 1, "flash landing immune: the nearest valid one to the enemy wins (an unreachable nearer one is skipped)" );
	Check( PickFlashLanding( c, 0, R, true ) == -1, "flash landing immune: an empty list: none" );
}

void TestFlashUseful( void )
{
	Check( FlashUseful( false ), "flash useful: a flashbang at a target that can be flashed is useful" );
	Check( !FlashUseful( true ), "flash useful: a flashbang at a target that is immune to it (a living ghost) is wasted" );
}

// P15cj.1 (D7), P15cu.3: the shield styles are gone (no ghost carries a shield); the trait names stay
void TestGhostTraitName( void )
{
	const Personality all[3] = { Personality::Normal, Personality::Rusher, Personality::Careful };
	Check( !strcmp( TraitName( Personality::Normal ), "neutral" ) && !strcmp( TraitName( Personality::Rusher ), "aggressive" ) && !strcmp( TraitName( Personality::Careful ), "defensive" ) && !strcmp( TraitName( (Personality)9 ), "?" ),
		"ghost trait: TraitName neutral / aggressive / defensive, anything else ?" );
	bool same = true;
	for( int i = 0; i < 3; i++ )
		same = same && !strcmp( TraitName( all[i] ), ZombieTraitName( all[i] ));
	Check( same, "ghost trait: ZombieTraitName and TraitName agree for all three" );
}

// P15cj.1 (D8): the approach step of a ghost bot, every rule in order
void TestGhostApproach( void )
{
	const float M = kUnitsPerMeter;
	GhostApproachIn in = { false, false, false, 15.0f * M, false, false };
	Check( NextGhostApproach( in ) == GhostApproachStep::Stalk, "ghost approach: no flash, not safe, 15 m -> Stalk (P15cf.10 as before)" );
	GhostApproachIn w = in; w.flashWaiting = true; w.hasFlash = false;
	Check( NextGhostApproach( w ) == GhostApproachStep::Flash, "ghost approach: waiting for the throw or the burst -> Flash, at any distance within the wait" );
	w.distU = 40.0f * M; w.attackSafe = true;
	Check( NextGhostApproach( w ) == GhostApproachStep::Flash, "ghost approach: the wait wins over every other rule (safe, far)" );
	GhostApproachIn f = in; f.hasFlash = true; f.distU = 12.0f * M;
	Check( NextGhostApproach( f ) == GhostApproachStep::Flash, "ghost approach: a flashbang not thrown yet at exactly 12 m (inclusive) -> Flash" );
	f.distU = 12.0f * M + 1.0f;
	Check( NextGhostApproach( f ) == GhostApproachStep::Stalk, "ghost approach: a flashbang, just beyond 12 m -> Stalk" );
	f.targetAware = true;
	Check( NextGhostApproach( f ) == GhostApproachStep::Stalk, "ghost approach: a flashbang beyond 12 m, the target aware -> Stalk (no shield step any more, P15cu.3)" );
	GhostApproachIn s = in; s.hasFlash = true; s.attackSafe = true; s.distU = 8.0f * M;
	Check( NextGhostApproach( s ) == GhostApproachStep::Flash, "ghost approach: safe to charge but the flashbang is not thrown: Flash first" );
	s.flashDone = true;
	Check( NextGhostApproach( s ) == GhostApproachStep::Charge, "ghost approach: the flash given up or thrown and safe -> Charge" );
	s.flashDone = false; s.hasFlash = false;
	Check( NextGhostApproach( s ) == GhostApproachStep::Charge, "ghost approach: no flashbang and safe -> Charge" );
	GhostApproachIn fr = in; fr.distU = 21.0f * M; fr.attackSafe = true;
	Check( NextGhostApproach( fr ) == GhostApproachStep::Stalk, "ghost approach: beyond the 20 m approach range, even when safe -> Stalk" );
	fr.distU = 20.0f * M;
	Check( NextGhostApproach( fr ) == GhostApproachStep::Charge, "ghost approach: exactly 20 m (inclusive), safe, no flash -> Charge" );
	GhostApproachIn nan = in; nan.distU = std::numeric_limits<float>::quiet_NaN(); nan.hasFlash = true; nan.flashWaiting = true;
	Check( NextGhostApproach( nan ) == GhostApproachStep::Stalk, "ghost approach: a NaN distance -> Stalk" );
	Check( !strcmp( GhostApproachStepName( GhostApproachStep::Stalk ), "stalk" ) && !strcmp( GhostApproachStepName( GhostApproachStep::Flash ), "flash" ) && !strcmp( GhostApproachStepName( GhostApproachStep::Charge ), "charge" ), "ghost approach: the step names" );
	Check( kGhostApproachM == kSafeRunM && kGhostFlashM == 12.0f && kGhostFlashWaitMax == 3.0f && kGhostFlashSearchS == 2.0f, "ghost approach: the constants (20 m, 12 m, 3 s, 2 s)" );
}

// P15cl.4 (D2): the guessed blindness left, from what the bot knows only
void TestGuessBlindLeft( void )
{
	const float M = kUnitsPerMeter;
	const tf_grenade::Def *fl = tf_grenade::DefFor( WEAPON_FLASHBANG );
	Check( fl != nullptr, "guess blind: the flashbang row exists" );
	if( !fl )
		return;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float openLeft = GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, 0.0f, false, 0.0f } );
	Check( openLeft > 3.0f && openLeft <= kGuessBlindShare * fl->effectTime + 0.001f, "guess blind: 2 m, open, at the burst -> about 0.8 x the effect time (3 to 4 s)" );
	Check( GuessBlindLeft( *fl, GuessBlindIn{ 14.0f * M, 0.0f, false, 0.0f } ) == 0.0f, "guess blind: 14 m (strength under 0.5) -> 0" );
	const float walled = GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, 0.3f * M, false, 0.0f } );
	Check( walled == openLeft, "guess blind: wall thickness alone does not change the screen effect (only a blocked eye line does, the flashbang rule)" );
	Check( GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, 0.0f, true, 0.0f } ) == 0.0f, "guess blind: the eye line blocked -> 0" );
	const float later = GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, 0.0f, false, 1.0f } );
	Check( fabsf( ( openLeft - later ) - 1.0f ) < 0.001f, "guess blind: each second since the burst takes a second off" );
	Check( GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, 0.0f, false, 10.0f } ) == 0.0f, "guess blind: past the end -> 0" );
	Check( GuessBlindLeft( *fl, GuessBlindIn{ nan, 0.0f, false, 0.0f } ) == 0.0f && GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, nan, false, 0.0f } ) == 0.0f
		&& GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, 0.0f, false, nan } ) == 0.0f, "guess blind: a NaN input -> 0" );
	Check( GuessBlindLeft( *fl, GuessBlindIn{ -1.0f, 0.0f, false, 0.0f } ) == 0.0f && GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, -1.0f, false, 0.0f } ) == 0.0f
		&& GuessBlindLeft( *fl, GuessBlindIn{ 2.0f * M, 0.0f, false, -1.0f } ) == 0.0f, "guess blind: a negative input -> 0" );
	Check( kGuessBlindMin == 0.5f && kGuessBlindShare == 0.8f && kFlashChargeM == 15.0f && kFlashChargeSlack == 0.5f && kBurstNoticeM == 25.0f, "guess blind: the constants (0.5, 0.8, 15 m, 0.5 s, 25 m)" );
}

// P15cl.4 (D2): is the run to a guessed-blind player worth it
void TestFlashChargeWorth( void )
{
	const float M = kUnitsPerMeter;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( FlashChargeWorth( 15.0f * M, 10.0f ), "flash charge: exactly 15 m with plenty of time -> worth (inclusive)" );
	Check( !FlashChargeWorth( 15.1f * M, 10.0f ), "flash charge: 15.1 m -> not worth" );
	const float runS = 10.0f * M / tf_speed::kGhostRunSpeed;
	Check( FlashChargeWorth( 10.0f * M, runS + kFlashChargeSlack + 0.01f ), "flash charge: it arrives with the slack to spare -> worth" );
	Check( !FlashChargeWorth( 10.0f * M, runS + kFlashChargeSlack - 0.05f ), "flash charge: it arrives after the guessed blindness ends -> not worth" );
	Check( !FlashChargeWorth( 1.0f * M, 0.0f ) && !FlashChargeWorth( 1.0f * M, -1.0f ), "flash charge: no time left -> not worth" );
	Check( !FlashChargeWorth( nan, 5.0f ) && !FlashChargeWorth( 5.0f * M, nan ) && !FlashChargeWorth( -1.0f, 5.0f ), "flash charge: NaN or a negative path -> not worth" );
}

// P15cl.5 (L5.1): the ghost groups
void TestGhostGroups( void )
{
	const float M = kUnitsPerMeter;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	int g[8];
	GhostGroupPos two[2] = { { 0, 0, 0 }, { 7.9f * M, 0, 0 } };
	Check( GhostGroups( two, 2, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 1 && g[0] == g[1], "groups: two ghosts 7.9 m apart -> one group" );
	two[1].x = 8.1f * M;
	Check( GhostGroups( two, 2, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 2 && g[0] != g[1], "groups: 8.1 m apart -> two groups" );
	two[1].x = 8.0f * M;
	Check( GhostGroups( two, 2, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 1, "groups: exactly 8 m -> linked (inclusive)" );
	GhostGroupPos chain[3] = { { 0, 0, 0 }, { 7.0f * M, 0, 0 }, { 14.0f * M, 0, 0 } };
	Check( GhostGroups( chain, 3, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 1 && g[0] == g[2], "groups: a chain of 3 at 7 m steps -> one group" );
	GhostGroupPos hi[2] = { { 0, 0, 0 }, { 2.0f * M, 0, 100.0f } };
	Check( GhostGroups( hi, 2, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 2, "groups: 100 u apart in height -> two groups" );
	hi[1].z = 95.0f;
	Check( GhostGroups( hi, 2, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 1, "groups: 95 u apart in height -> one group" );
	GhostGroupPos nn[3] = { { 0, 0, 0 }, { nan, 0, 0 }, { 1.0f * M, 0, 0 } };
	const int cnt = GhostGroups( nn, 3, kGhostGroupLinkM * M, kGhostGroupDzU, g );
	Check( cnt == 2 && g[0] == g[2] && g[1] != g[0], "groups: a NaN position is alone" );
	Check( GhostGroups( nn, 0, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 0, "groups: n = 0 -> 0" );
	Check( GhostGroups( nn, 1, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 1 && g[0] == 0, "groups: one ghost -> one group of 1, id 0" );
	GhostGroupPos ids[4] = { { 0, 0, 0 }, { 100.0f * M, 0, 0 }, { 1.0f * M, 0, 0 }, { 101.0f * M, 0, 0 } };
	Check( GhostGroups( ids, 4, kGhostGroupLinkM * M, kGhostGroupDzU, g ) == 2 && g[0] == 0 && g[1] == 1 && g[2] == 0 && g[3] == 1, "groups: ids 0.. in order of the first member" );
}

// P15cl.5 (L5.3): who attacks whom
void TestPickGroupTarget( void )
{
	const float M = kUnitsPerMeter;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	float d[2] = { 5.0f * M, 8.0f * M }, left[2] = { 3.0f, 3.0f };
	int a[2] = { 0, 0 };
	Check( PickGroupTarget( d, a, left, 2 ) == 0, "pick: nobody attacks yet -> the nearest" );
	a[0] = 1;
	Check( PickGroupTarget( d, a, left, 2 ) == 0, "pick: one attacker on the nearest -> still the nearest (cap is 2)" );
	a[0] = 2;
	Check( PickGroupTarget( d, a, left, 2 ) == 1, "pick: the nearest has 2 attackers -> the second player (spread)" );
	a[1] = 2;
	Check( PickGroupTarget( d, a, left, 2 ) == 0, "pick: both have 2 -> the nearest" );
	a[0] = 0; a[1] = 0; left[0] = 0.0f;
	Check( PickGroupTarget( d, a, left, 2 ) == 1, "pick: the nearest has no time left -> never picked" );
	left[1] = 0.0f;
	Check( PickGroupTarget( d, a, left, 2 ) == -1, "pick: nobody reachable in time -> -1" );
	Check( PickGroupTarget( d, a, left, 0 ) == -1, "pick: empty -> -1" );
	float t[2] = { 5.0f * M, 5.0f * M }, l2[2] = { 2.0f, 2.0f };
	Check( PickGroupTarget( t, a, l2, 2 ) == 0, "pick: a tie -> the lower index" );
	float dn[2] = { nan, 5.0f * M };
	Check( PickGroupTarget( dn, a, l2, 2 ) == 1, "pick: a NaN distance is never picked" );
	Check( kGroupAttackersPerSf == 2, "pick: the cap is 2 attackers per player" );
}

// P15cl.5 (L5.4): the group charge although watchers see a member
void TestGroupChargeSafe( void )
{
	Check( !GroupChargeSafe( 1, 0 ) && !GroupChargeSafe( 0, 0 ), "group charge: fewer than 2 members -> false" );
	Check( GroupChargeSafe( 2, 0 ) && GroupChargeSafe( 2, 1 ), "group charge: 2 vs 0 and 2 vs 1 -> true" );
	Check( !GroupChargeSafe( 2, 2 ) && !GroupChargeSafe( 2, 3 ), "group charge: 2 vs 2 -> false (needs more members than watchers)" );
	Check( GroupChargeSafe( 3, 2 ) && !GroupChargeSafe( 3, 3 ), "group charge: 3 vs 2 -> true, 3 vs 3 -> false" );
	Check( !GroupChargeSafe( 3, -1 ), "group charge: a negative count -> false" );
}

// P15cl.5 (L5.5): which member throws the group's flash
void TestGroupFlashStartAsk( void )
{
	const float M = kUnitsPerMeter;
	float d[3] = { 9.0f * M, 6.0f * M, 3.0f * M };
	bool h[3] = { true, true, false };
	Check( GroupFlashStartAsk( d, h, 3, false ) == 1, "flash start: the nearest member that holds a flashbang throws" );
	Check( GroupFlashStartAsk( d, h, 3, true ) == -1, "flash start: the group's flash is on the way -> nobody" );
	h[0] = h[1] = false;
	Check( GroupFlashStartAsk( d, h, 3, false ) == -1, "flash start: nobody holds a flashbang -> none" );
	float farD[2] = { 12.0f * M, 12.1f * M };
	bool both[2] = { true, true };
	Check( GroupFlashStartAsk( farD, both, 2, false ) == 0, "flash start: exactly 12 m counts" );
	farD[0] = 12.1f * M;
	Check( GroupFlashStartAsk( farD, both, 2, false ) == -1, "flash start: beyond 12 m -> none" );
	Check( GroupFlashStartAsk( farD, both, 0, false ) == -1, "flash start: no members -> none" );
}

// P15cl.4 (D4): the guess-blind rule of the approach step
void TestGhostApproachGuessBlind( void )
{
	const float M = kUnitsPerMeter;
	GhostApproachIn gb = { true, false, false, 14.0f * M, false, true, true };
	Check( NextGhostApproach( gb ) == GhostApproachStep::Charge, "ghost approach guess: guessed blind at 14 m -> Charge, even with an unthrown flashbang and an unsafe test" );
	GhostApproachIn w = { true, false, true, 14.0f * M, false, true, true };
	Check( NextGhostApproach( w ) == GhostApproachStep::Flash, "ghost approach guess: a flash wait in progress still wins -> Flash" );
	GhostApproachIn e = { false, false, false, 15.0f * M, false, true, true };
	Check( NextGhostApproach( e ) == GhostApproachStep::Charge, "ghost approach guess: exactly 15 m (inclusive) -> Charge" );
	e.distU = 15.0f * M + 1.0f;
	Check( NextGhostApproach( e ) == GhostApproachStep::Stalk, "ghost approach guess: beyond 15 m -> the old order (Stalk)" );
	GhostApproachIn n = { false, false, false, 14.0f * M, false, true, false };
	Check( NextGhostApproach( n ) == GhostApproachStep::Stalk, "ghost approach guess: guessBlind false -> the old order (Stalk)" );
	GhostApproachIn d = { false, false, false, 14.0f * M, false, true };
	Check( !d.guessBlind, "ghost approach guess: the appended field defaults to false" );
	GhostApproachIn nan = { false, false, false, std::numeric_limits<float>::quiet_NaN(), false, true, true };
	Check( NextGhostApproach( nan ) == GhostApproachStep::Stalk, "ghost approach guess: a NaN distance -> Stalk" );
}

void TestBotGrenadePitch( void )
{
	const int ids[2] = { WEAPON_M61, WEAPON_FLASHBANG };
	const float eyeH = 64.0f;
	bool allMeet = true, anyReach = false, reachNear = true;
	float worst = 0.0f;
	for( int w = 0; w < 2; w++ )
		for( float h = 150.0f; h <= 450.0f; h += 50.0f )
			for( float dz = -64.0f; dz <= 64.0f; dz += 64.0f )
			{
				float pitch = 0.0f;
				const bool ok = GrenadeViewPitch( ids[w], eyeH, h, dz, pitch );
				if( !ok )
				{
					if( h <= 350.0f && dz <= 0.0f )
						reachNear = false;
					continue;
				}
				anyReach = true;
				Vec3 pts[41];
				const Vec3 eye = { 0.0f, 0.0f, eyeH };
				const int n = GrenadeArc( ids[w], eyeH, eye, pitch, 0.0f, pts, 41 );
				float zAt = 1e9f;
				for( int i = 1; i < n; i++ )
					if( pts[i - 1].x < h && pts[i].x >= h )
						zAt = pts[i - 1].z + ( pts[i].z - pts[i - 1].z ) * ( h - pts[i - 1].x ) / ( pts[i].x - pts[i - 1].x );
				const float err = fabsf( zAt - ( eyeH + dz ));
				if( err > worst ) worst = err;
				if( !( err <= 8.0f )) allMeet = false;
			}
	{
		// P15ba.11: the lob (the high arc) meets the same point as the low arc, with a steeper launch, and stays up longer
		bool lobMeets = true, lobSteeper = true, anyLob = false;
		for( int w = 0; w < 2; w++ )
			for( float h = 200.0f; h <= 400.0f; h += 50.0f )
			{
				float low = 0.0f, high = 0.0f;
				if( !GrenadeViewPitch( ids[w], eyeH, h, 0.0f, low ) || !GrenadeViewPitch( ids[w], eyeH, h, 0.0f, high, true ))
					continue;
				anyLob = true;
				Vec3 pts[61];
				const Vec3 eye = { 0.0f, 0.0f, eyeH };
				const int n = GrenadeArcLong( ids[w], eyeH, eye, high, 0.0f, pts, 61 );
				float zAt = 1e9f;
				for( int i = 1; i < n; i++ )
					if( pts[i - 1].x < h && pts[i].x >= h )
						zAt = pts[i - 1].z + ( pts[i].z - pts[i - 1].z ) * ( h - pts[i - 1].x ) / ( pts[i].x - pts[i - 1].x );
				if( !( fabsf( zAt - eyeH ) <= 8.0f ))
					lobMeets = false;
				if( !( high < low ))		// engine sign: more negative = more upward
					lobSteeper = false;
			}
		Check( anyLob && lobMeets, "grenade pitch (P15ba.11): the lob arc meets the target point" );
		Check( lobSteeper, "grenade pitch (P15ba.11): the lob launches steeper than the low arc" );
	}
	Check( anyReach && reachNear, "grenade pitch: the M61 and the flashbang reach every point up to 350 u at or below the eye (and some farther)" );
	Check( allMeet, "grenade pitch: the real flight at the returned pitch meets the height of the point within 8 u of the asked distance (M61, flashbang, 150-450 u, dz -64 / 0 / 64)" );
	float p = 0.0f;
	Check( !GrenadeViewPitch( WEAPON_M61, eyeH, 600.0f, -64.0f, p ) && !GrenadeViewPitch( WEAPON_FLASHBANG, eyeH, 600.0f, -64.0f, p ), "grenade pitch: 600 u is beyond the 12 m throw: false" );
	Check( !GrenadeViewPitch( 0, eyeH, 300.0f, -64.0f, p ) && !GrenadeViewPitch( WEAPON_M61, eyeH, 0.0f, -64.0f, p ) && !GrenadeViewPitch( WEAPON_M61, eyeH, std::numeric_limits<float>::quiet_NaN(), -64.0f, p ), "grenade pitch: not a grenade, zero or NaN distance: false" );
	Vec3 pts[41];
	const Vec3 eye = { 0.0f, 0.0f, 64.0f };
	Check( GrenadeArc( 0, eyeH, eye, 0.0f, 0.0f, pts, 41 ) == 0 && GrenadeArc( WEAPON_M61, eyeH, eye, 0.0f, 0.0f, pts, 0 ) == 0 && GrenadeArc( WEAPON_M61, eyeH, eye, 0.0f, 0.0f, pts, 10 ) == 10 && GrenadeArc( WEAPON_M61, eyeH, eye, 0.0f, 0.0f, pts, 100 ) == 41, "grenade arc: no grenade or no room: 0 points; the cap is 41 points (2 s)" );
	const Vec3 from = { 0.0f, 0.0f, 64.0f }, land = { 400.0f, 0.0f, 0.0f };
	const Vec3 aim = AimPointFor( from, land );
	Check( Near( aim.x, 340.0f ) && Near( aim.y, 0.0f ) && Near( aim.z, 0.0f ), "aim point: the landing pulled 15 % of the horizontal distance toward the thrower" );
	Check( worst >= 0.0f, "grenade pitch: the worst height error is a number" );
}

void TestBotThrowWill( void )
{
	Check( Near( ThrowWill( Difficulty::Easy ), 0.4f ) && Near( ThrowWill( Difficulty::Normal ), 0.75f ) && Near( ThrowWill( Difficulty::Hard ), 0.9f ) && Near( ThrowWill( Difficulty::Expert ), 1.0f ), "throw will (P15ba.11): Easy 0.4, Normal 0.75, Hard 0.9, Expert 1.0" );
	Check( ThrowWill( Difficulty::Easy ) < ThrowWill( Difficulty::Normal ) && ThrowWill( Difficulty::Normal ) < ThrowWill( Difficulty::Hard ) && ThrowWill( Difficulty::Hard ) < ThrowWill( Difficulty::Expert ), "throw will: harder bots throw more often" );
	{
		// P15ba.11: the tuning constants keep their meaning (the M61 and flashbang human-set values are not among them)
		const float fragBlast = M61_BLAST_RADIUS_M * 39.37f, flashBlast = FLASHBANG_BLAST_RADIUS_M * 39.37f;
		Check( kFragCandRadius < fragBlast, "tuning: a frag landing ahead stays inside the blast radius of the enemy's position" );
		Check( kFlashCandRadius < flashBlast, "tuning: a flash landing stays inside the flash radius of the enemy's position" );
		Check( kKnownFresh > kHeardFresh && kKnownFresh >= 6.0f && kRouteLookAhead >= kRoutePassDist && kHuntMatchRadius >= 300.0f, "tuning: known positions are trusted at least as long as before, the route and hunt windows are at least as wide" );
		Check( EntryRole( Role::Rush ) && EntryRole( Role::Hunt ) && EntryRole( Role::Search ) && EntryRole( Role::Escort ) && EntryRole( Role::Fetch ), "entry flash: the pushing roles" );
		Check( !EntryRole( Role::None ) && !EntryRole( Role::Carry ) && !EntryRole( Role::Guard ) && !EntryRole( Role::Defend ) && !EntryRole( Role::Defuse ) && !EntryRole( Role::VipEscape ), "entry flash: never the planter, the guard, the defender, the defuser or the VIP" );
		Check( kEntryMinAhead > 0.0f && kEntryMaxAhead > kEntryMinAhead && kEntryMaxAhead < 2.0f * flashBlast && kEntryWill > 0.0f && kEntryWill <= 1.0f && kEntryRollGap > 0.0f && kEntryMinFlash >= 1 && kEntryMinFlash <= 2, "entry flash: a window ahead inside the flash reach, a share of the willingness, a flashbang or two needed" );
		Check( kDuelMinTime > 0.0f && kRetryAfterFail > 0.0f && kRetryAfterFail <= 2.0f && kFragCandTries >= 1 && kFragCandTries <= 12, "tuning: positive duel time and retry, a bounded number of traced frag aims" );
	}
	Check( TaskStack::DefaultDesire( TaskId::ThrowGrenade ) == 88.0f && TaskStack::DefaultDesire( TaskId::ThrowGrenade ) > TaskStack::DefaultDesire( TaskId::FightEnemy ) && TaskStack::DefaultDesire( TaskId::ThrowGrenade ) < TaskStack::DefaultDesire( TaskId::PlantBomb ), "throw task: desire 88, above a fight (85), below the plant (89)" );
	Check( kPushDesire == 89.0f && kPushDesire > TaskStack::DefaultDesire( TaskId::ThrowGrenade ), "throw task: the push desire is 89" );
}

void TestBotSpotTaken( void )
{
	TeamSpot s[2] = { { { 0.0f, 0.0f, 0.0f }, 10.0f }, { { 1000.0f, 0.0f, 0.0f }, 3.0f } };
	const Vec3 near1 = { 299.0f, 0.0f, 0.0f }, far1 = { 301.0f, 0.0f, 0.0f }, other = { 1000.0f, 0.0f, 0.0f };
	Check( SpotTaken( s, 2, near1, 5.0f ), "team spot: inside 300 u of a live spot: taken" );
	Check( !SpotTaken( s, 2, far1, 5.0f ), "team spot: outside 300 u: free" );
	Check( !SpotTaken( s, 2, other, 5.0f ), "team spot: an expired spot (until 3 s at 5 s): free" );
	Check( !SpotTaken( s, 0, near1, 5.0f ), "team spot: an empty table: free" );
	Check( kTeamSpotTime == 4.0f && kTeamSpotRadius == 300.0f && kThrowCooldown == 8.0f, "team spot: 4 s, 300 u; own cooldown 8 s" );
}

void TestBotGrenadeGive( void )
{
	const int none[2] = { 0, 0 }, one[2] = { 1, 1 }, max[2] = { 2, 2 };
	GrenadeCounts c = BotGrenadeCounts( false, false, false, none, max );
	Check( c.frag == 2 && c.flash == 2, "grenade give: a bot carries 2 M61 and 2 flashbangs" );
	c = BotGrenadeCounts( true, false, false, none, max );
	Check( c.frag == 0 && c.flash == 2, "grenade give: the as_ ban: no M61, 2 flashbangs" );
	c = BotGrenadeCounts( false, true, false, none, max );
	Check( c.frag == 0 && c.flash == 0, "grenade give: a melee-only map: nothing" );
	c = BotGrenadeCounts( true, false, true, one, max );
	Check( c.frag == 1 && c.flash == 1, "grenade give: the VIP keeps his fixed kit (1 + 1)" );
	c = BotGrenadeCounts( false, false, false, one, max );
	Check( c.frag == 2 && c.flash == 2, "grenade give: a survivor holding 1 + 1 is topped up to 2 + 2" );
	const int full[2] = { 2, 2 };
	c = BotGrenadeCounts( false, false, false, full, max );
	Check( c.frag == 2 && c.flash == 2, "grenade give: never above the max carry" );
	c = BotGrenadeCounts( true, true, false, none, max );
	Check( c.frag == 0 && c.flash == 0, "grenade give: banned on a melee-only map: nothing" );
}

// P15cf.6 (D6.4): a Rebel bot of a Ghost match gets no frag and exactly 1 flashbang
void TestBotGrenadeCountsHostage( void )		// P15cv.2 (H131, H133): a Rebel bot of a hostage round gets no grenade (a ghost bot his flashbang), a Special Force bot the frag and the flashbang
{
	const int none[2] = { 0, 0 }, max[2] = { 2, 2 };
	GrenadeCounts c = BotGrenadeCounts( true, false, false, none, max, false, true );
	Check( c.frag == 0 && c.flash == 0, "hostage grenades: the Rebel bot gets no frag and no flashbang (H131)" );
	c = BotGrenadeCounts( true, false, false, none, max, true, true );
	Check( c.frag == 0 && c.flash == 1, "hostage grenades: a ghost bot gets exactly 1 flashbang and no frag (P15cu.3)" );
	c = BotGrenadeCounts( false, false, false, none, max, false, false );
	Check( c.frag == 2 && c.flash == 2, "hostage grenades: the Special Force bot gets 2 frags and 2 flashbangs (H133)" );
	const int heldFlash[2] = { 0, 1 };
	c = BotGrenadeCounts( true, false, false, heldFlash, max, false, true );
	Check( c.frag == 0 && c.flash == 1, "hostage grenades: a flashbang the Rebel bot holds is not topped up (the spawn clears it)" );
	c = BotGrenadeCounts( false, true, false, none, max, false, false );
	Check( c.frag == 0 && c.flash == 0, "hostage grenades: melee only keeps both at 0" );
}

// P15cv.2 (H133, D4): a Special Force bot never throws a frag whose blast (the radius plus the safety margin) would reach a hostage at the planned landing point
void TestGrenadeHostageBlast( void )
{
	const float radius = 5.0f * 39.37f;
	const float reach = radius + kFragSafetyMargin;
	const float land[3] = { 0, 0, 0 };
	float inside[1][3] = { { reach - 1.0f, 0, 0 } };
	float outside[1][3] = { { reach + 1.0f, 0, 0 } };
	Check( HostageNearBlast( land, inside, 1, reach ), "P15cv.2 frag near a hostage: a hostage 1 u inside radius + margin holds the throw" );
	Check( !HostageNearBlast( land, outside, 1, reach ), "P15cv.2 frag near a hostage: a hostage 1 u outside radius + margin does not" );
	Check( HostageNearBlast( land, outside, 1, reach + 2.0f ) && !HostageNearBlast( land, inside, 0, reach ), "P15cv.2 frag near a hostage: the radius is the limit, no hostage never holds" );
	float one[1][3] = { { radius + 10.0f, 0, 0 } };
	Check( !HostageNearBlast( land, one, 1, radius ) && HostageNearBlast( land, one, 1, reach ), "P15cv.2 frag near a hostage: a hostage in the margin only is held by radius + margin, not by the radius alone" );
}

void TestBotGrenadeCountsGhost( void )
{
	const int none[2] = { 0, 0 }, two[2] = { 2, 2 }, max[2] = { 2, 2 };
	GrenadeCounts c = BotGrenadeCounts( true, false, false, none, max, true );
	Check( c.frag == 0 && c.flash == 1, "ghost bot grenades: no M61, exactly 1 flashbang (held 0)" );
	c = BotGrenadeCounts( true, false, false, two, max, true );
	Check( c.frag == 0 && c.flash == 1, "ghost bot grenades: the target is 1 flashbang whatever it held (held 2 + 2)" );
	c = BotGrenadeCounts( false, false, false, none, max, false );
	Check( c.frag == 2 && c.flash == 2, "ghost bot grenades: ghostRebel false keeps today's 2 + 2" );
	c = BotGrenadeCounts( false, false, false, none, max );
	Check( c.frag == 2 && c.flash == 2, "ghost bot grenades: the default argument is false" );
}

// P15bv.4 (human 2026-12-16): the grenade carry is 5 for a human, a bot never holds more than 2 of a type
void TestBotGrenadeCarry( void )
{
	Check( kBotGrenadeCarry == 2 && tf_grenade::kMaxPerSlot == 5, "P15bv.4 bot carry: bots carry at most 2, the grenade types 5" );
	Check( GrenadeCarryFor( true, 5 ) == 2 && GrenadeCarryFor( false, 5 ) == 5 && GrenadeCarryFor( true, 1 ) == 1 && GrenadeCarryFor( false, 1 ) == 1, "P15bv.4 bot carry: a bot is capped at 2, a human keeps the type's cap, a type that carries 1 stays 1" );
	const int none[2] = { 0, 0 }, cap[2] = { GrenadeCarryFor( true, 5 ), GrenadeCarryFor( true, 5 ) }, five[2] = { 5, 5 };
	GrenadeCounts c = BotGrenadeCounts( false, false, false, none, cap );
	Check( c.frag == 2 && c.flash == 2, "P15bv.4 bot carry: the round give with the cap of 5 still gives a bot 2 + 2" );
	c = BotGrenadeCounts( false, false, false, five, cap );
	Check( c.frag == 5 && c.flash == 5, "P15bv.4 bot carry: a bot already holding 5 is never stripped by the round give (and never topped up)" );
}

// ---- P15ba.8: bots and the shield ----
int ShIdOf( const char *classname )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( classname );
	return e ? e->weaponId : -1;
}

bool IsGunRow( const tf_weapon_registry::WeaponEntry &e )
{
	using tf_weapon_registry::WeaponClass;
	return e.weaponClass == WeaponClass::Pistol || e.weaponClass == WeaponClass::Shotgun || e.weaponClass == WeaponClass::Rifle || e.weaponClass == WeaponClass::MarksmanRifle
		|| e.weaponClass == WeaponClass::SniperRifle || e.weaponClass == WeaponClass::SubmachineGun;
}

void TestBotShieldParts( void )
{
	BodyPart p = BodyPart::Count;
	bool all = true;
	for( int hg = 1; hg <= 7; hg++ )
		all = all && PartOfHitgroup( hg, p ) && (int)p == hg - 1;
	Check( all, "shield parts: hit groups 1..7 map to head, chest, stomach, left arm, right arm, left leg, right leg" );
	bool none = !PartOfHitgroup( 0, p ) && !PartOfHitgroup( 8, p ) && !PartOfHitgroup( 9, p ) && !PartOfHitgroup( -1, p ) && !PartOfHitgroup( 100, p );
	Check( none, "shield parts: hit group 0 (generic), 8 (the CS shield) and anything else are no body part" );
	Check( !strcmp( PartName( BodyPart::Head ), "head" ) && !strcmp( PartName( BodyPart::Chest ), "chest" ) && !strcmp( PartName( BodyPart::Stomach ), "stomach" )
		&& !strcmp( PartName( BodyPart::LeftArm ), "left-arm" ) && !strcmp( PartName( BodyPart::RightArm ), "right-arm" ) && !strcmp( PartName( BodyPart::LeftLeg ), "left-leg" )
		&& !strcmp( PartName( BodyPart::RightLeg ), "right-leg" ) && !strcmp( PartName( BodyPart::Count ), "-" ), "shield parts: the part names" );
	Check( PickExposedPart( 0, true ) == -1 && PickExposedPart( 0, false ) == -1, "shield parts: nothing exposed -> -1" );
	Check( PickExposedPart( 1u << 0, true ) == 0 && PickExposedPart( 1u << 0, false ) == 0, "shield parts: only the head exposed -> the head, either roll" );
	Check( PickExposedPart(( 1u << 0 ) | ( 1u << 1 ), true ) == 0 && PickExposedPart(( 1u << 0 ) | ( 1u << 1 ), false ) == 1, "shield parts: head and chest: the head with the roll, the chest without" );
	Check( PickExposedPart(( 1u << 5 ) | ( 1u << 6 ), false ) == 5 && PickExposedPart( 1u << 6, true ) == 6, "shield parts: legs only -> a leg" );
	Check( PickExposedPart( 0x7Fu, false ) == 1 && PickExposedPart( 0x7Eu, false ) == 1 && PickExposedPart( 0x7Cu, false ) == 2 && PickExposedPart( 0x78u, false ) == 3
		&& PickExposedPart( 0x70u, false ) == 4 && PickExposedPart( 0x60u, false ) == 5 && PickExposedPart( 0x7Fu, true ) == 0, "shield parts: the full order chest, stomach, left arm, right arm, left leg, right leg, head" );
	Check( PickExposedPart( 0x80u, false ) == -1, "shield parts: bits above the seven parts are ignored" );
}

void TestBotShieldThroughWeapons( void )
{
	const int awp = ShIdOf( "weapon_awp" );
	Check( ThroughShieldDamage( awp, 0.0f, 80 ) == 35 && ThroughShieldDamage( awp, 500.0f, 80 ) == 33 && ThroughShieldDamage( awp, 1500.0f, 80 ) == 31 && ThroughShieldDamage( awp, 8192.0f, 80 ) == 17,
		"through shield: the AWP does 35 / 33 / 31 / 17 at 0 / 500 / 1500 / 8192 u" );
	Check( ThroughShieldDamage( awp, 8193.0f, 80 ) == 0 && ThroughShieldDamage( awp, 20000.0f, 80 ) == 0, "through shield: nothing beyond the AWP's 8192 u range" );
	Check( ThroughShieldDamage( awp, 0.0f, 0 ) == 115 && ThroughShieldDamage( awp, 0.0f, 114 ) == 1 && ThroughShieldDamage( awp, 0.0f, 115 ) == 0 && ThroughShieldDamage( awp, 0.0f, 200 ) == 0, "through shield: reduction 0 = the full damage; reduction >= damage = 0" );
	Check( ThroughShieldDamage( awp, NAN, 80 ) == 0 && ThroughShieldDamage( awp, -50.0f, 80 ) == 35, "through shield: a NaN distance -> 0; a negative distance counts as 0" );
	int hurt = 0;
	char names[160] = "";
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( !IsGunRow( e ))
			continue;
		if( ThroughShieldDamage( e.weaponId, 0.0f, 80 ) > 0 )
		{
			hurt++;
			strncat( names, e.classname, sizeof( names ) - strlen( names ) - 2 );
			strncat( names, " ", 1 );
		}
	}
	Check( hurt == 1 && !strcmp( names, "weapon_awp " ), "through shield: the guns that hurt a holder through the shield at 0 u are exactly { weapon_awp }" );
	Check( ThroughShieldDamage( ShIdOf( "weapon_dragunov" ), 0.0f, 80 ) == 0 && ThroughShieldDamage( ShIdOf( "weapon_scout" ), 0.0f, 80 ) == 0 && ThroughShieldDamage( ShIdOf( "weapon_ar10" ), 0.0f, 80 ) == 0
		&& ThroughShieldDamage( ShIdOf( "weapon_deagle" ), 0.0f, 80 ) == 0 && ThroughShieldDamage( ShIdOf( "weapon_m3" ), 0.0f, 80 ) == 0, "through shield: Dragunov, Scout, AR-10, Desert Eagle and an M3 pellet do nothing" );
	Check( ThroughShieldDamage( ShIdOf( "weapon_knife" ), 0.0f, 80 ) == 0 && ThroughShieldDamage( ShIdOf( "weapon_m61" ), 0.0f, 80 ) == 0 && ThroughShieldDamage( ShIdOf( "weapon_flashbang" ), 0.0f, 80 ) == 0
		&& ThroughShieldDamage( ShIdOf( "weapon_c4" ), 0.0f, 80 ) == 0 && ThroughShieldDamage( ShIdOf( "weapon_ballisticshield" ), 0.0f, 80 ) == 0 && ThroughShieldDamage( -5, 0.0f, 80 ) == 0, "through shield: the knife, grenades, C4, the shield and an unknown id -> 0" );
}

void TestBulletForWeaponCoversGuns( void )
{
	bool guns = true, others = true, pellets = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		int bullet = 0, n = 0;
		const bool has = tf_ballistics::BulletForWeapon( e.weaponId, bullet, n );
		if( IsGunRow( e ))
		{
			if( !has || !tf_ballistics::GetBulletDef( bullet ))
				guns = false;
			const bool shotgun = e.weaponClass == tf_weapon_registry::WeaponClass::Shotgun || e.shotgunAnims;	// P15ca.9: the Serbu is class Pistol (a Secondary) but a shotgun
			if( has && ( shotgun ? n < 2 : n != 1 ))
				pellets = false;
		}
		else if( has )
			others = false;
	}
	Check( guns, "bullet table: every gun row of the registry has a BulletForWeapon row with a bullet definition" );
	Check( others, "bullet table: no non-gun row (knife, grenades, C4, shield, tools) has one" );
	Check( pellets, "bullet table: one pellet per pull except the shotguns (more than one)" );
}

ShieldFightIn FightIn( void )
{
	ShieldFightIn in = {};
	in.carry = ShieldCarry::InHand;
	in.dist = 500.0f;
	return in;
}

void TestBotShieldTactic( void )
{
	ShieldFightIn in = FightIn();
	in.carry = ShieldCarry::None;
	in.exposedMask = 0x7F;
	ShieldFightOut o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::None && !o.nothing, "shield tactic: no shield on him: today's fight (none)" );
	in = FightIn();
	in.exposedMask = ( 1u << 1 ) | ( 1u << 5 );
	in.throughWeaponId = 18;
	in.fragReady = in.flashReady = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::AimExposed && o.part == 1, "shield tactic: an open part wins over every weapon and grenade (aim-exposed, the chest)" );
	in.headRoll = true;
	in.exposedMask |= 1u;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::AimExposed && o.part == 0, "shield tactic: the head roll picks the open head" );
	in = FightIn();
	in.meleeOpen = true;
	in.meleeInHand = false;
	o = DecideVsShield( in );
	Check( o.tactic != ShieldTactic::AimExposed, "shield tactic: his side open but no knife in hand: not aim-exposed" );
	in.meleeInHand = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::AimExposed && o.part == -1, "shield tactic: the knife in hand and his side open: aim-exposed with no part" );
	in = FightIn();
	in.meleeInHand = true;
	o = DecideVsShield( in );
	Check( o.tactic != ShieldTactic::AimExposed, "shield tactic: the knife in hand, his side covered: not aim-exposed" );
	in = FightIn();
	in.throughWeaponId = 18;
	in.fragReady = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::ShootThrough && o.switchToWeaponId == 18, "shield tactic: a gun that works through the shield: shoot-through with its id, before the grenades" );
	in = FightIn();
	in.fragReady = in.flashReady = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::ThrowFrag && !o.flank, "shield tactic: the M61 ready: throw-frag before the flashbang" );
	in = FightIn();
	in.flashReady = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::ThrowFlash && !o.flank, "shield tactic: the flashbang ready: throw-flash" );
	in.flankWindow = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::ThrowFlash && o.flank, "shield tactic: our flash blinded him and the window runs: flank (no second flash)" );
	in = FightIn();
	in.fragTooClose = true;
	o = DecideVsShield( in );
	Check( o.nothing && o.tactic == ShieldTactic::None, "shield tactic: the M61 too close to throw is no throw: the first tick of nothing gives no fallback" );
	in.ticksNothing = 1;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::FallBack && o.nothing, "shield tactic: the M61 too close, the second tick of nothing: fallback" );
	in = FightIn();
	in.grenadeTooFar = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::CloseIn, "shield tactic: a grenade fails only on reach and his shield is in hand: close-in" );
	in.carry = ShieldCarry::OnBack;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::None && o.nothing, "shield tactic: the same with his shield on his back (he can shoot): no close-in, the first tick of nothing" );
	in.ticksNothing = 1;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::FallBack, "shield tactic: the same, the second tick: fallback" );
	in = FightIn();
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::None && o.nothing && o.part == -1 && o.switchToWeaponId == 0 && !o.flank, "shield tactic: nothing at all, the first tick: none (the fight is today's)" );
	in.ticksNothing = 5;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::FallBack, "shield tactic: nothing, tick 6: fallback" );
	// D11: the VIP is never fallen back from
	in = FightIn();
	in.holderIsVip = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::Press && !o.nothing, "VIP tactic: the input that gives a fallback gives press (already on the first tick)" );
	in.ticksNothing = 7;
	in.fragTooClose = true;
	in.carry = ShieldCarry::OnBack;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::Press, "VIP tactic: press on the second tick, with fragTooClose and his shield on his back: never fallback" );
	in = FightIn();
	in.holderIsVip = true;
	in.grenadeTooFar = true;
	in.carry = ShieldCarry::OnBack;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::CloseIn, "VIP tactic: a grenade too far with his shield on his back: close-in whatever his carry" );
	in = FightIn();
	in.holderIsVip = true;
	in.exposedMask = 1u << 3;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::AimExposed && o.part == 3, "VIP tactic: an open part still wins over press" );
	in = FightIn();
	in.holderIsVip = true;
	in.throughWeaponId = 18;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::ShootThrough, "VIP tactic: a gun that works still wins over press" );
	in = FightIn();
	in.holderIsVip = true;
	in.fragReady = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::ThrowFrag, "VIP tactic: a grenade throw still wins over press" );
	in.fragReady = false;
	in.flashReady = true;
	o = DecideVsShield( in );
	Check( o.tactic == ShieldTactic::ThrowFlash, "VIP tactic: the flashbang still wins over press" );
	Check( !strcmp( TacticName( ShieldTactic::Press ), "press" ) && !strcmp( TacticName( ShieldTactic::None ), "none" ) && !strcmp( TacticName( ShieldTactic::AimExposed ), "aim-exposed" )
		&& !strcmp( TacticName( ShieldTactic::ShootThrough ), "shoot-through" ) && !strcmp( TacticName( ShieldTactic::ThrowFrag ), "throw-frag" ) && !strcmp( TacticName( ShieldTactic::ThrowFlash ), "throw-flash" )
		&& !strcmp( TacticName( ShieldTactic::CloseIn ), "close-in" ) && !strcmp( TacticName( ShieldTactic::FallBack ), "fallback" ) && !strcmp( TacticName( ShieldTactic::Count ), "?" ), "shield tactic: the tactic names" );
}

PostureIn PostIn( TaskId task, bool active )
{
	PostureIn in = {};
	in.carriesShield = true;
	in.shieldActive = active;
	in.task = task;
	in.gunUsable = true;
	in.sinceSwitch = 10.0f;
	in.seenEnemyDist = -1.0f;
	return in;
}

// P15bb.1: the shield preference in the target choice (D1, D2, D3, AC1, AC3 at the pure level)
void TestBotTargetShieldPreference( void )
{
	auto T = []( int ent, float dist, bool facing, bool shooting ) { TargetInfo t = { ent, dist, facing, shooting, false, false }; return t; };
	TargetInfo holder = T( 1, 300.0f, true, true ), plain = T( 2, 900.0f, false, false );
	holder.shieldBlocked = true;
	TargetInfo l[2] = { holder, plain };
	Check( PickTarget( l, 2 ) == 2, "shield pref: a blocked holder at 300 u facing and shooting loses to a plain enemy at 900 u" );
	l[0].shieldException = true;
	Check( PickTarget( l, 2 ) == 1, "shield pref: the exception (very close / the only shooter) keeps the holder in the choice" );
	l[0].dist = 200.0f;
	l[0].shieldException = false;
	holder = l[0];
	holder.shieldException = holder.dist <= kShieldPreferCloseDist;
	l[0] = holder;
	Check( holder.shieldException && PickTarget( l, 2 ) == 1, "shield pref: a holder at 200 u (within 250) is picked" );
	l[0].shieldException = true;
	l[0].demoted = true;
	Check( PickTarget( l, 2 ) == 2, "shield pref: demoted beats the exception: the plain enemy" );
	l[0].isVip = true;
	Check( PickTarget( l, 2 ) == 1 && !TargetDemoted( l[0] ), "shield pref: the VIP is never demoted (Q16): the VIP at x2 wins" );
	l[0].isVip = false;
	l[0].carriesC4 = true;
	Check( !TargetDemoted( l[0] ) && PickTarget( l, 2 ) == 1, "shield pref: a blocked C4 carrier is never skipped" );
	l[0].carriesC4 = false;
	l[0].defusing = true;
	Check( !TargetDemoted( l[0] ), "shield pref: a blocked defuser is never skipped" );
	// both blocked: the P15o score decides (the nearer)
	TargetInfo b1 = T( 5, 300.0f, false, false ), b2 = T( 6, 800.0f, false, false );
	b1.shieldBlocked = b2.shieldBlocked = true;
	TargetInfo bb[2] = { b2, b1 };
	Check( PickTarget( bb, 2 ) == 5, "shield pref: only blocked holders in view: nobody is skipped, the nearer wins" );
	b1.demoted = b2.demoted = true;
	TargetInfo dd[2] = { b2, b1 };
	Check( PickTarget( dd, 2 ) == 5, "shield pref: every candidate demoted: all stay candidates (P15ba.8 as today)" );
	// the VIP behind a shield vs an escort without one at the same distance
	TargetInfo vip = T( 7, 500.0f, false, false ), esc = T( 8, 500.0f, false, false );
	vip.isVip = true;
	vip.shieldBlocked = true;
	TargetInfo ve[2] = { esc, vip };
	Check( PickTarget( ve, 2 ) == 7, "shield pref: the VIP with a shield beats an escort at the same distance (x2, Q16)" );
	TargetInfo farVip = T( 9, 1900.0f, false, false ), shooter = T( 10, 100.0f, true, true );
	farVip.isVip = true;
	farVip.shieldBlocked = true;
	TargetInfo vs[2] = { farVip, shooter };
	Check( PickTarget( vs, 2 ) == 10, "shield pref: the bounded double is kept: a shielded VIP at 1900 u loses to a shooter at 100 u" );
	// a plain enemy and a holder whose shield is down (not blocked): the P15o score
	TargetInfo open = T( 11, 300.0f, false, false ), far1 = T( 12, 900.0f, false, false );
	TargetInfo oo[2] = { far1, open };
	Check( PickTarget( oo, 2 ) == 11 && !TargetDemoted( open ), "shield pref: a holder with an exposed part (not blocked) is an ordinary gun target" );
	// AC3 at the pure level: the candidates are the hostile ones only; a teammate's shield never enters the list, so the list of one plain enemy gives him
	TargetInfo only = T( 13, 700.0f, false, false );
	Check( PickTarget( &only, 1 ) == 13 && PickTarget( nullptr, 0 ) == -1 && PickTarget( &only, 0 ) == -1, "shield pref: one hostile candidate is the target; an empty list gives -1" );
	// all flags false: the four TestBotVipTarget results through the new path
	TargetInfo p0 = T( 1, 500.0f, false, false ), p1 = T( 2, 300.0f, false, false );
	TargetInfo pl[2] = { p0, p1 };
	Check( PickTarget( pl, 2 ) == 2 && !TargetDemoted( p0 ) && !TargetDemoted( p1 ), "shield pref: no flags: the nearer wins as before" );
	pl[0].isVip = true;
	Check( PickTarget( pl, 2 ) == 1, "shield pref: no flags: the VIP double as before" );
}

// P15bb.1 D4: a gun target in plain view is shot, not grenaded
void TestBotGrenadeOverGun( void )
{
	const Opportunity all[] = { Opportunity::Hunt, Opportunity::Route, Opportunity::Duel, Opportunity::Shield, Opportunity::Entry };
	bool ok = true;
	for( Opportunity o : all )
		ok = ok && GrenadeOverGun( GunVsGrenadeIn{ o, false } ) && !GrenadeOverGun( GunVsGrenadeIn{ o, true } );
	Check( ok, "grenade over gun: hunt / route / duel / shield / entry only when no gun target is in view" );
	Check( GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Group, true } ) && GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Group, false } ), "grenade over gun: a group (2+ bunched) is allowed with or without a gun target" );
	Check( GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Group, true, false } ) && GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Group, false, false } ) && !GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Group, true, true } ) && !GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Group, false, true } ), "grenade over gun: a group is refused only while the bot is already shooting a gun target (P15bb.1a)" );
	Check( !GrenadeOverGun( GunVsGrenadeIn{ Opportunity::None, false } ) && !GrenadeOverGun( GunVsGrenadeIn{ Opportunity::None, true } ), "grenade over gun: no opportunity -> false" );
	Check( kGrenadeLostGrace > 0.1f && kGrenadeLostGrace < kDuelMinTime, "grenade over gun: the lost-sight grace is longer than one brain tick" );
}

// P15bb.2: bots answer an attack fast, also from behind
// P15bb.3: the share of a deterministic 64 x 64 roll grid through BotAimDirection whose ray (at range) lands inside the model rectangle (percent)
float GridShare( float acc, bool crouched, float range )
{
	const float hw = kBodyHalfWidth, hh = crouched ? kBodyHalfHeightCrouched : kBodyHalfHeight;
	const Vec3 axis = V( 1, 0, 0 );
	int in = 0, n = 0;
	for( int a = 0; a < 64; a++ )
		for( int b = 0; b < 64; b++ )
		{
			const Vec3 d = BotAimDirection( axis, acc, crouched, ( a + 0.5f ) / 64.0f, ( b + 0.5f ) / 64.0f );
			// the ray hits the plane x = range at ( d.y, d.z ) * range / d.x; the rectangle is |y| <= hw, |z| <= hh
			const float y = d.y * range / d.x, z = d.z * range / d.x;
			n++;
			if( fabsf( y ) <= hw && fabsf( z ) <= hh ) in++;
		}
	return 100.0f * in / n;
}

void TestBotAccuracyTable( void )
{
	const Difficulty ds[4] = { Difficulty::Easy, Difficulty::Normal, Difficulty::Hard, Difficulty::Expert };
	const float lo[4] = { 30, 45, 53, 64 }, hi[4] = { 45, 53, 64, 68 };
	bool rifle = true;
	for( int i = 0; i < 4; i++ )
	{
		const AccuracyRange r = BotAccuracyRange( ds[i], WEAPON_AK47 );
		rifle = rifle && Near( r.low, lo[i] ) && Near( r.high, hi[i] );
	}
	Check( rifle, "accuracy table: a rifle reads 30-45, 45-53, 53-64, 64-68 for easy, normal, hard, expert" );
	const AccuracyRange awpE = BotAccuracyRange( Difficulty::Expert, WEAPON_AWP ), scE = BotAccuracyRange( Difficulty::Expert, WEAPON_SCOUT );
	Check( Near( awpE.low, 64 ) && Near( awpE.high, 75 ) && Near( scE.low, 64 ) && Near( scE.high, 75 ), "accuracy table: expert with the AWP or the Scout goes 64 -> 75" );
	const AccuracyRange awpH = BotAccuracyRange( Difficulty::Hard, WEAPON_AWP ), awpN = BotAccuracyRange( Difficulty::Normal, WEAPON_SCOUT );
	Check( Near( awpH.low, 53 ) && Near( awpH.high, 64 ) && Near( awpN.low, 45 ) && Near( awpN.high, 53 ), "accuracy table: the bolt-action bonus is expert only" );
	const AccuracyRange ar10 = BotAccuracyRange( Difficulty::Expert, WEAPON_AR10 ), dra = BotAccuracyRange( Difficulty::Expert, WEAPON_DRAGUNOV ), m3 = BotAccuracyRange( Difficulty::Expert, WEAPON_M3 );
	Check( Near( ar10.high, 68 ) && Near( dra.high, 68 ) && Near( m3.high, 68 ) && Near( BotAccuracyRange( Difficulty::Expert, 0 ).high, 68 ) && Near( BotAccuracyRange( Difficulty::Expert, -1 ).high, 68 ), "accuracy table: every other gun (AR-10, Dragunov, shotgun, unknown id) is capped at 68" );
	Check( BotAccuracyRange( (Difficulty)9, WEAPON_AK47 ).low == 45.0f, "accuracy table: an unknown difficulty reads the normal row" );
	{
		// P15cf.3: every value is round( the P15bb.3 value x 0.75 ), so one changed without the other fails visibly
		const float oldLo[4] = { 40, 60, 70, 85 }, oldHi[4] = { 60, 70, 85, 90 };
		bool scaled = true;
		for( int i = 0; i < 4; i++ )
		{
			const AccuracyRange r = BotAccuracyRange( ds[i], WEAPON_AK47 );
			scaled = scaled && Near( r.low, floorf( oldLo[i] * 0.75f + 0.5f )) && Near( r.high, floorf( oldHi[i] * 0.75f + 0.5f ));
		}
		scaled = scaled && Near( kBoltActionExpertHigh, floorf( 100.0f * 0.75f + 0.5f ));
		Check( scaled, "accuracy table: every low / high and the bolt-action expert high equal round( the P15bb.3 value x 0.75 )" );
	}
	bool boltOk = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const bool want = !strcmp( e.classname, "weapon_awp" ) || !strcmp( e.classname, "weapon_scout" );
		boltOk = boltOk && IsBoltAction( e.weaponId ) == want;
	}
	Check( boltOk, "accuracy table: IsBoltAction is true exactly for weapon_awp and weapon_scout over the whole registry" );
	const float aimIn = RowFor( Difficulty::Hard ).aimIn;
	Check( Near( BotAimAccuracy( Difficulty::Hard, WEAPON_AK47, 0.0f ), 53.0f ) && Near( BotAimAccuracy( Difficulty::Hard, WEAPON_AK47, aimIn ), 64.0f ) && Near( BotAimAccuracy( Difficulty::Hard, WEAPON_AK47, aimIn * 0.5f ), 58.5f ) && Near( BotAimAccuracy( Difficulty::Hard, WEAPON_AK47, 99.0f ), 64.0f ), "accuracy table: BotAimAccuracy runs low -> middle -> high over aimIn and stays high" );
	Check( Near( BotAimAccuracy( Difficulty::Expert, WEAPON_AWP, 5.0f ), 75.0f ) && Near( BotAimAccuracy( Difficulty::Expert, WEAPON_AWP, 0.0f ), 64.0f ), "accuracy table: the AWP expert accuracy settles at 75" );
}

void TestBotAimShare( void )
{
	const float hw = kBodyHalfWidth, hh = kBodyHalfHeight;
	Check( DiscInRectShare( 0.0f, hw, hh ) == 1.0f && DiscInRectShare( -3.0f, hw, hh ) == 1.0f && DiscInRectShare( NAN, hw, hh ) == 1.0f && DiscInRectShare( hw, hw, hh ) == 1.0f && DiscInRectShare( 5.0f, 0.0f, hh ) == 1.0f, "aim share: a radius inside the rectangle (or an invalid one) reads 1" );
	// radius between the half-width and the half-height: a disc cut by the two sides only
	const float r1 = 20.0f;
	const float cut = 1.0f - 2.0f * ( r1 * r1 * acosf( hw / r1 ) - hw * sqrtf( r1 * r1 - hw * hw )) / ( 3.14159265f * r1 * r1 );
	Check( Near( DiscInRectShare( r1, hw, hh ), cut, 0.0005f ), "aim share: a disc cut by the two sides matches the circular segment formula" );
	const float big = 1000.0f;
	Check( Near( DiscInRectShare( big, hw, hh ), 4.0f * hw * hh / ( 3.14159265f * big * big ), 0.0002f ), "aim share: a huge radius -> the rectangle area over the disc area" );
	bool mono = true;
	float prev = 1.0f;
	for( float r = 5.0f; r < 800.0f; r *= 1.15f )
	{
		const float s = DiscInRectShare( r, hw, hh );
		mono = mono && s <= prev + 1e-6f && s >= 0.0f && s <= 1.0f;
		prev = s;
	}
	Check( mono, "aim share: the share only falls as the radius grows" );
	bool inv = true;
	const float ps[6] = { 40, 60, 70, 85, 90, 100 };
	for( int i = 0; i < 6; i++ )
	{
		const float r = BotAimRadius( ps[i], hw, hh );
		inv = inv && fabsf( 100.0f * DiscInRectShare( r, hw, hh ) - ps[i] ) < 0.5f;
	}
	Check( inv, "aim share: BotAimRadius inverts the share within 0.5 points for 40, 60, 70, 85, 90, 100" );
	Check( Near( BotAimRadius( 100.0f, hw, hh ), hw ) && Near( BotAimRadius( 250.0f, hw, hh ), hw ) && BotAimRadius( 0.0f, hw, hh ) > 700.0f && BotAimRadius( NAN, hw, hh ) > 700.0f && BotAimRadius( -5.0f, hw, hh ) > 700.0f, "aim share: 100 % -> the smaller half-size, 0 % / NaN -> the 45 degree cap" );
	Check( BotAimConeDeg( 0.0f, false ) <= tf_npc_aim::kMaxDeviationDeg + 0.001f && BotAimConeDeg( 40.0f, false ) > BotAimConeDeg( 60.0f, false ) && BotAimConeDeg( 60.0f, false ) > BotAimConeDeg( 90.0f, false ) && BotAimConeDeg( 90.0f, false ) > BotAimConeDeg( 100.0f, false ) && BotAimConeDeg( 100.0f, false ) > 0.0f, "aim share: the cone falls as the accuracy rises" );
	bool rows = true;
	const Difficulty ds[4] = { Difficulty::Easy, Difficulty::Normal, Difficulty::Hard, Difficulty::Expert };
	for( int i = 0; i < 4; i++ )
	{
		// the model rectangle takes the calibrated model accuracy (ModelAccuracy), the real share is what the in-game calibration (tf_test_botaim) pins
		const AccuracyRange r = BotAccuracyRange( ds[i], WEAPON_AK47 );
		rows = rows && fabsf( GridShare( BotAimAccuracy( ds[i], WEAPON_AK47, 0.0f ), false, kAimRefRange ) - ModelAccuracy( r.low, false )) <= 2.0f && fabsf( GridShare( BotAimAccuracy( ds[i], WEAPON_AK47, RowFor( ds[i] ).aimIn ), false, kAimRefRange ) - ModelAccuracy( r.high, false )) <= 2.0f;
	}
	Check( rows, "aim share: at 787 u the roll grid lands the model accuracy of the low value at 0 s and of the high value at aimIn within 2 points, for every difficulty" );
	bool knots = true;
	float pm = -1.0f, pc = -1.0f;
	for( float p = 0.0f; p <= 90.0f; p += 2.5f )
	{
		knots = knots && ModelAccuracy( p, false ) >= pm && ModelAccuracy( p, true ) >= pc && ModelAccuracy( p, false ) <= 100.0f && ModelAccuracy( p, true ) <= 100.0f;
		pm = ModelAccuracy( p, false );
		pc = ModelAccuracy( p, true );
	}
	Check( knots && ModelAccuracy( 0.0f, false ) == 0.0f && ModelAccuracy( NAN, true ) == 0.0f && ModelAccuracy( 250.0f, false ) == ModelAccuracy( 90.0f, false ), "aim share: the calibration table is non-decreasing, 0 at 0, clamped above 90 and NaN safe" );
	bool radii = true;
	float pr = 1e9f;
	for( float p = 1.0f; p <= 100.0f; p += 1.0f )
	{
		const float r = BotAimRadiusFor( p, false );
		radii = radii && r <= pr + 1e-3f && r >= kBodyCoreRadius - 1e-3f;
		pr = r;
	}
	Check( radii && Near( BotAimRadiusFor( 100.0f, false ), kBodyCoreRadius, 0.001f ) && Near( BotAimRadiusFor( 100.0f, true ), kBodyCoreRadiusCrouched, 0.001f ) && fabsf( BotAimRadiusFor( 89.99f, false ) - BotAimRadiusFor( 90.0f, false )) < 0.05f, "aim share: the aim radius only shrinks as the accuracy rises, is continuous at 90 and ends at the core radius at 100" );
	Check( fabsf( GridShare( 100.0f, false, kAimRefRange ) - 100.0f ) <= 0.01f, "aim share: 100 % lands every ray" );
	Check( GridShare( 85.0f, false, kAimRefRange * 2.0f ) < GridShare( 85.0f, false, kAimRefRange ) - 5.0f && GridShare( 85.0f, false, kAimRefRange * 0.5f ) > GridShare( 85.0f, false, kAimRefRange ), "aim share: a target at 40 m is hit less often and one at 10 m more often than the table" );
	Check( fabsf( GridShare( 70.0f, true, kAimRefRange ) - ModelAccuracy( 70.0f, true )) <= 2.0f && fabsf( GridShare( 85.0f, true, kAimRefRange ) - ModelAccuracy( 85.0f, true )) <= 2.0f, "aim share: a crouched target at 787 u keeps the model share (its own rectangle and table)" );
	const Vec3 d = BotAimDirection( V( 0, 0, 0 ), 85.0f, false, 0.5f, 0.5f );
	Check( fabsf( sqrtf( d.x * d.x + d.y * d.y + d.z * d.z ) - 1.0f ) < 0.001f, "aim share: a zero axis still gives a unit direction" );
}

void TestNpcAimUnchanged( void )
{
	// the SP NPCs keep tf_npc_aim::Deviate: it is now DeviateByCone( ConeHalfAngleDeg( accuracy ) ), the result bit for bit
	const Vec3 axes[5] = { V( 1, 0, 0 ), V( 0, 0, 1 ), V( -0.3f, 0.8f, 0.2f ), V( 5, -2, 9 ), V( 0, 0, 0 ) };
	const float accs[8] = { 0.0f, 10.0f, 35.0f, 50.0f, 88.0f, 99.0f, 100.0f, NAN };
	const float rolls[5] = { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f };
	bool same = true;
	for( int ai = 0; ai < 5; ai++ )
		for( int ci = 0; ci < 8; ci++ )
			for( int a = 0; a < 5; a++ )
				for( int b = 0; b < 5; b++ )
				{
					const Vec3 x = tf_npc_aim::Deviate( axes[ai], accs[ci], rolls[a], rolls[b] );
					const Vec3 y = tf_npc_aim::DeviateByCone( axes[ai], tf_npc_aim::ConeHalfAngleDeg( accs[ci] ), rolls[a], rolls[b] );
					same = same && memcmp( &x, &y, sizeof( x )) == 0;
				}
	Check( same, "npc aim: Deviate equals DeviateByCone( ConeHalfAngleDeg ) bit for bit on the whole grid" );
	const Vec3 st = tf_npc_aim::DeviateByCone( V( 0, 1, 0 ), 0.0f, 0.3f, 0.3f );
	Check( Near( st.y, 1.0f, 0.0001f ) && tf_npc_aim::ConeHalfAngleDeg( 0.0f ) == 45.0f && tf_npc_aim::ConeHalfAngleDeg( 100.0f ) == 0.0f, "npc aim: a zero cone goes straight; the NPC mapping is still 45 x ( 1 - accuracy )" );
}

void TestBotHitReactRows( void )
{
	const struct { Difficulty d; float b, t, s; } rows[4] = { { Difficulty::Easy, 1.2f, 300.0f, 0.40f }, { Difficulty::Normal, 0.8f, 450.0f, 0.25f }, { Difficulty::Hard, 0.5f, 720.0f, 0.12f }, { Difficulty::Expert, 0.5f, 900.0f, 0.08f } };
	bool ok = true;
	for( int i = 0; i < 4; i++ )
	{
		const HitReactRow &r = HitRowFor( rows[i].d );
		ok = ok && Near( r.budget, rows[i].b ) && Near( r.turnRate, rows[i].t ) && Near( r.sightReaction, rows[i].s );
	}
	Check( ok, "hit react rows: easy 1.2 / 300 / 0.40, normal 0.8 / 450 / 0.25, hard 0.5 / 720 / 0.12, expert 0.5 / 900 / 0.08" );
	bool below = true;
	for( int i = 0; i < 4; i++ )
		below = below && WorstCaseAnswer( HitRowFor( rows[i].d ), 100.0f, kAnswerTick ) < HitRowFor( rows[i].d ).budget;
	Check( below, "hit react rows: the worst case (attacker straight behind, 100 degree view) is inside the budget for every difficulty" );
	const float e = WorstCaseAnswer( HitRowFor( Difficulty::Expert ), 100.0f, kAnswerTick ), h = WorstCaseAnswer( HitRowFor( Difficulty::Hard ), 100.0f, kAnswerTick );
	const float n = WorstCaseAnswer( HitRowFor( Difficulty::Normal ), 100.0f, kAnswerTick ), z = WorstCaseAnswer( HitRowFor( Difficulty::Easy ), 100.0f, kAnswerTick );
	Check( e < h && h < n && n < z, "hit react rows: the worst case rises from expert to easy" );
	Check( Near( e, 0.324f, 0.01f ) && Near( h, 0.401f, 0.01f ) && Near( n, 0.64f, 0.01f ) && Near( z, 0.933f, 0.01f ), "hit react rows: the worst case is 0.32 / 0.40 / 0.64 / 0.93 s" );
	Check( HitRowFor( Difficulty::Hard ).budget <= 0.5f && HitRowFor( Difficulty::Expert ).budget <= 0.5f, "hit react rows: hard and expert answer within 0.5 s (AC1)" );
	Check( Near( HitRowFor( (Difficulty)9 ).budget, 0.8f ), "hit react rows: an unknown difficulty gives the normal row" );
	Check( Near( kAnswerTick, 0.05f ) && kAnswerDesire > 96.0f && kAnswerDesire < 100.0f, "hit react rows: tick 0.05 s, desire between Retreat 96 and EscapeFromBomb 100" );
	bool turnFaster = true;
	for( int i = 0; i < 4; i++ )
		turnFaster = turnFaster && HitRowFor( rows[i].d ).turnRate > RowFor( rows[i].d ).turnRate && HitRowFor( rows[i].d ).sightReaction < RowFor( rows[i].d ).reaction;
	Check( turnFaster, "hit react rows: the answer turns faster and sees sooner than the ordinary row" );
}

void TestBotHitAttribution( void )
{
	HitFacts f = { true, true, false, true, true, false };
	Check( AttributeHit( f ) == HitKind::Bullet, "hit attribution: a hostile living player's bullet -> Bullet" );
	HitFacts d = f; d.attackerAlive = false;
	Check( AttributeHit( d ) == HitKind::None, "hit attribution: the attacker already dead -> None" );
	HitFacts w = f; w.attackerIsPlayer = false;
	Check( AttributeHit( w ) == HitKind::None, "hit attribution: no player attacker (world, fall, trigger, bomb) -> None (AC5)" );
	HitFacts s = f; s.attackerIsVictim = true;
	Check( AttributeHit( s ) == HitKind::None, "hit attribution: the victim himself -> None" );
	HitFacts t = f; t.attackerHostile = false;
	Check( AttributeHit( t ) == HitKind::None, "hit attribution: a teammate -> None" );
	HitFacts b = f; b.inflictorIsPlayer = false; b.attackerKnown = true;
	Check( AttributeHit( b ) == HitKind::Blast, "hit attribution: a grenade of a known hostile thrower -> Blast" );
	b.attackerKnown = false;
	Check( AttributeHit( b ) == HitKind::None, "hit attribution: a grenade of an unknown thrower -> None" );
	b.attackerKnown = true; b.attackerHostile = false;
	Check( AttributeHit( b ) == HitKind::None, "hit attribution: a grenade of a teammate -> None" );
}

void TestBotPickHitAttacker( void )
{
	Check( PickHitAttacker( nullptr, 0, -1, 9.0f ) == -1, "pick hit attacker: empty -> -1" );
	HitCand a = { 5, false, 30.0f, 0.2f, 500.0f }, b = { 6, true, 5.0f, 0.2f, 900.0f };
	HitCand two[2] = { a, b };
	Check( PickHitAttacker( two, 2, -1, 9.0f ) == 6, "pick hit attacker: the one in view beats the unseen one that did more damage" );
	HitCand c = { 7, false, 5.0f, 0.3f, 400.0f };
	HitCand cur[2] = { a, c };
	cur[1].damage1s = 50.0f;
	Check( PickHitAttacker( cur, 2, 5, 9.0f ) == 5, "pick hit attacker: the current one, who hit within 1 s, is kept" );
	HitCand old[2] = { a, c };
	old[0].lastHitAgo = 1.5f;
	old[1].damage1s = 50.0f;
	Check( PickHitAttacker( old, 2, 5, 9.0f ) == 7, "pick hit attacker: the current one lost his claim after 1 s: the most damage wins" );
	HitCand tie[2] = { { 8, false, 10.0f, 0.2f, 700.0f }, { 9, false, 10.0f, 0.2f, 300.0f } };
	Check( PickHitAttacker( tie, 2, -1, 9.0f ) == 9, "pick hit attacker: a tie goes to the nearer" );
	HitCand gap[2] = { { 5, false, 5.0f, 1.5f, 500.0f }, { 6, true, 5.0f, 0.1f, 500.0f } };
	Check( PickHitAttacker( gap, 2, 5, 0.2f ) == 5 && PickHitAttacker( gap, 2, 5, 0.6f ) == 6, "pick hit attacker: a switch waits for the 0.5 s gap" );
}

void TestBotStepHitReact( void )
{
	ReactIn in = {};
	in.phase = ReactPhase::Idle;
	in.budget = 0.5f;
	ReactOut o = StepHitReact( in );
	Check( o.phase == ReactPhase::Idle && !o.pushAnswer && !o.pushFight && !o.end, "step hit react: Idle and no hit stays Idle" );
	in.newHit = true;
	o = StepHitReact( in );
	Check( o.phase == ReactPhase::Turn && o.pushAnswer && !o.pushFight, "step hit react: Idle + a hit -> Turn, AnswerHit pushed" );
	in.attackerSeen = true;
	o = StepHitReact( in );
	Check( o.phase == ReactPhase::Engage && o.pushFight && !o.pushAnswer, "step hit react: Idle + a hit by an enemy already in view -> Engage at once" );
	in = ReactIn{}; in.phase = ReactPhase::Turn; in.budget = 0.5f; in.attackerSeen = true; in.viewErrDeg = 90.0f;
	o = StepHitReact( in );
	Check( o.phase == ReactPhase::Engage && o.pushFight, "step hit react: Turn + the attacker seen -> Engage, fight pushed (AC2)" );
	in = ReactIn{}; in.phase = ReactPhase::Turn; in.budget = 0.5f; in.viewErrDeg = 5.0f; in.facedUnseenFor = 0.45f; in.sinceStart = 0.6f;
	o = StepHitReact( in );
	Check( o.pushCover && o.end && o.phase == ReactPhase::Idle && !o.pushFight, "step hit react: Turn, facing the point 0.4 s without a sighting -> cover, end (AC3)" );
	in.facedUnseenFor = 0.3f;
	o = StepHitReact( in );
	Check( !o.pushCover && !o.end && o.phase == ReactPhase::Turn, "step hit react: Turn, faced only 0.3 s -> keeps looking" );
	in.facedUnseenFor = 0.0f; in.viewErrDeg = 120.0f;
	o = StepHitReact( in );
	Check( !o.pushCover && o.phase == ReactPhase::Turn, "step hit react: Turn with the view still far off and nobody seen -> stays Turn, no early cover" );
	in.viewErrDeg = 5.0f; in.facedUnseenFor = 0.5f; in.attackerGone = true;
	o = StepHitReact( in );
	Check( o.end && !o.pushCover, "step hit react: Turn, the attacker gone -> end without cover" );
	in = ReactIn{}; in.phase = ReactPhase::Engage; in.budget = 0.5f; in.attackerGone = true;
	o = StepHitReact( in );
	Check( o.end && o.phase == ReactPhase::Idle, "step hit react: Engage, the attacker gone -> end" );
	in = ReactIn{}; in.phase = ReactPhase::Engage; in.budget = 0.5f; in.sinceStart = 3.6f;
	o = StepHitReact( in );
	Check( o.end, "step hit react: Engage past budget + 3 s -> end" );
	in.sinceStart = 3.0f;
	o = StepHitReact( in );
	Check( !o.end && o.phase == ReactPhase::Engage, "step hit react: Engage inside the window continues" );
	in = ReactIn{}; in.phase = ReactPhase::Idle; in.newHit = true; in.blind = true; in.budget = 0.5f;
	o = StepHitReact( in );
	Check( o.phase == ReactPhase::Idle && !o.pushAnswer && !o.pushFight, "step hit react: a blind bot ignores the hit (D8)" );
	in.blind = false; in.defuseAlmostDone = true;
	o = StepHitReact( in );
	Check( o.phase == ReactPhase::Idle && !o.pushAnswer, "step hit react: a defuser 1 s from done keeps defusing (D7)" );
	in = ReactIn{}; in.phase = ReactPhase::Engage; in.blind = true; in.budget = 0.5f;
	o = StepHitReact( in );
	Check( o.end && o.phase == ReactPhase::Idle, "step hit react: a reaction running when the flash hits ends" );
	Check( strcmp( ReactPhaseName( ReactPhase::Idle ), "idle" ) == 0 && strcmp( ReactPhaseName( ReactPhase::Turn ), "turn" ) == 0 && strcmp( ReactPhaseName( ReactPhase::Engage ), "engage" ) == 0, "step hit react: phase names" );
}

void TestBotAnswerTaskDesire( void )
{
	const float a = TaskStack::DefaultDesire( TaskId::AnswerHit );
	Check( Near( a, 97.0f ) && Near( a, kAnswerDesire ), "answer task: desire 97" );
	Check( a > TaskStack::DefaultDesire( TaskId::MoveToPosition ) && a > TaskStack::DefaultDesire( TaskId::Camp ) && a > TaskStack::DefaultDesire( TaskId::PlantBomb ) && a > TaskStack::DefaultDesire( TaskId::DefuseBomb ) && a > TaskStack::DefaultDesire( TaskId::Retreat ), "answer task: above every mission task (move, camp, plant, defuse) and the blind retreat (AC4)" );
	Check( a < TaskStack::DefaultDesire( TaskId::EscapeFromBomb ), "answer task: below the bomb escape" );
	TaskStack ts;
	ts.Push( TaskStack::Make( TaskId::MoveToPosition ));
	ts.Push( TaskStack::Make( TaskId::AnswerHit, 3 ));
	Check( ts.Current().id == TaskId::AnswerHit, "answer task: it takes over from a mission walk" );
	ts.Remove( TaskId::AnswerHit );
	Check( ts.Current().id == TaskId::MoveToPosition, "answer task: the mission task is the highest again when it ends (AC4)" );
}

// P15bb.1 D3: with a gun target elsewhere no throw, no flank window, no close-in
void TestBotShieldTacticGunElsewhere( void )
{
	ShieldFightIn in = FightIn();
	in.fragReady = in.flashReady = true;
	Check( DecideVsShield( in ).tactic == ShieldTactic::ThrowFrag, "gun elsewhere: (control) a frag ready without a gun target -> throw-frag" );
	in.gunTargetElsewhere = true;
	ShieldFightOut o = DecideVsShield( in );
	Check( o.tactic != ShieldTactic::ThrowFrag && o.tactic != ShieldTactic::ThrowFlash && o.nothing, "gun elsewhere: no throw while another enemy can be shot" );
	in = FightIn();
	in.flashReady = true;
	in.flankWindow = true;
	in.gunTargetElsewhere = true;
	o = DecideVsShield( in );
	Check( o.tactic != ShieldTactic::ThrowFlash && !o.flank, "gun elsewhere: no flank window" );
	in = FightIn();
	in.grenadeTooFar = true;
	Check( DecideVsShield( in ).tactic == ShieldTactic::CloseIn, "gun elsewhere: (control) too far to throw, shield in hand -> close-in" );
	in.gunTargetElsewhere = true;
	o = DecideVsShield( in );
	Check( o.tactic != ShieldTactic::CloseIn && o.nothing, "gun elsewhere: no close-in" );
	in.ticksNothing = kFallBackStartTicks - 1;
	Check( DecideVsShield( in ).tactic == ShieldTactic::FallBack, "gun elsewhere: nothing for 2 ticks -> fall back (non-VIP)" );
	in.holderIsVip = true;
	Check( DecideVsShield( in ).tactic == ShieldTactic::Press, "gun elsewhere: the VIP is pressed, never fallen back from" );
	in = FightIn();
	in.exposedMask = 1u << 1;
	in.fragReady = true;
	in.gunTargetElsewhere = true;
	Check( DecideVsShield( in ).tactic == ShieldTactic::AimExposed, "gun elsewhere: an open part is still aimed at" );
	in = FightIn();
	in.throughWeaponId = 18;
	in.gunTargetElsewhere = true;
	Check( DecideVsShield( in ).tactic == ShieldTactic::ShootThrough, "gun elsewhere: a gun through the shield still shoots through" );
}

void TestBotShieldPosture( void )
{
	PostureIn in = PostIn( TaskId::MoveToPosition, false );
	in.carriesShield = false;
	Check( DecideShieldPosture( in ) == Posture::Keep, "shield posture: no shield -> keep" );
	const TaskId raise[] = { TaskId::Normal, TaskId::Pause, TaskId::MoveToPosition, TaskId::PickupItem, TaskId::Camp, TaskId::HuntEnemy, TaskId::SeekCover, TaskId::Retreat };
	bool up = true, already = true;
	for( TaskId t : raise )
	{
		up = up && DecideShieldPosture( PostIn( t, false )) == Posture::Raise;
		already = already && DecideShieldPosture( PostIn( t, true )) == Posture::Keep;
	}
	Check( up, "shield posture: move / hunt / cover / retreat / camp / roam / pickup with the shield away -> raise" );
	Check( already, "shield posture: the same with the shield in hand -> keep" );
	Check( DecideShieldPosture( PostIn( TaskId::FightEnemy, true )) == Posture::Lower, "shield posture: a fight with a usable gun -> lower" );
	in = PostIn( TaskId::FightEnemy, true );
	in.gunUsable = false;
	Check( DecideShieldPosture( in ) == Posture::Keep, "shield posture: a fight with no usable gun -> keep" );
	Check( DecideShieldPosture( PostIn( TaskId::FightEnemy, false )) == Posture::Keep, "shield posture: a fight with the shield already away -> keep" );
	Check( DecideShieldPosture( PostIn( TaskId::DestroyBreakable, true )) == Posture::Lower && DecideShieldPosture( PostIn( TaskId::ThrowGrenade, true )) == Posture::Lower, "shield posture: breaking an obstacle and throwing -> lower" );
	Check( DecideShieldPosture( PostIn( TaskId::PlantBomb, true )) == Posture::Keep && DecideShieldPosture( PostIn( TaskId::EscapeFromBomb, false )) == Posture::Keep, "shield posture: the bomb tasks leave it alone" );
	in = PostIn( TaskId::MoveToPosition, false );
	in.sinceSwitch = 1.0f;
	Check( DecideShieldPosture( in ) == Posture::Keep, "shield posture: the 2 s hold keeps a raise waiting" );
	in = PostIn( TaskId::FightEnemy, true );
	in.sinceSwitch = 1.0f;
	Check( DecideShieldPosture( in ) == Posture::Keep, "shield posture: the 2 s hold keeps a lower waiting" );
	in.seenEnemyDist = 350.0f;
	Check( DecideShieldPosture( in ) == Posture::Lower, "shield posture: an enemy Seen within 400 u breaks the hold for a lower" );
	in.seenEnemyDist = 450.0f;
	Check( DecideShieldPosture( in ) == Posture::Keep, "shield posture: an enemy Seen at 450 u does not" );
	in = PostIn( TaskId::MoveToPosition, false );
	in.sinceSwitch = 1.0f;
	in.seenEnemyDist = 100.0f;
	Check( DecideShieldPosture( in ) == Posture::Keep, "shield posture: a near enemy never breaks the hold for a raise" );
	in = PostIn( TaskId::MoveToPosition, false );
	in.inReload = true;
	Check( DecideShieldPosture( in ) == Posture::Keep, "shield posture: in a reload -> keep" );
	Check( kShieldPostureHold == 2.0f && kShieldLowerNowDist == 400.0f && kShieldThreatRange == 2500.0f, "shield posture: 2 s hold, 400 u, 2500 u threat range" );
}

void TestBotShieldFlank( void )
{
	const FlankCand a = { 300.0f, 20.0f, false, true }, b = { 400.0f, 85.0f, false, true }, c = { 200.0f, 100.0f, false, true }, d = { 100.0f, 90.0f, true, true }, e = { 100.0f, 90.0f, false, false }, f = { 700.0f, 90.0f, false, true };
	const FlankCand list[] = { a, b, c, d, e, f };
	Check( PickFlankNode( list, 6 ) == 1, "flank: the nearest to 90 degrees (85 beats 100); a ladder, an unreachable and a too-far node are rejected" );
	const FlankCand list2[] = { d, e, f };
	Check( PickFlankNode( list2, 3 ) == -1 && PickFlankNode( nullptr, 0 ) == -1, "flank: no usable node -> -1" );
	const FlankCand g = { 500.0f, 175.0f, false, true }, h = { 150.0f, 95.0f, false, true };
	const FlankCand list3[] = { g, h };
	Check( PickFlankNode( list3, 2 ) == 1 && PickFlankNode( list3, 2, true ) == 1, "flank: his side beats his back" );
	const FlankCand tie1 = { 500.0f, 120.0f, false, true }, tie2 = { 150.0f, 160.0f, false, true };
	const FlankCand list4[] = { tie1, tie2 };
	Check( PickFlankNode( list4, 2 ) == 0, "flank: without allowBehind 120 is nearer to 90 than 160" );
	Check( PickFlankNode( list4, 2, true ) == 1, "flank: with allowBehind every angle past 90 scores alike: the nearer node wins" );
	const FlankCand nan = { 100.0f, NAN, false, true };
	Check( PickFlankNode( &nan, 1 ) == -1, "flank: a NaN angle is rejected" );
	Check( kFlankRadius == 600.0f, "flank: the radius is 600 u" );
}

void TestBotShieldLanding( void )
{
	const Vec3 feet = { 100.0f, 200.0f, 0.0f }, origin = { 100.0f, 200.0f, 36.0f };
	Vec3 box = { 120.0f, 200.0f, 30.0f };		// the box 20 u in front of him (he faces +x), the bot in front
	Vec3 l = GrenadeLandingPoint( feet, origin, box );
	Check( Near( l.x, 40.0f ) && Near( l.y, 200.0f ) && Near( l.z, 0.0f ), "landing: the shield in hand: 60 u behind him (away from the box)" );
	box.x = 80.0f;		// the box on his back (behind him)
	l = GrenadeLandingPoint( feet, origin, box );
	Check( Near( l.x, 160.0f ) && Near( l.y, 200.0f ), "landing: the shield on his back: 60 u in front of him" );
	box.x = 100.0f;
	box.y = 200.0f;
	l = GrenadeLandingPoint( feet, origin, box );
	Check( Near( l.x, 160.0f ) && Near( l.y, 200.0f ), "landing: a box right above him: a fixed direction, still 60 u away" );
	Vec3 side = { 100.0f, 230.0f, 30.0f };
	l = GrenadeLandingPoint( feet, origin, side );
	Check( Near( l.x, 100.0f ) && Near( l.y, 140.0f ), "landing: the direction is from the box through him (any angle)" );
	Check( kLandBehind == 60.0f, "landing: 60 u" );
}

// ---- P15bb.4: the team split by experience ----
float SumExp( const TargetExperience &e )
{
	float v = 0.0f;
	for( int t = 0; t < 2; t++ )
		for( int s = 0; s < kMaxSites; s++ )
		{
			const TeamExp &x = e.team[t][s];
			v += x.deaths + x.enemyDeaths + x.plants + x.defuses + x.explosions + x.attackedNoPlant + x.presence + x.escapes + x.vipKills;
		}
	return v;
}

void TestBotExpUpdate( void )
{
	TargetExperience e;
	memset( &e, 0xAB, sizeof( e ));
	ResetExperience( e, 2, TargetKind::Site );
	Check( e.targets == 2 && e.kind == TargetKind::Site && e.rounds == 0 && SumExp( e ) == 0.0f, "exp: reset zeroes the table" );
	ResetExperience( e, 9, TargetKind::Site );
	Check( e.targets == kMaxSites, "exp: more than kMaxSites targets are capped" );
	ResetExperience( e, 2, TargetKind::Site );
	AddEvent( e, 1, 0, ExpEvent::Death, 2.0f );
	Check( e.team[1][0].deaths == 2.0f && e.team[0][0].enemyDeaths == 2.0f && e.team[1][0].enemyDeaths == 0.0f, "exp: a Special Force death adds the Rebels' enemyDeaths" );
	const float before = SumExp( e );
	AddEvent( e, 2, 0, ExpEvent::Death );
	AddEvent( e, -1, 0, ExpEvent::Plant );
	AddEvent( e, 0, 2, ExpEvent::Plant );
	AddEvent( e, 0, -1, ExpEvent::Plant );
	AddEvent( e, 0, 0, ExpEvent::Plant, std::numeric_limits<float>::quiet_NaN());
	Check( SumExp( e ) == before, "exp: out-of-range team or target and a NaN amount are ignored" );
	AddEvent( e, 0, 0, ExpEvent::Explode, 3.0f );
	AddEvent( e, 0, 1, ExpEvent::Plant );
	AddEvent( e, 1, 1, ExpEvent::Defuse );
	AddEvent( e, 0, 1, ExpEvent::AttackedNoPlant );
	Check( e.team[0][0].explosions == 3.0f && e.team[0][1].plants == 1.0f && e.team[1][1].defuses == 1.0f && e.team[0][1].attackedNoPlant == 1.0f, "exp: every site event goes to its own counter" );
	// Special Force at site 0: 3 x 3 explosions + 0 plants + 0.5 x 2 deaths - 0 defuses - 0.25 x 0 = 10; Rebels: 0 + 0.5 x 0 - 0 - 9 - 0.25 x 2 = -9.5
	Check( fabsf( LossScore( e, 1, 0 ) - 10.0f ) < 1e-4f && fabsf( LossScore( e, 0, 0 ) + 9.5f ) < 1e-4f, "exp: LossScore at a site, both teams (10 and -9.5)" );
	// site 1: SF 0 + 1 plant - 2 defuses = -1; Rebels 2 attackedNoPlant - 1 plant = 1
	Check( fabsf( LossScore( e, 1, 1 ) + 1.0f ) < 1e-4f && fabsf( LossScore( e, 0, 1 ) - 1.0f ) < 1e-4f, "exp: LossScore at site 1 (-1 and 1)" );
	Check( LossScore( e, 3, 0 ) == 0.0f && LossScore( e, 0, 5 ) == 0.0f, "exp: LossScore out of range is 0" );
	DecayExperience( e );
	Check( e.rounds == 1 && fabsf( e.team[0][0].explosions - 2.4f ) < 1e-5f && fabsf( e.team[1][0].deaths - 1.6f ) < 1e-5f, "exp: decay x0.8 and the round count" );
	const float sh[2] = { 0.8f, 0.2f };
	SetPresence( e, sh, 2 );
	Check( fabsf( e.team[1][0].presence - 0.4f ) < 1e-5f && fabsf( e.team[1][1].presence - 0.1f ) < 1e-5f, "exp: presence is half the new share the first time" );
	SetPresence( e, sh, 2 );
	DecayExperience( e );
	Check( fabsf( e.team[1][0].presence - 0.6f ) < 1e-5f && fabsf( e.team[1][1].presence - 0.15f ) < 1e-5f, "exp: presence is a running average and is not decayed" );
	// a zone table: Rebels at zone 1: 3 x 2 escapes + 0.5 x 2 deaths - 2 x 1 vip kill = 5
	ResetExperience( e, 2, TargetKind::Zone );
	AddEvent( e, 1, 1, ExpEvent::Escape, 2.0f );
	AddEvent( e, 0, 1, ExpEvent::Death, 2.0f );
	AddEvent( e, 0, 1, ExpEvent::VipKill );
	Check( fabsf( LossScore( e, 0, 1 ) - 5.0f ) < 1e-4f && LossScore( e, 1, 1 ) == 0.0f && LossScore( e, 0, 0 ) == 0.0f, "exp: LossScore of a zone (5), none for Special Force" );
	Check( !strcmp( ExpEventName( ExpEvent::AttackedNoPlant ), "attackednoplant" ) && !strcmp( SplitModeName( SplitMode::Split ), "split" ) && !strcmp( SplitModeName( SplitMode::None ), "none" ), "exp: names" );
}

void TestBotSplitDefence( void )
{
	TargetExperience e;
	ResetExperience( e, 2, TargetKind::Site );
	const bool both[kMaxSites] = { true, true, true, true };
	DefenceIn in = { &e, 1, 2, both, 4 };
	DefenceOut o = DecideDefence( in );
	Check( o.mode == SplitMode::Split && o.count[0] == 2 && o.count[1] == 2, "defence: no experience, 4 bots, 2 sites -> an even split 2 / 2 (AC4)" );
	AddEvent( e, 0, 0, ExpEvent::Explode, 3.0f );
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Stack && o.top == 0 && o.count[0] == 3 && o.count[1] == 1, "defence: 3 explosions at A -> stack 3 / 1 with a watcher at B" );
	ResetExperience( e, 2, TargetKind::Site );
	AddEvent( e, 1, 0, ExpEvent::Death, 0.8f );		// loss 0.4: weights 1.4 / 1, share 0.583 < 0.6
	in.bots = 5;
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Split && o.count[0] == 3 && o.count[1] == 2, "defence: a mild loss at A -> split 3 / 2 (largest remainder)" );
	ResetExperience( e, 2, TargetKind::Site );
	in.bots = 1;
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Stack && o.count[0] == 1 && o.count[1] == 0, "defence: 1 bot picks one target (D7)" );
	in.bots = 0;
	o = DecideDefence( in );
	Check( o.mode == SplitMode::None && o.count[0] == 0 && o.count[1] == 0, "defence: 0 bots -> no decision" );
	const bool onlyB[kMaxSites] = { false, true, true, true };
	in = { &e, 1, 2, onlyB, 4 };
	o = DecideDefence( in );
	Check( o.mode == SplitMode::None && o.top == 1 && o.count[1] == 4 && o.count[0] == 0, "defence: one reachable site -> all there, mode none (AC5)" );
	const bool none[kMaxSites] = { false, false, false, false };
	in.reachable = none;
	o = DecideDefence( in );
	Check( o.mode == SplitMode::None && o.top == -1 && o.count[0] + o.count[1] == 0, "defence: no reachable site -> nobody is dealt" );
	ResetExperience( e, 3, TargetKind::Site );
	in = { &e, 1, 3, both, 2 };
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Split && o.count[0] == 1 && o.count[1] == 1 && o.count[2] == 0, "defence: 3 sites, 2 bots -> the two best, one each" );
	AddEvent( e, 0, 2, ExpEvent::Explode, 2.0f );
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Stack && o.count[2] == 1 && o.count[0] + o.count[1] == 1, "defence: 3 sites, 2 bots, losses at C -> C and one watcher" );
	in = { &e, 1, 3, both, 7 };
	o = DecideDefence( in );
	Check( o.count[0] + o.count[1] + o.count[2] == 7 && o.count[0] >= 1 && o.count[1] >= 1 && o.count[2] > o.count[0], "defence: the counts always add up to the bots, a watcher at each site" );
	// zones: Rebel guards
	ResetExperience( e, 2, TargetKind::Zone );
	in = { &e, 0, 2, both, 4 };
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Split && o.count[0] == 2 && o.count[1] == 2, "defence: zones, no experience -> 2 / 2" );
	AddEvent( e, 1, 0, ExpEvent::Escape, 3.0f );
	in.bots = 3;
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Stack && o.top == 0 && o.count[0] == 2 && o.count[1] == 1, "defence: zones, 3 escapes through zone 0 -> stack 2 / 1" );
	in = { nullptr, 1, 2, both, 4 };
	o = DecideDefence( in );
	Check( o.mode == SplitMode::Split && o.count[0] == 2, "defence: no table at all is the even split" );
}

void TestBotSplitAttack( void )
{
	const bool both[kMaxSites] = { true, true, true, true };
	float w[kMaxSites] = { 1.0f, 1.0f, 0.0f, 0.0f };
	AttackIn in = { w, 2, both, 6, 0, 0.1f };
	AttackOut o = DecideAttack( in );
	Check( o.mode == SplitMode::Split && o.plan == 0 && o.second == 1 && o.secondCount == 2, "attack: equal sites, 6 bots, roll 0.1 -> split, 2 go to the second site" );
	in.roll = 0.9f;
	Check( DecideAttack( in ).mode == SplitMode::Stack, "attack: roll 0.9 -> stack" );
	in.roll = 0.1f;
	in.bots = 3;
	Check( DecideAttack( in ).mode == SplitMode::Stack, "attack: 3 bots never split" );
	in.bots = 4;
	Check( DecideAttack( in ).secondCount == 1, "attack: 4 bots -> one goes to the second site" );
	in.bots = 6;
	w[1] = 0.7f;
	Check( DecideAttack( in ).mode == SplitMode::Stack, "attack: a site worse by more than 20 % -> stack" );
	w[1] = 0.85f;
	Check( DecideAttack( in ).mode == SplitMode::Split, "attack: within 20 % -> split" );
	w[1] = 1.0f;
	const bool noB[kMaxSites] = { true, false, true, true };
	in.reachable = noB;
	o = DecideAttack( in );
	Check( o.mode == SplitMode::Stack && o.second == -1, "attack: an unreachable second site is never chosen" );
	in.reachable = both;
	in.targets = 1;
	Check( DecideAttack( in ).mode == SplitMode::None, "attack: one site -> no decision (AC5)" );
	in.targets = 2;
	in.plan = -1;
	Check( DecideAttack( in ).mode == SplitMode::None, "attack: no plan site -> none" );
	in.plan = 0;
	in.bots = 0;
	Check( DecideAttack( in ).mode == SplitMode::None, "attack: no bots -> none" );

	TargetExperience e;
	ResetExperience( e, 2, TargetKind::Site );
	Check( fabsf( ExpAttackFactor( e, 0 ) - 1.5f ) < 1e-5f && ExpAttackFactor( e, 0 ) == ExpAttackFactor( e, 1 ), "attack: no experience -> the same factor (1.5) at every site" );
	AddEvent( e, 0, 0, ExpEvent::Explode, 10.0f );
	AddEvent( e, 0, 1, ExpEvent::AttackedNoPlant, 10.0f );
	Check( ExpAttackFactor( e, 0 ) == 3.0f && ExpAttackFactor( e, 1 ) == 0.25f, "attack: the factor clamps at 3 and 0.25" );
	Check( ExpAttackFactor( e, 5 ) == 1.0f, "attack: an unknown site has factor 1" );
	const float sh[2] = { 0.0f, 1.0f };
	ResetExperience( e, 2, TargetKind::Site );
	SetPresence( e, sh, 2 );
	Check( ExpAttackFactor( e, 0 ) > ExpAttackFactor( e, 1 ), "attack: the site with the Special Force present is less attractive" );

	const float p[2] = { 1.0f, 1.0f };
	Check( PickWeighted( p, 2, 0.25f ) == 0 && PickWeighted( p, 2, 0.75f ) == 1 && PickWeighted( p, 2, 5.0f ) == 1 && PickWeighted( p, 2, -1.0f ) == 0, "pick: the roll falls on the cumulative weights, clamped" );
	const float z[2] = { 0.0f, 0.0f }, y[2] = { 0.0f, 2.0f };
	Check( PickWeighted( z, 2, 0.5f ) == -1 && PickWeighted( y, 2, 0.0f ) == 1 && PickWeighted( nullptr, 2, 0.5f ) == -1, "pick: zero weights are never picked, none -> -1" );
}

void TestBotZoneGuard( void )
{
	Check( ZoneGuardCount( 5, 1 ) == 0 && ZoneGuardCount( 1, 1 ) == 0 && ZoneGuardCount( 5, 0 ) == 0, "zone guard: one zone (or none) -> no guard (AC5)" );
	Check( ZoneGuardCount( 1, 2 ) == 1 && ZoneGuardCount( 4, 2 ) == 2 && ZoneGuardCount( 5, 2 ) == 3 && ZoneGuardCount( 0, 2 ) == 0, "zone guard: two zones -> ceil( n / 2 ) (1, 2, 3; none for 0)" );
	VipSelf s = SelfOf( Team::Rebel );
	s.guardZone = 1;
	VipOrder o = DecideVip( VipFacts(), s );
	Check( o.role == Role::Guard && o.task == TaskId::MoveToPosition && o.goal == VipOrder::Goal::Zone && o.zone == 1, "zone guard: a Rebel with a guard zone -> Guard / Zone 1" );
	s.guardZone = -1;
	o = DecideVip( VipFacts(), s );
	Check( o.role == Role::Hunt && o.zone == -1, "zone guard: -1 -> Hunt as before" );
	s.guardZone = 0;
	s.hasZone = false;
	Check( DecideVip( VipFacts(), s ).role == Role::Hunt, "zone guard: no zone on the map -> Hunt" );
	s.hasZone = true;
	Check( DecideVip( VipFacts( true, Phase::Freeze ), s ).role == Role::None && DecideVip( VipFacts( false ), s ).role == Role::None, "zone guard: only in a Live VIP round" );
	s.alive = false;
	Check( DecideVip( VipFacts(), s ).role == Role::None, "zone guard: a dead bot -> no order" );
	VipSelf sf = SelfOf( Team::SpecialForce );
	sf.guardZone = 1;
	Check( DecideVip( VipFacts(), sf ).role == Role::Escort, "zone guard: a Special Force bot ignores the Rebel guard zone" );
}

// ---- P15bb.5: hard and expert bots keep apart in a fight ----
Mate MateAt( float x, float y, int ent, bool exempt = false, bool spacer = false )
{
	Mate m;
	m.pos = Vec3{ x, y, 0.0f };
	m.ent = ent;
	m.exempt = exempt;
	m.spacer = spacer;
	return m;
}

void TestBotSpacingActive( void )
{
	SpacingActiveIn in = { Difficulty::Hard, true, 99.0f, 99.0f, false, false, false };
	Check( SpacingActive( in ), "spacing active: hard in a fight task" );
	in.d = Difficulty::Expert;
	Check( SpacingActive( in ), "spacing active: expert in a fight task" );
	bool never = true;
	for( Difficulty d : { Difficulty::Easy, Difficulty::Normal } )
	{
		in = { d, true, 0.0f, 0.0f, true, false, false };
		never = never && !SpacingActive( in );
	}
	Check( never, "spacing active: easy and normal never (AC5)" );
	in = { Difficulty::Hard, false, 1.0f, 99.0f, false, false, false };
	Check( SpacingActive( in ), "spacing active: seen 1 s ago" );
	in = { Difficulty::Hard, false, 99.0f, 2.0f, false, false, false };
	Check( SpacingActive( in ), "spacing active: hit 2 s ago" );
	in = { Difficulty::Hard, false, 99.0f, 99.0f, true, false, false };
	Check( SpacingActive( in ), "spacing active: an enemy known near" );
	in = { Difficulty::Hard, false, 99.0f, 99.0f, false, false, false };
	Check( !SpacingActive( in ), "spacing active: Server-only knowledge and no fight -> off (AC3, spawn)" );
	in = { Difficulty::Hard, false, 3.0f, 4.0f, false, false, false };
	Check( !SpacingActive( in ), "spacing active: seen 3 s and hit 4 s ago, nothing known -> off" );
	in = { Difficulty::Hard, true, 0.0f, 0.0f, true, true, false };
	Check( !SpacingActive( in ), "spacing active: an exempt task -> off" );
	in = { Difficulty::Hard, true, 0.0f, 0.0f, true, false, true };
	Check( !SpacingActive( in ), "spacing active: a ladder or swim -> off" );
	Check( SpacerDifficulty( Difficulty::Hard ) && SpacerDifficulty( Difficulty::Expert ) && !SpacerDifficulty( Difficulty::Easy ) && !SpacerDifficulty( Difficulty::Normal ), "spacer difficulty: hard and expert only" );
}

void TestBotSpacingRadius( void )
{
	Check( Near( SpacingRadius( 300.0f, 0 ), 157.0f ) && Near( SpacingRadius( 128.0f, 1 ), 157.0f ), "spacing radius: an open place 157 u (4 m)" );
	Check( Near( SpacingRadius( 100.0f, 0 ), 40.0f ) && Near( SpacingRadius( 127.9f, 0 ), 40.0f ), "spacing radius: width below 128 -> 40 u" );
	bool links = true;
	for( int st = 2; st <= 6; st++ )
		links = links && Near( SpacingRadius( 300.0f, st ), 40.0f );
	Check( links, "spacing radius: crouch, jump, ladder, swim, drop links -> 40 u at any width" );
	Check( Near( SpacingRadius( NAN, 0 ), 40.0f ) && Near( SpacingRadius( -5.0f, 0 ), 40.0f ), "spacing radius: NaN and negative width -> 40 u" );
}

void TestBotSpacingWalk( void )
{
	Mate m[2];
	float waited[2] = { 0.0f, 0.0f };
	SpacingWalkIn in = { Vec3{ 0, 0, 0 }, 0.0f, 5, 157.0f, m, 1, waited, false };
	m[0] = MateAt( 100.0f, 0.0f, 3 );
	SpacingWalkOut o = SpacingWalk( in );
	Check( o.waitFwd && o.waitOn == 0, "spacing walk: a mate 100 u ahead -> wait" );
	waited[0] = 1.0f;
	o = SpacingWalk( in );
	Check( !o.waitFwd, "spacing walk: after 1.0 s waited, walk on" );
	waited[0] = 0.0f;
	m[0] = MateAt( 0.0f, 100.0f, 3 );		// yaw 0 faces +x; +y is the left
	o = SpacingWalk( in );
	Check( !o.waitFwd && o.lateral > 0.0f, "spacing walk: a mate 100 u to the left -> lateral right" );
	m[0] = MateAt( 0.0f, -100.0f, 3 );
	o = SpacingWalk( in );
	Check( !o.waitFwd && o.lateral < 0.0f, "spacing walk: a mate 100 u to the right -> lateral left" );
	m[0] = MateAt( 200.0f, 0.0f, 3 );
	o = SpacingWalk( in );
	Check( !o.waitFwd && o.lateral == 0.0f, "spacing walk: a mate 200 u ahead -> nothing" );
	m[0] = MateAt( 100.0f, 0.0f, 3, true );
	o = SpacingWalk( in );
	Check( !o.waitFwd && o.lateral == 0.0f, "spacing walk: an exempt mate -> nothing" );
	m[0] = MateAt( -100.0f, 0.0f, 3 );
	o = SpacingWalk( in );
	Check( !o.waitFwd && o.lateral == 0.0f, "spacing walk: a mate behind -> nothing" );
	m[0] = MateAt( 100.0f, 0.0f, 9, false, true );		// two spacers: self 5 < mate 9 -> self walks
	o = SpacingWalk( in );
	Check( !o.waitFwd, "spacing walk: two spacers, the lower entity index walks" );
	in.selfEnt = 12;
	o = SpacingWalk( in );
	Check( o.waitFwd, "spacing walk: two spacers, the higher entity index waits" );
	in.selfEnt = 5;
	m[0] = MateAt( 100.0f, 0.0f, 9 );
	m[0].waiting = true;
	o = SpacingWalk( in );
	Check( !o.waitFwd, "spacing walk: the lower index never waits on a mate that is waiting (no mutual waits)" );
	in.selfEnt = 12;
	o = SpacingWalk( in );
	Check( o.waitFwd, "spacing walk: the higher index may wait on a waiting mate" );
	in.selfEnt = 5;
	m[0] = MateAt( 100.0f, 0.0f, 3 );
	m[0].waiting = false;
	in.selfLeads = true;
	o = SpacingWalk( in );
	Check( !o.waitFwd, "spacing walk: a leader (C4 carrier, VIP) never waits" );
	in.selfLeads = false;
	in.n = 0;
	o = SpacingWalk( in );
	Check( !o.waitFwd && o.lateral == 0.0f && o.waitOn == -1, "spacing walk: no mates -> zero" );
	in.n = 2;
	m[0] = MateAt( 0.0f, 100.0f, 3 );
	m[1] = MateAt( 0.0f, 60.0f, 4 );
	o = SpacingWalk( in );
	Check( o.lateral <= 1.0f && o.lateral > 0.0f, "spacing walk: lateral stays within 1" );
}

void TestBotSpacingSlide( void )
{
	Vec3 dir;
	float need;
	Mate m[2];
	m[0] = MateAt( 0.0f, 100.0f, 3 );		// left of a bot aiming along +x
	Check( !SpacingSlide( Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, 157.0f, m, 0, dir, need ), "spacing slide: no mates -> false" );
	m[0] = MateAt( 400.0f, 0.0f, 3 );
	Check( !SpacingSlide( Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, 157.0f, m, 1, dir, need ), "spacing slide: nobody within the radius -> false" );
	m[0] = MateAt( 0.0f, 100.0f, 3 );
	bool ok = SpacingSlide( Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, 157.0f, m, 1, dir, need );
	Check( ok && Near( dir.x, 0.0f ) && dir.y < -0.99f && Near( dir.z, 0.0f ), "spacing slide: perpendicular to the aim, away from the mate" );
	Check( need > 50.0f && need <= kSpacingSlideMax + 0.01f, "spacing slide: the distance to the radius" );
	m[0] = MateAt( 0.0f, 10.0f, 3 );
	SpacingSlide( Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, 157.0f, m, 1, dir, need );
	Check( Near( need, kSpacingSlideMax ), "spacing slide: capped at 128 u" );
	m[0] = MateAt( 0.0f, 100.0f, 3 );
	m[1] = MateAt( 0.0f, -300.0f, 4 );
	SpacingSlide( Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, 157.0f, m, 2, dir, need );
	Check( dir.y < 0.0f, "spacing slide: mates on both sides -> the side with the larger gap" );
	m[0] = MateAt( 0.0f, 100.0f, 3, true );
	Check( !SpacingSlide( Vec3{ 0, 0, 0 }, Vec3{ 1, 0, 0 }, 157.0f, m, 1, dir, need ), "spacing slide: an exempt mate is ignored" );
	m[0] = MateAt( 0.0f, 100.0f, 3 );
	m[1] = MateAt( 0.0f, 50.0f, 4 );
	Check( NearestTooClose( Vec3{ 0, 0, 0 }, 157.0f, m, 2 ) == 1 && NearestTooClose( Vec3{ 0, 0, 0 }, 30.0f, m, 2 ) == -1, "nearest too close: the nearest, -1 for none" );
	m[1] = MateAt( 0.0f, 50.0f, 4, true );
	Check( NearestTooClose( Vec3{ 0, 0, 0 }, 157.0f, m, 2 ) == 0, "nearest too close: exempt skipped" );
}


// ---- P15bb.6: bots carry the ballistic shield ----
void TestBotShieldAllowed( void )
{
	Check( !ShieldBotsAllowed( ShieldMapRule::MeleeOnly, false ) && !ShieldBotsAllowed( ShieldMapRule::MeleeOnly, true ), "shield bots: a melee-only map (fy_, aim_) -> none, in or out of a VIP round" );
	Check( !ShieldBotsAllowed( ShieldMapRule::Normal, true ), "shield bots: a VIP round (as_) -> none (only the VIP, P15ba.4)" );
	Check( ShieldBotsAllowed( ShieldMapRule::Normal, false ), "shield bots: any other map and mode -> allowed" );
}

void TestBotShieldCapRows( void )
{
	const int rowOf[][2] = { { 0, 0 }, { 1, 0 }, { 3, 0 }, { 4, 1 }, { 8, 1 }, { 9, 2 }, { 16, 2 }, { 17, 3 }, { 24, 3 }, { 25, 4 }, { 32, 4 }, { 64, 4 }, { -5, 0 } };
	bool rowsOk = true;
	for( const auto &r : rowOf )
		rowsOk = rowsOk && ShieldCapRow( r[0] ) == r[1];
	Check( rowsOk, "shield cap rows: 0-3 -> row 0, 4-8 -> 1, 9-16 -> 2, 17-24 -> 3, 25+ -> 4, a negative count -> row 0" );
	Check( ShieldCapRow( 3 ) == 0 && ShieldCapRow( 4 ) == 1 && ShieldCapRow( 8 ) == 1 && ShieldCapRow( 9 ) == 2, "shield cap rows: the boundaries 3/4 and 8/9" );
	Check( ShieldCapRow( 16 ) == 2 && ShieldCapRow( 17 ) == 3 && ShieldCapRow( 24 ) == 3 && ShieldCapRow( 25 ) == 4, "shield cap rows: the boundaries 16/17 and 24/25" );
	Check( ShieldCapOfRow( 0 ) == 1 && ShieldCapOfRow( 1 ) == 1 && ShieldCapOfRow( 2 ) == 2 && ShieldCapOfRow( 3 ) == 3 && ShieldCapOfRow( 4 ) == 4, "shield cap rows: the caps are 1, 1, 2, 3, 4" );
	Check( ShieldCapOfRow( -1 ) == 1 && ShieldCapOfRow( 9 ) == 4, "shield cap rows: a row outside 0..4 is clamped" );
	Check( !strcmp( ShieldRowName( 0 ), "1-3" ) && !strcmp( ShieldRowName( 1 ), "4-8" ) && !strcmp( ShieldRowName( 2 ), "9-16" ) && !strcmp( ShieldRowName( 3 ), "17-24" ) && !strcmp( ShieldRowName( 4 ), "25+" ), "shield cap rows: the row names" );
	Check( !strcmp( ShieldRowName( -1 ), "1-3" ) && !strcmp( ShieldRowName( 7 ), "25+" ), "shield cap rows: a row name outside 0..4 is clamped" );
	Check( kShieldMaxCount == 4 && kShieldRowCount == 5, "shield cap rows: the largest cap is 4, five rows" );
}

void TestBotShieldCount( void )
{
	const int smallTeams[3] = { 1, 2, 3 };
	bool edgeOk = true;
	for( int people : smallTeams )
		edgeOk = edgeOk && ShieldCountDraw( people, 0.0f ) == 1 && ShieldCountDraw( people, 0.2999f ) == 1 && ShieldCountDraw( people, 0.30f ) == 0 && ShieldCountDraw( people, 0.9999f ) == 0;
	Check( edgeOk, "shield count: 1-3 people, roll 0 and 0.2999 -> 1, roll 0.30 and 0.9999 -> 0" );
	int ones = 0;
	for( int i = 0; i < 1000; i++ )
		ones += ShieldCountDraw( 2, (float)i / 1000.0f );
	Check( ones >= 299 && ones <= 301, "shield count: 1-3 people, 1000 evenly spread rolls -> 300 (+-1) shield bots, the 30 % rate" );
	const int rowPeople[4] = { 4, 9, 17, 25 };
	for( int r = 0; r < 4; r++ )
	{
		const int cap = ShieldCapOfRow( ShieldCapRow( rowPeople[r] ));
		int hist[6] = {};
		bool within = true;
		for( int i = 0; i < 1000; i++ )
		{
			const int n = ShieldCountDraw( rowPeople[r], ( (float)i + 0.5f ) / 1000.0f );
			if( n < 0 || n > cap )
				within = false;
			else
				hist[n]++;
		}
		bool even = within;
		for( int n = 0; n <= cap; n++ )
		{
			const int want = 1000 / ( cap + 1 );
			if( hist[n] < want - 1 || hist[n] > want + 1 )
				even = false;
		}
		Check( even, "shield count: rows 4-8, 9-16, 17-24, 25+: every value 0..cap is equally likely over 1000 rolls and none is above the cap" );
	}
	bool human = true;
	for( int i = 0; i < 1000; i++ )
		human = human && ShieldCountDraw( 4, (float)i / 1000.0f ) <= 1;
	Check( human, "shield count: a team of 4 (the human's case) never draws above 1" );
	Check( ShieldCountDraw( 4, NAN ) == 0 && ShieldCountDraw( 4, -1.0f ) == 0 && ShieldCountDraw( 2, NAN ) == 0 && ShieldCountDraw( 2, -1.0f ) == 0, "shield count: NaN and a negative roll -> 0 (no shield)" );
	Check( ShieldCountDraw( 4, 1.0f ) == 1 && ShieldCountDraw( 10, 7.0f ) == 2 && ShieldCountDraw( 20, 1.0f ) == 3 && ShieldCountDraw( 30, 7.0f ) == 4 && ShieldCountDraw( 2, 1.0f ) == 0 && ShieldCountDraw( 2, 7.0f ) == 0, "shield count: a roll of 1 or more -> the row's top (cap; 0 for 1-3 people)" );
	Check( ShieldCountPerRound( true ) && !ShieldCountPerRound( false ), "shield count: drawn per round in round modes, once per map in respawn modes" );
}

void TestBotShieldRedraw( void )
{
	Check( ShieldCountRedraw( -1, 4 ) && ShieldCountRedraw( -1, 0 ), "shield redraw: nothing drawn yet -> draw" );
	Check( !ShieldCountRedraw( 1, 4 ) && !ShieldCountRedraw( 1, 8 ), "shield redraw: the people stay in the same row (4-8) -> kept" );
	Check( ShieldCountRedraw( 1, 9 ) && ShieldCountRedraw( 1, 3 ), "shield redraw: the people move to the row above or below -> redraw" );
	Check( !ShieldCountRedraw( 2, 16 ) && ShieldCountRedraw( 2, 17 ), "shield redraw: 16 stays in 9-16, 17 moves out" );
	Check( !ShieldCountRedraw( 4, 40 ) && ShieldCountRedraw( 4, 24 ), "shield redraw: the top row keeps a bigger team, a smaller one redraws" );
	Check( !ShieldCountRedraw( 0, 1 ) && !ShieldCountRedraw( 0, 3 ) && ShieldCountRedraw( 0, 4 ), "shield redraw: the 1-3 row keeps 1 to 3 people" );
}

void TestBotShieldPick( void )
{
	CarrierCand c[5] = { { 1, true, false, false, false }, { 2, true, false, false, false }, { 3, true, false, false, false }, { 4, true, false, false, false }, { 5, true, false, false, false } };
	float rolls[2] = { 0.0f, 0.0f };
	int out[2] = { -1, -1 };
	Check( PickCarriers( c, 5, 2, rolls, out ) == 2 && out[0] == 1 && out[1] == 2, "shield pick: count 2 of 5, rolls 0 / 0 -> the first two" );
	rolls[0] = 0.99f;
	rolls[1] = 0.99f;
	Check( PickCarriers( c, 5, 2, rolls, out ) == 2 && out[0] == 5 && out[1] == 4 && out[0] != out[1], "shield pick: rolls 0.99 -> the last two, distinct" );
	rolls[0] = 0.5f;
	rolls[1] = 0.0f;
	int again[2];
	PickCarriers( c, 5, 2, rolls, out );
	PickCarriers( c, 5, 2, rolls, again );
	Check( out[0] == again[0] && out[1] == again[1] && out[0] == 3 && out[1] == 1, "shield pick: the same rolls give the same pick (deterministic, no repeat)" );
	CarrierCand one[3] = { { 7, true, false, false, false }, { 8, false, false, false, false }, { 9, true, false, false, false } };
	one[2].isVip = true;
	Check( PickCarriers( one, 3, 2, rolls, out ) == 1 && out[0] == 7, "shield pick: count 2 with one eligible bot -> one (a dead bot and the VIP never)" );
	CarrierCand bad[4] = { { 1, true, false, true, false }, { 2, true, false, false, true }, { 3, false, false, false, false }, { 4, true, true, false, false } };
	Check( PickCarriers( bad, 4, 2, rolls, out ) == 0, "shield pick: a C4 carrier, a kicked, a dead bot and the VIP are never picked" );
	Check( PickCarriers( c, 5, 0, rolls, out ) == 0 && PickCarriers( c, 0, 2, rolls, out ) == 0 && PickCarriers( nullptr, 5, 2, rolls, out ) == 0 && PickCarriers( c, 5, 2, nullptr, out ) == 0, "shield pick: count 0, no candidates, null -> none" );
	{
		CarrierCand six[6] = { { 1, true, false, false, false }, { 2, true, false, false, false }, { 3, true, false, false, false }, { 4, true, false, false, false }, { 5, true, false, false, false }, { 6, true, false, false, false } };
		float r4[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		int o4[4] = { -1, -1, -1, -1 };
		Check( PickCarriers( six, 6, 4, r4, o4 ) == 4 && o4[0] == 1 && o4[1] == 2 && o4[2] == 3 && o4[3] == 4, "shield pick: count 4 of 6 eligible -> 4 distinct" );
		Check( PickCarriers( six, 2, 4, r4, o4 ) == 2, "shield pick: count 4 of 2 eligible -> 2 (every eligible bot)" );
	}
	float nanRolls[2] = { NAN, -1.0f };
	Check( PickCarriers( c, 5, 2, nanRolls, out ) == 2 && out[0] == 1 && out[1] == 2, "shield pick: a NaN or negative roll is the first candidate" );
	float big[2] = { 5.0f, 5.0f };
	Check( PickCarriers( c, 5, 2, big, out ) == 2 && out[0] == 5 && out[1] == 4, "shield pick: a roll above 1 clamps to the last candidate" );
}

void TestBotShieldSpawnRule( void )
{
	Check( SpawnTakesShield( 0, 2 ) && SpawnTakesShield( 1, 2 ) && !SpawnTakesShield( 2, 2 ), "shield spawn: count 2 -> the first two spawns take it, the third not" );
	Check( SpawnTakesShield( 0, 1 ) && !SpawnTakesShield( 1, 1 ), "shield spawn: count 1" );
	Check( !SpawnTakesShield( 0, 0 ) && !SpawnTakesShield( 3, 2 ), "shield spawn: count 0 or over the count -> no" );
	Check( SpawnTakesShield( 0, 4 ) && SpawnTakesShield( 3, 4 ) && !SpawnTakesShield( 4, 4 ), "shield spawn: count 4 -> the first four take it, the fifth not" );
	Check( !SpawnTakesShield( 2, 1 ) && !SpawnTakesShield( 1, 0 ), "shield spawn: a smaller count than the carriers -> no new carrier (nobody is stripped)" );
}

void TestBotShieldPickup()
{
	ShieldPickupIn in = { true, true, true, false, false, false, 1, 2 };
	Check( MayPickUpShield( in ), "shield pickup: every gate passes -> true" );
	ShieldPickupIn g = in; g.allowed = false;
	Check( !MayPickUpShield( g ), "shield pickup: not allowed (as_, fy_, aim_) -> false" );
	g = in; g.itemIsShield = false;
	Check( !MayPickUpShield( g ), "shield pickup: not a shield -> false" );
	g = in; g.primaryFree = false;
	Check( !MayPickUpShield( g ), "shield pickup: Primary slot taken -> false" );
	g = in; g.enemySeen = true;
	Check( !MayPickUpShield( g ), "shield pickup: an enemy seen -> false" );
	g = in; g.isVip = true;
	Check( !MayPickUpShield( g ), "shield pickup: the VIP -> false" );
	g = in; g.banned = true;
	Check( !MayPickUpShield( g ), "shield pickup: banned -> false" );
	g = in; g.livingCarriers = 2;
	Check( !MayPickUpShield( g ), "shield pickup: the team at its count -> false" );
	g = in; g.livingCarriers = 0; g.count = 1;
	Check( MayPickUpShield( g ), "shield pickup: under a count of 1 -> true" );
	g = in; g.livingCarriers = 0; g.count = 0;
	Check( !MayPickUpShield( g ), "shield pickup: a count of 0 -> false" );
	g = in; g.livingCarriers = 3; g.count = 2;
	Check( !MayPickUpShield( g ), "shield pickup: more carriers than a smaller count -> false" );
	g = in; g.livingCarriers = 3; g.count = 4;
	Check( MayPickUpShield( g ), "shield pickup: 3 carriers of a count of 4 -> true" );
}

void TestBotShieldRoles( void )
{
	TeamState t = Ts();
	SelfState sf = Sf( 1 );
	sf.shieldCarrier = true;
	Order o = Decide( LiveFacts(), sf, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Hunt && o.task == TaskId::HuntEnemy, "shield roles: an SF carrier with a defend site hunts, never Defend / Camp" );
	sf.defendSite = -1;
	Check( Decide( LiveFacts(), sf, t, BombKind::None, false, 0.0f, 10.0f ).role == Role::Hunt, "shield roles: an SF carrier with no site hunts" );
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), sf, t, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Hunt, "shield roles: after a plant a non-defuser SF carrier hunts (toward the known bomb), never Cover" );
	o = Decide( LiveFacts( 1, 100.0f, 8.0f ), sf, t, BombKind::Planted, true, 8.0f, 10.0f );
	Check( o.role == Role::Escape && o.task == TaskId::EscapeFromBomb, "shield roles: an SF carrier near the blast escapes" );
	TeamState d = t;
	d.iAmDefuser = true;
	d.travelToBomb = 8.0f;
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), sf, d, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Defuse, "shield roles: a carrier who is the defuser still defuses" );
	o = Decide( LiveFacts( 1, 100.0f, 9.0f ), sf, d, BombKind::Planted, true, 9.0f, 5.0f );
	Check( o.role != Role::Cover && o.role != Role::Defend && o.role != Role::Guard, "shield roles: an SF defuser carrier who cannot make it is never Cover" );
	SelfState rb = Rebel( false, false );
	rb.shieldCarrier = true;
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), rb, t, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Escort && o.task == TaskId::MoveToPosition && o.site == t.planSite, "shield roles: a Rebel carrier after the plant goes to the plan site (Escort), never Guard / Camp" );
	o = Decide( LiveFacts( 1, 100.0f, 8.0f ), rb, t, BombKind::Planted, true, 8.0f, 10.0f );
	Check( o.role == Role::Escape, "shield roles: a Rebel carrier near the blast escapes" );
	o = Decide( LiveFacts(), rb, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Escort && o.site == t.planSite, "shield roles: a Rebel carrier before the plant escorts the plan site as any Rebel" );
	SelfState c4 = Rebel( true, false );
	c4.shieldCarrier = true;
	o = Decide( LiveFacts(), c4, t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Carry && o.wantC4, "shield roles: the C4 order of a carrier is unchanged" );
	SelfState plain = Sf( 1 );
	Check( Decide( LiveFacts(), plain, t, BombKind::None, false, 0.0f, 10.0f ).role == Role::Defend, "shield roles: with shieldCarrier false the result is as before" );
	Check( Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf(), t, BombKind::Planted, true, 40.0f, 10.0f ).role == Role::Cover, "shield roles: a plain SF non-defuser still covers" );
	Check( Decide( LiveFacts( 1, 100.0f, 40.0f ), Rebel(), t, BombKind::Planted, true, 40.0f, 10.0f ).role == Role::Guard, "shield roles: a plain Rebel still guards" );
	Check( Decide( LiveFacts( 0, 100.0f ), sf, Ts(), BombKind::None, false, 0.0f, 10.0f ).role != Role::None && Decide( MissionFacts{ true, Phase::Freeze, 1, 100.0f, 0, 0.0f }, sf, t, BombKind::None, false, 0.0f, 10.0f ).role == Role::None, "shield roles: no order in Freeze for a carrier either" );
}

// ---- P15bb.7: shield cover ----
FollowCand FC( int ent, Difficulty d, float path )
{
	FollowCand c = { ent, d, true, true, false, false, false, false, false, path, 99.0f };
	return c;
}

void TestBotFollowPick( void )
{
	FollowCand c[6];
	Check( PickFollower( c, 0 ) == -1, "follow pick: nobody -> -1" );
	c[0] = FC( 3, Difficulty::Easy, 100.0f );
	c[1] = FC( 4, Difficulty::Normal, 100.0f );
	Check( PickFollower( c, 2 ) == -1, "follow pick: easy and normal never follow" );
	c[0] = FC( 3, Difficulty::Hard, 300.0f );
	c[1] = FC( 4, Difficulty::Expert, 200.0f );
	Check( PickFollower( c, 2 ) == 1, "follow pick: hard and expert follow, the shortest path wins" );
	c[0] = FC( 7, Difficulty::Hard, 200.0f );
	c[1] = FC( 5, Difficulty::Hard, 200.0f );
	Check( PickFollower( c, 2 ) == 1, "follow pick: a tie goes to the lower entity index" );
	const char *names[8] = { "dead", "not a teammate", "a holder", "the VIP", "on a bomb task", "carries the C4", "already following", "released 2.9 s ago" };
	for( int k = 0; k < 8; k++ )
	{
		c[0] = FC( 3, Difficulty::Hard, 100.0f );
		if( k == 0 ) c[0].alive = false;
		if( k == 1 ) c[0].teammate = false;
		if( k == 2 ) c[0].isHolder = true;
		if( k == 3 ) c[0].isVip = true;
		if( k == 4 ) c[0].onBombTask = true;
		if( k == 5 ) c[0].carriesC4 = true;
		if( k == 6 ) c[0].following = true;
		if( k == 7 ) c[0].sinceReleased = 2.9f;
		char nm[64];
		snprintf( nm, sizeof( nm ), "follow pick: %s is never picked", names[k] );
		Check( PickFollower( c, 1 ) == -1, nm );
	}
	c[0] = FC( 3, Difficulty::Hard, 100.0f );
	c[0].sinceReleased = 3.1f;
	Check( PickFollower( c, 1 ) == 0, "follow pick: released 3.1 s ago is fine again" );
	c[0] = FC( 3, Difficulty::Hard, 1201.0f );
	Check( PickFollower( c, 1 ) == -1, "follow pick: a path of 1201 u is too long" );
	c[0] = FC( 3, Difficulty::Hard, 1200.0f );
	Check( PickFollower( c, 1 ) == 0, "follow pick: a path of 1200 u is fine" );
	c[0] = FC( 3, Difficulty::Hard, NAN );
	Check( PickFollower( c, 1 ) == -1, "follow pick: a NaN path is never picked" );
}

void TestBotFollowActive( void )
{
	FollowActiveIn in = { true, true, false, false, false };
	Check( !FollowActive( in ), "follow active: no fight, nothing known, not advancing -> off" );
	in = { true, true, true, false, false };
	Check( FollowActive( in ), "follow active: a fight near -> on" );
	in = { true, true, false, true, false };
	Check( FollowActive( in ), "follow active: an enemy known near -> on" );
	in = { true, true, false, false, true };
	Check( FollowActive( in ), "follow active: the holder advancing -> on" );
	in = { false, true, true, true, true };
	Check( !FollowActive( in ), "follow active: a dead holder -> off" );
	in = { true, false, true, true, true };
	Check( !FollowActive( in ), "follow active: no shield -> off" );
}

void TestBotFollowSlot( void )
{
	const Vec3 h = { 100.0f, 200.0f, 30.0f };
	Vec3 s = FollowSlot( h, 0.0f, 0, kFollowBack, kFollowSide );
	Check( Near( s.x, 44.0f ) && Near( s.y, 200.0f ) && Near( s.z, 30.0f ), "follow slot: 56 u straight behind along yaw 0, the holder's z" );
	s = FollowSlot( h, 0.0f, 1, kFollowBack, kFollowSide );
	Check( Near( s.x, 44.0f ) && Near( s.y, 152.0f ), "follow slot: side +1 is 48 u to the right (yaw 0 faces +x, right is -y)" );
	s = FollowSlot( h, 0.0f, -1, kFollowBack, kFollowSide );
	Check( Near( s.x, 44.0f ) && Near( s.y, 248.0f ), "follow slot: side -1 is 48 u to the left" );
	s = FollowSlot( h, 90.0f, 1, kFollowBack, kFollowSide );
	Check( Near( s.x, 148.0f ) && Near( s.y, 144.0f ), "follow slot: yaw 90, right side" );
	s = FollowSlot( h, 180.0f, -1, kFollowBack, kFollowSide );
	Check( Near( s.x, 156.0f ) && Near( s.y, 152.0f ), "follow slot: yaw 180, left side" );
	s = FollowSlot( h, -90.0f, 0, kFollowBack, kFollowSide );
	Check( Near( s.x, 100.0f ) && Near( s.y, 256.0f ), "follow slot: negative yaw, straight behind" );
	s = FollowSlot( h, NAN, 1, kFollowBack, kFollowSide );
	Check( Near( s.x, 100.0f ) && Near( s.y, 200.0f ) && Near( s.z, 30.0f ), "follow slot: a NaN yaw gives the holder's position" );
	s = FollowSlot( h, 0.0f, 0, kFollowLoose, 0.0f );
	Check( Near( s.x, 4.0f ), "follow slot: the loose slot is 96 u behind" );
}

void TestBotCrouchJump( void )
{
	Check( ButtonsFor( 7, true, false, false, false, false ) == kBtnJump, "crouchjump: on the ground -> jump, no duck" );
	Check( ButtonsFor( 7, false, false, false, false, false ) == kBtnDuck, "crouchjump: in the air -> duck, no jump" );
	Check( ButtonsFor( 3, false, false, false, false, false ) == 0 && ButtonsFor( 3, true, false, false, false, false ) == kBtnJump, "crouchjump: a plain jump still never ducks" );
	Check( tf_nav::TakeoffNow( 300.0f, false, false ) == false && tf_nav::TakeoffNow( 300.0f, true, false ) == false && tf_nav::TakeoffNow( 300.0f, false, true ) == false, "takeoff: far from the node, no ledge seen -> walk on" );
	Check( tf_nav::TakeoffNow( 300.0f, true, true ), "takeoff: a ledge face ahead with room above -> jump" );
	Check( tf_nav::TakeoffNow( 40.0f, false, false ) && tf_nav::TakeoffNow( 12.0f, false, false ) && !tf_nav::TakeoffNow( 40.5f, false, false ), "takeoff: within 40 u of the node -> jump whatever the probes say" );
}

void TestTakeoffDistance( void )
{
	const float d41 = tf_nav::TakeoffProbeDistance( 41.0f, false, 800.0f, 147.5f ), d48 = tf_nav::TakeoffProbeDistance( 48.0f, true, 800.0f, 147.5f ), d59 = tf_nav::TakeoffProbeDistance( 59.0f, true, 800.0f, 147.5f );
	Check( d41 > 49.0f && d41 < 53.0f, "takeoff distance: a 41 u ledge is looked for 49 to 53 u ahead" );
	Check( d48 > 36.0f && d48 < 41.0f && d59 > d48 && d59 < 56.0f, "takeoff distance: a crouch-jumped 48 u ledge 36 to 41 u, a 59 u one farther" );
	Check( tf_nav::TakeoffProbeDistance( 18.0f, true, 800.0f, 147.5f ) == tf_nav::kTakeoffProbe && tf_nav::TakeoffProbeDistance( 0.0f, false, 800.0f, 147.5f ) == tf_nav::kTakeoffProbe, "takeoff distance: no rise needed -> the 20 u probe" );
	Check( tf_nav::TakeoffProbeDistance( 41.0f, false, 400.0f, 147.5f ) < d41 && tf_nav::TakeoffProbeDistance( 500.0f, false, 800.0f, 147.5f ) <= 72.0f, "takeoff distance: lower gravity needs less run-up, the distance is capped at 72 u" );
}

void TestUnstuckLadder( void )
{
	// bot-stuck-crouch-jump: what a stuck bot tries, in order, before the link is given up
	UnstuckNudge n;
	Check( kUnstuckSteps == 3, "unstuck: three nudges before the link is avoided" );
	Check( UnstuckNudgeFor( 0, 1.0f, n ) && n.jump && !n.airDuck && !n.duck && n.strafe == 1.0f && n.seconds > 0.0f, "unstuck: nudge 1 = jump and strafe (the side given)" );
	Check( UnstuckNudgeFor( 0, -1.0f, n ) && n.jump && n.strafe == -1.0f, "unstuck: nudge 1 strafes to the other side when it is given the other side" );
	Check( UnstuckNudgeFor( 1, 1.0f, n ) && n.jump && n.airDuck && !n.duck && n.strafe == -1.0f && n.seconds >= 0.8f, "unstuck: nudge 2 = crouch-jump (duck in the air) with the opposite strafe, long enough for the whole jump" );
	Check( UnstuckNudgeFor( 1, -1.0f, n ) && n.strafe == 1.0f, "unstuck: nudge 2 strafes opposite to nudge 1 on either side" );
	Check( UnstuckNudgeFor( 2, 1.0f, n ) && !n.jump && !n.airDuck && n.duck && n.strafe == 0.0f && n.seconds > 0.0f, "unstuck: nudge 3 = a crouched walk straight on" );
	Check( !UnstuckNudgeFor( 3, 1.0f, n ) && !UnstuckNudgeFor( -1, 1.0f, n ) && !UnstuckNudgeFor( 99, 1.0f, n ), "unstuck: past the last nudge (or a bad step) the link is given up" );
	Check( UnstuckNudgeFor( 0, 0.0f, n ) && n.strafe == 1.0f, "unstuck: a zero side counts as +1" );
	Check( UnstuckStepAfter( 0, 0.0f, 100.0f ) == 0 && UnstuckStepAfter( 1, 10.0f, 12.0f ) == 1 && UnstuckStepAfter( 2, 10.0f, 12.0f ) == 2, "unstuck: a stuck soon after the last nudge goes on with the ladder" );
	Check( UnstuckStepAfter( 2, 10.0f, 14.0f ) == 2 && UnstuckStepAfter( 2, 10.0f, 14.5f ) == 0 && UnstuckStepAfter( 1, 10.0f, 30.0f ) == 0, "unstuck: more than 4 s after the last nudge it is a new stuck (the ladder starts again)" );
	Check( UnstuckStepAfter( -3, 0.0f, 1.0f ) == 0, "unstuck: a bad step restarts the ladder" );
	// the crouch-jump the nudge makes: jump from the ground, duck only in the air (the same buttons as a crouch-jump link)
	Check( ButtonsFor( 7, true, false, false, false, false ) == kBtnJump && ButtonsFor( 7, false, false, false, false, false ) == kBtnDuck, "unstuck: a crouch-jump presses jump on the ground and duck in the air" );
}

void TestReplanRule( void )
{
	// bot-roam-loop-fix: no search for the node the bot stands on, no tight re-plan of one goal
	Check( PlanForWalk( 191, 191, -1, 0.0f, 10.0f ) == WalkPlan::Straight, "replan: a goal that is the node under the bot is not searched (straight at the point)" );
	Check( PlanForWalk( 191, 191, 191, 9.99f, 10.0f ) == WalkPlan::Straight, "replan: same node, just searched: still straight" );
	Check( PlanForWalk( 190, 191, -1, 0.0f, 10.0f ) == WalkPlan::Search, "replan: another node, never searched: search" );
	Check( PlanForWalk( 190, 191, 255, 9.9f, 10.0f ) == WalkPlan::Search, "replan: another node, the last search was for another goal: search" );
	Check( PlanForWalk( 190, 191, 191, 9.8f, 10.0f ) == WalkPlan::Straight, "replan: the same goal searched 0.2 s ago: no second search yet" );
	Check( PlanForWalk( 190, 191, 191, 10.0f - kMinReplanS, 10.0f ) == WalkPlan::Search && PlanForWalk( 190, 191, 191, 9.0f, 10.0f ) == WalkPlan::Search, "replan: the same goal is searched again once kMinReplanS (0.5 s) has passed" );
	Check( PlanForWalk( 190, 191, 191, 11.0f, 10.0f ) == WalkPlan::Search, "replan: a clock that went back (new map) never blocks a search" );
	Check( PlanForWalk( -1, 191, -1, 0.0f, 10.0f ) == WalkPlan::Search && PlanForWalk( -1, -1, -1, 0.0f, 10.0f ) == WalkPlan::Search, "replan: no node under the bot, or no goal node: left to the search (it reports the failure)" );
	// the minimum interval bounds a loop: a bot that asks every frame (60 Hz) for 10 s searches at most 21 times
	int searches = 0, lastGoal = -1;
	float lastAt = -100.0f;
	for( int i = 0; i < 600; i++ )
	{
		const float now = i / 60.0f;
		if( PlanForWalk( 190, 191, lastGoal, lastAt, now ) == WalkPlan::Search )
		{
			searches++;
			lastGoal = 191;
			lastAt = now;
		}
	}
	Check( searches <= 21 && searches >= 19, "replan: asking every frame for 10 s searches about twice a second at most" );
	Check( RoamGoalOk( 5, 4 ) && !RoamGoalOk( 5, 5 ) && !RoamGoalOk( -1, 5 ) && RoamGoalOk( 0, -1 ), "replan: a roam goal is a node, never the one under the bot" );
	// the pick itself never returns the current node, also when it is the only node (a crowded corner)
	RoamCandidate one[1] = { { 191, 0.0f, false, false } };
	Check( PickRoamNode( one, 1, 191, Personality::Normal, 0.5f ) == -1, "replan: the only node is the current one: no roam goal (not the current node)" );
	RoamCandidate two[2] = { { 191, 0.0f, false, false }, { 255, 80.0f, false, false } };
	bool never = true;
	for( int i = 0; i < 100; i++ )
		never = never && PickRoamNode( two, 2, 191, Personality::Normal, i / 100.0f ) == 255 && PickRoamNode( two, 2, 255, Personality::Rusher, i / 100.0f ) == 191;
	Check( never, "replan: two nodes close together: the roam goal is the other one, whatever the roll or personality" );
}

void TestClimbRule( void )
{
	namespace tc = tf_bot_climb;
	using tc::ClimbKind;
	// ClimbFor: the last leg up a ledge
	Check( tc::ClimbFor( 100.0f, 10.0f ) == ClimbKind::None && tc::ClimbFor( 100.0f, 19.9f ) == ClimbKind::None && tc::ClimbFor( 100.0f, -50.0f ) == ClimbKind::None, "climb: a step (under 20 u) or lower ground is no climb" );
	Check( tc::ClimbFor( 100.0f, tc::kClimbMinU ) == ClimbKind::Jump && tc::ClimbFor( 100.0f, 41.0f ) == ClimbKind::Jump, "climb: 20 to 41 u up is a standing jump" );
	Check( tc::ClimbFor( 100.0f, 41.1f ) == ClimbKind::CrouchJump && tc::ClimbFor( 100.0f, 62.0f ) == ClimbKind::CrouchJump && tc::ClimbFor( 100.0f, 66.0f ) == ClimbKind::CrouchJump, "climb: 41 to 66 u up is a crouch-jump (the crouch jump reaches 62, a rounded height is tried)" );
	Check( tc::ClimbFor( 100.0f, 66.1f ) == ClimbKind::TooHigh && tc::ClimbFor( 100.0f, 400.0f ) == ClimbKind::TooHigh, "climb: above 66 u it is out of reach" );
	Check( tc::ClimbFor( tc::kClimbFlatU, 40.0f ) == ClimbKind::Jump && tc::ClimbFor( tc::kClimbFlatU + 0.1f, 40.0f ) == ClimbKind::None && tc::ClimbFor( tc::kClimbFlatU + 0.1f, 500.0f ) == ClimbKind::None, "climb: the last leg starts within 6 m across, not farther" );
	Check( tc::ClimbFor( NAN, 40.0f ) == ClimbKind::None && tc::ClimbFor( 100.0f, NAN ) == ClimbKind::None && tc::ClimbFor( -1.0f, 40.0f ) == ClimbKind::None, "climb: NaN or a negative distance is no climb" );
	Check( !strcmp( tc::ClimbKindName( ClimbKind::None ), "none" ) && !strcmp( tc::ClimbKindName( ClimbKind::Jump ), "jump" ) && !strcmp( tc::ClimbKindName( ClimbKind::CrouchJump ), "crouch-jump" )
		&& !strcmp( tc::ClimbKindName( ClimbKind::TooHigh ), "too-high" ) && !strcmp( tc::ClimbKindName( (ClimbKind)9 ), "?" ), "climb: the kind names" );
	// ChaseDirectOk: the straight chase is for a target about level
	Check( tc::ChaseDirectOk( 0.0f ) && tc::ChaseDirectOk( 24.0f ) && tc::ChaseDirectOk( -100.0f ) && tc::ChaseDirectOk( 8.0f ), "climb: a target level, a step up or up to 100 u down is chased straight" );
	Check( !tc::ChaseDirectOk( 24.1f ) && !tc::ChaseDirectOk( 64.0f ) && !tc::ChaseDirectOk( 160.0f ) && !tc::ChaseDirectOk( -100.1f ) && !tc::ChaseDirectOk( NAN ), "climb: a target on a crate (64 u), a balcony (160 u), far below or NaN is not chased straight" );
	// PickApproachNode: the goal node of the walk
	const tc::NodeCand low[3] = { { 100.0f, -150.0f, 250.0f, true }, { 400.0f, 100.0f, 410.0f, true }, { 600.0f, 90.0f, 620.0f, false } };
	Check( tc::PickApproachNode( low, 3, 160.0f ) == 1, "approach: the nearest walkable node is far below the target (310 u): the walkable node within the climb reach wins" );
	Check( tc::PickApproachNode( low, 3, 0.0f ) == 0, "approach: a target at ground level takes the nearest walkable node" );
	const tc::NodeCand near1[2] = { { 100.0f, 20.0f, 110.0f, true }, { 400.0f, 100.0f, 410.0f, true } };
	Check( tc::PickApproachNode( near1, 2, 60.0f ) == 0, "approach: the nearest node is within the climb reach below the target (40 u): it stays the goal" );
	const tc::NodeCand island[2] = { { 50.0f, 160.0f, 50.0f, false }, { 700.0f, -150.0f, 720.0f, true } };
	Check( tc::PickApproachNode( island, 2, 160.0f ) == 1, "approach: the island node by the target is not walkable: the walkable node (the only one) is taken though it is low" );
	const tc::NodeCand none[2] = { { 50.0f, 160.0f, 50.0f, false }, { 70.0f, 160.0f, 70.0f, false } };
	Check( tc::PickApproachNode( none, 2, 160.0f ) == -1 && tc::PickApproachNode( nullptr, 2, 0.0f ) == -1 && tc::PickApproachNode( low, 0, 0.0f ) == -1 && tc::PickApproachNode( low, 3, NAN ) == -1, "approach: no walkable node, no list, no count or a NaN height: -1" );
	const tc::NodeCand nanc[2] = { { 10.0f, 0.0f, NAN, true }, { 300.0f, -20.0f, 300.0f, true } };
	Check( tc::PickApproachNode( nanc, 2, 0.0f ) == 1, "approach: a node with a NaN distance is skipped" );
	// PickLedge: the next ledge toward a target out of reach
	const tc::LedgeCand lg[4] = { { 36.0f, 150.0f, true }, { 55.0f, 120.0f, true }, { 30.0f, 100.0f, false }, { 10.0f, 80.0f, true } };
	Check( tc::PickLedge( lg, 4, 200.0f ) == 1, "ledge: the clear ledge of 20 to 62 u that brings the chaser nearest the target wins (the blocked one and the 10 u step are skipped)" );
	Check( tc::PickLedge( lg, 1, 157.9f ) == -1 && tc::PickLedge( lg, 1, 158.0f ) == 0 && tc::PickLedge( lg + 1, 1, 127.9f ) == -1 && tc::PickLedge( lg + 1, 1, 128.0f ) == 0, "ledge: it must bring the chaser kLedgeGainU (8 u) nearer: 150 u from 157.9 is too little, from 158 enough; 120 from 127.9 / 128" );
	const tc::LedgeCand tall[2] = { { 62.0f, 50.0f, true }, { 62.1f, 40.0f, true } };
	Check( tc::PickLedge( tall, 2, 300.0f ) == 0, "ledge: a ledge of 62 u is climbable, 62.1 u is not" );
	const tc::LedgeCand edge[2] = { { 20.0f, 50.0f, true }, { 19.9f, 40.0f, true } };
	Check( tc::PickLedge( edge, 2, 300.0f ) == 0, "ledge: 20 u is the lowest ledge, 19.9 u is a step" );
	const tc::LedgeCand nanl[2] = { { NAN, 10.0f, true }, { 40.0f, NAN, true } };
	Check( tc::PickLedge( nanl, 2, 300.0f ) == -1 && tc::PickLedge( lg, 4, NAN ) == -1 && tc::PickLedge( nullptr, 4, 100.0f ) == -1 && tc::PickLedge( lg, 0, 100.0f ) == -1, "ledge: NaN entries are skipped; a NaN own distance, no list or no count -> -1" );
	const tc::LedgeCand tie[2] = { { 40.0f, 90.0f, true }, { 45.0f, 90.0f, true } };
	Check( tc::PickLedge( tie, 2, 300.0f ) == 0, "ledge: a tie keeps the first" );
	const tc::NodeCand above[2] = { { 50.0f, 200.0f, 60.0f, true }, { 300.0f, 160.0f, 300.0f, true } };
	Check( tc::PickApproachNode( above, 2, 160.0f ) == 0, "approach: a node above the target (40 u) counts as within the window when it is the nearest" );
}

void TestBotNavStatus( void )
{
	using tf_bot::NavStatus;
	Check( NavStatusFor( true, false ) == NavStatus::Ready && NavStatusFor( true, true ) == NavStatus::Ready, "navstatus: a loaded graph is Ready, building or not" );
	Check( NavStatusFor( false, true ) == NavStatus::Building, "navstatus: not loaded and building -> Building" );
	Check( NavStatusFor( false, false ) == NavStatus::None, "navstatus: neither -> None" );
	Check( !strcmp( NavStatusName( NavStatus::Ready ), "ready" ) && !strcmp( NavStatusName( NavStatus::Building ), "building" )
		&& !strcmp( NavStatusName( NavStatus::None ), "none" ) && !strcmp( NavStatusName( (NavStatus)9 ), "" ), "navstatus: names, out of range -> empty" );
}

void TestBotFollowCheck( void )
{
	Check( FollowCheck( true, true, 300.0f, true, true, false ) == FollowEnd::None, "follow check: all fine -> none" );
	Check( FollowCheck( false, true, 300.0f, true, true, false ) == FollowEnd::Dead, "follow check: the holder died" );
	Check( FollowCheck( true, false, 300.0f, true, true, false ) == FollowEnd::NoShield, "follow check: the shield was dropped" );
	Check( FollowCheck( true, true, 1200.0f, true, true, false ) == FollowEnd::None && FollowCheck( true, true, 1201.0f, true, true, false ) == FollowEnd::Far, "follow check: far from 1201 u" );
	Check( FollowCheck( true, true, 300.0f, false, true, false ) == FollowEnd::Far, "follow check: unreachable is far" );
	Check( FollowCheck( true, true, NAN, true, true, false ) == FollowEnd::Far, "follow check: a NaN distance is far" );
	Check( FollowCheck( true, true, 300.0f, true, true, true ) == FollowEnd::Mission, "follow check: a mission task ends it" );
	Check( FollowCheck( true, true, 300.0f, true, false, false ) == FollowEnd::Inactive, "follow check: following not active" );
	Check( FollowCheck( false, false, 5000.0f, false, false, true ) == FollowEnd::Dead, "follow check: the first match wins (dead before the rest)" );
	Check( !strcmp( FollowEndName( FollowEnd::None ), "none" ) && !strcmp( FollowEndName( FollowEnd::Dead ), "dead" ) && !strcmp( FollowEndName( FollowEnd::NoShield ), "no-shield" )
		&& !strcmp( FollowEndName( FollowEnd::Far ), "far" ) && !strcmp( FollowEndName( FollowEnd::Inactive ), "inactive" ) && !strcmp( FollowEndName( FollowEnd::Mission ), "mission" )
		&& !strcmp( FollowEndName( FollowEnd::HolderLeft ), "holder-left" ), "follow check: the end names" );
}

void TestBotFollowFlip( void )
{
	Check( !ShouldFlipSide( 0.2f, 99.0f ), "follow flip: held 0.2 s -> no" );
	Check( ShouldFlipSide( 0.3f, 99.0f ), "follow flip: held 0.3 s -> yes" );
	Check( !ShouldFlipSide( 0.5f, 0.5f ), "follow flip: a flip 0.5 s ago -> no" );
	Check( ShouldFlipSide( 0.5f, 1.0f ), "follow flip: a flip 1.0 s ago -> yes" );
	Check( TaskStack::DefaultDesire( TaskId::FollowShield ) == 65.0f && TaskStack::DefaultDesire( TaskId::FollowShield ) > TaskStack::DefaultDesire( TaskId::HuntEnemy )
		&& TaskStack::DefaultDesire( TaskId::FollowShield ) < TaskStack::DefaultDesire( TaskId::FightEnemy ), "follow task: desire 65, above a hunt (60), below a fight (85)" );
}

void TestBotSpacingExempt( void )
{
	Mate m[2];
	m[0] = MateAt( 0.0f, 100.0f, 3, true );		// the holder (exempt)
	m[1] = MateAt( 0.0f, 120.0f, 4 );		// another mate (still counted)
	Check( NearestTooClose( Vec3{ 0, 0, 0 }, 157.0f, m, 2 ) == 1, "spacing exempt: the holder is skipped, another mate still counts" );
	float waited[2] = { 0.0f, 0.0f };
	SpacingWalkIn in = { Vec3{ 0, 0, 0 }, 0.0f, 5, 157.0f, m, 1, waited, false };
	m[0] = MateAt( 56.0f, 24.0f, 3, true );		// the follower's own slot spot
	SpacingWalkOut o = SpacingWalk( in );
	Check( !o.waitFwd && o.lateral == 0.0f, "spacing exempt: the exempt holder 56 u ahead makes the bot neither wait nor step aside" );
	m[0] = MateAt( 56.0f, 24.0f, 3, false );
	o = SpacingWalk( in );
	Check( o.waitFwd || o.lateral != 0.0f, "spacing exempt: the same mate not exempt does" );
}

// P15by.1 (D16, D17): a heard shot (a Radar entry) is kept against the Server note of every tick for 3 s
void TestShotNewsMemory( void )
{
	Memory m;
	m.Reset();
	m.Note( 5, KnowSource::Radar, V( 7, 0, 0 ), 10.0f );
	m.Note( 5, KnowSource::Server, V( 1, 0, 0 ), 10.1f );
	m.Note( 5, KnowSource::Server, V( 2, 0, 0 ), 12.9f );
	m.Note( 5, KnowSource::Server, V( 3, 0, 0 ), 13.0f );
	const Entry *e = m.LastKnown( 5 );
	Check( e && e->src == KnowSource::Radar && e->pos.x == 7.0f && m.Count() == 1, "shot news: Server notes at +0.1, +2.9 and +3.0 s keep the Radar entry and its position" );
	m.Note( 5, KnowSource::Server, V( 4, 0, 0 ), 13.01f );
	e = m.LastKnown( 5 );
	Check( e && e->src == KnowSource::Server && e->pos.x == 4.0f, "shot news: a Server note at +3.01 s replaces it" );
	Memory a;
	a.Reset();
	a.Note( 5, KnowSource::Radar, V( 7, 0, 0 ), 10.0f );
	Check( !a.CanAimAt( 5, 10.1f, 0.0f ) && !a.CanAimAt( 5, 10.0f, 0.0f ), "shot news: a Radar entry is never aimed at" );
	a.Note( 5, KnowSource::Seen, V( 8, 0, 0 ), 10.2f );
	e = a.LastKnown( 5 );
	Check( e && e->src == KnowSource::Seen && e->pos.x == 8.0f, "shot news: a fresh Seen note still replaces the Radar entry" );
	Memory b;
	b.Reset();
	b.Note( 5, KnowSource::Radar, V( 7, 0, 0 ), 10.0f );
	b.Note( 5, KnowSource::Radar, V( 9, 0, 0 ), 11.0f );
	b.Note( 5, KnowSource::Server, V( 1, 0, 0 ), 13.5f );
	e = b.LastKnown( 5 );
	Check( e && e->src == KnowSource::Radar && e->pos.x == 9.0f && e->time == 11.0f, "shot news: a second Radar note (a new shot) moves the position and restarts the 3 s" );
}

void TestFreshShotNews( void )
{
	Memory m;
	m.Reset();
	Check( FreshShotNews( m, 10.0f, 0.0f ) == nullptr, "fresh shot news: none in an empty memory" );
	m.Note( 1, KnowSource::Server, V( 1, 0, 0 ), 10.0f );
	m.Note( 2, KnowSource::Heard, V( 2, 0, 0 ), 10.0f );
	m.Note( 3, KnowSource::Seen, V( 3, 0, 0 ), 10.0f );
	Check( FreshShotNews( m, 10.0f, 0.0f ) == nullptr, "fresh shot news: none with only Server, Heard and Seen entries" );
	m.Note( 4, KnowSource::Radar, V( 4, 0, 0 ), 9.0f );
	m.Note( 5, KnowSource::Radar, V( 5, 0, 0 ), 9.5f );
	const Entry *e = FreshShotNews( m, 10.0f, 0.0f );
	Check( e && e->ent == 5, "fresh shot news: with two Radar entries the newest" );
	Check( FreshShotNews( m, 12.5f, 0.0f ) && FreshShotNews( m, 12.5f, 0.0f )->ent == 5, "fresh shot news: the newest is still fresh at +3.0 s" );
	Check( FreshShotNews( m, 12.51f, 0.0f ) == nullptr, "fresh shot news: none when the newest is 3.01 s old" );
	Check( FreshShotNews( m, 10.0f, 9.5f ) == nullptr && FreshShotNews( m, 10.0f, 9.7f ) == nullptr, "fresh shot news: none when its time is not newer than after (equal included)" );
	e = FreshShotNews( m, 10.0f, 9.2f );
	Check( e && e->ent == 5, "fresh shot news: an entry newer than after is returned" );
}

// ---- P15cf.1: the dropped C4 ----
void TestDropGuardCount( void )
{
	Check( DropGuardCount( 1, 1 ) == 1, "drop guard count: 1 Special Force player, 1 bot -> 1" );
	Check( DropGuardCount( 3, 3 ) == 1, "drop guard count: a team of 3 sends 1" );
	Check( DropGuardCount( 4, 4 ) == 2, "drop guard count: a team of 4 sends 2" );
	Check( DropGuardCount( 8, 1 ) == 1, "drop guard count: the living bots cap it (8 players, 1 bot -> 1)" );
	Check( DropGuardCount( 5, 0 ) == 0, "drop guard count: no bot -> 0" );
	Check( DropGuardCount( 0, 2 ) == 0 && DropGuardCount( -1, 2 ) == 0 && DropGuardCount( 4, -3 ) == 0, "drop guard count: no players or a negative number -> 0" );
	Check( DropGuardCount( 3, 2 ) == 1 && DropGuardCount( 4, 2 ) == 2 && DropGuardCount( 2, 5 ) == 1 && DropGuardCount( 32, 31 ) == 2, "drop guard count: the 3 / 4 edge and a big team" );
}

// ---- P15cf.4: bots fight by the weapon they hold ----
void TestRangeBands( void )
{
	const float m = kUnitsPerMeter;
	Check( BandFor( 7.9f * m, Band::None ) == Band::Close && BandFor( 8.0f * m, Band::None ) == Band::Medium, "range bands: 7.9 m close, 8.0 m medium (no previous band)" );
	Check( BandFor( 30.0f * m, Band::None ) == Band::Medium && BandFor( 30.1f * m, Band::None ) == Band::Long, "range bands: 30.0 m medium, 30.1 m long (no previous band)" );
	Check( BandFor( 0.0f, Band::None ) == Band::Close, "range bands: 0 m close" );
	Check( BandFor( 8.4f * m, Band::Close ) == Band::Close && BandFor( 8.5f * m, Band::Close ) == Band::Medium, "range bands: from close the band moves out only at 8.5 m" );
	Check( BandFor( 7.6f * m, Band::Medium ) == Band::Medium && BandFor( 7.4f * m, Band::Medium ) == Band::Close, "range bands: from medium the band moves in only below 7.5 m" );
	Check( BandFor( 30.4f * m, Band::Medium ) == Band::Medium && BandFor( 30.5f * m, Band::Medium ) == Band::Long, "range bands: from medium the band moves out only at 30.5 m" );
	Check( BandFor( 29.6f * m, Band::Long ) == Band::Long && BandFor( 29.4f * m, Band::Long ) == Band::Medium, "range bands: from long the band moves in only below 29.5 m" );
	Check( BandFor( 50.0f * m, Band::Close ) == Band::Long && BandFor( 2.0f * m, Band::Long ) == Band::Close, "range bands: a jump across the medium band lands on the far band" );
	Check( BandFor( NAN, Band::Medium ) == Band::Medium && BandFor( NAN, Band::None ) == Band::Close && BandFor( -5.0f, Band::Long ) == Band::Long, "range bands: NaN or negative keeps the previous band (none -> close)" );
	Check( !strcmp( BandName( Band::Close ), "close" ) && !strcmp( BandName( Band::Medium ), "medium" ) && !strcmp( BandName( Band::Long ), "long" ) && !strcmp( BandName( Band::None ), "none" ), "range bands: the names" );
}

void TestWeaponKinds( void )
{
	using tf_weapon_registry::WeaponClass;
	bool all = true;
	int shotguns = 0, smgs = 0, rifles = 0, marksmen = 0, snipers = 0, pistols = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const WeaponKind k = KindOf( (int)e.weaponClass );
		const WeaponKind want = e.weaponClass == WeaponClass::Pistol ? WeaponKind::Pistol : e.weaponClass == WeaponClass::Shotgun ? WeaponKind::Shotgun
			: e.weaponClass == WeaponClass::SubmachineGun ? WeaponKind::Smg : e.weaponClass == WeaponClass::Rifle ? WeaponKind::Rifle
			: e.weaponClass == WeaponClass::MarksmanRifle ? WeaponKind::Marksman : e.weaponClass == WeaponClass::SniperRifle ? WeaponKind::Sniper : WeaponKind::Other;
		if( k != want )
			all = false;
		shotguns += k == WeaponKind::Shotgun; smgs += k == WeaponKind::Smg; rifles += k == WeaponKind::Rifle; marksmen += k == WeaponKind::Marksman; snipers += k == WeaponKind::Sniper; pistols += k == WeaponKind::Pistol;
	}
	Check( all, "weapon kinds: every registry row maps to its kind" );
	auto kindOf = []( const char *code ) { const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code ); return e ? KindOf( (int)e->weaponClass ) : WeaponKind::Other; };
	Check( kindOf( "awp" ) == WeaponKind::Sniper && kindOf( "scout" ) == WeaponKind::Sniper && kindOf( "ar-10" ) == WeaponKind::Sniper && kindOf( "dragunov" ) == WeaponKind::Sniper, "weapon kinds: AWP, Scout, AR-10, Dragunov are snipers" );
	Check( kindOf( "aug-a3" ) == WeaponKind::Marksman, "weapon kinds: the AUG A3 is a marksman rifle" );
	Check( kindOf( "mp5-navy" ) == WeaponKind::Smg && kindOf( "mp-7" ) == WeaponKind::Smg && kindOf( "p-90" ) == WeaponKind::Smg && kindOf( "ump-45" ) == WeaponKind::Smg && kindOf( "mac-10" ) == WeaponKind::Smg, "weapon kinds: the five SMGs" );
	Check( kindOf( "m-3" ) == WeaponKind::Shotgun && kindOf( "xm-1014" ) == WeaponKind::Shotgun, "weapon kinds: M3 and XM1014 are shotguns" );
	Check( kindOf( "ak-47" ) == WeaponKind::Rifle && kindOf( "m4a1" ) == WeaponKind::Rifle && kindOf( "famas-g2" ) == WeaponKind::Rifle && kindOf( "galil" ) == WeaponKind::Rifle && kindOf( "sg-552" ) == WeaponKind::Rifle, "weapon kinds: the assault rifles" );
	Check( kindOf( "hk-usp" ) == WeaponKind::Pistol && kindOf( "tmp" ) == WeaponKind::Pistol && kindOf( "serbu-shorty" ) == WeaponKind::Pistol, "weapon kinds: pistols, the TMP and the Serbu are pistols" );
	Check( kindOf( "knife" ) == WeaponKind::Other && kindOf( "ballistic-shield" ) == WeaponKind::Other && KindOf( 7 ) == WeaponKind::Other && KindOf( 6 ) == WeaponKind::Other && KindOf( -1 ) == WeaponKind::Other, "weapon kinds: knife, shield, grenade, C4 and no weapon are other" );
	Check( shotguns >= 2 && smgs >= 5 && rifles >= 5 && marksmen >= 1 && snipers >= 4 && pistols >= 1, "weapon kinds: the registry holds every kind" );
}

void TestWantedMode( void )
{
	using namespace tf_trigger;
	const int famas = kSemi | kFullAuto | kBurst, m4 = kSemi | kFullAuto;
	Check( WantedMode( WeaponKind::Rifle, Band::Close, famas, 0.1f ).mode == kFullAuto && WantedMode( WeaponKind::Rifle, Band::Medium, famas, 0.1f ).mode == kBurst && WantedMode( WeaponKind::Rifle, Band::Long, famas, 0.1f ).mode == kBurst, "wanted mode: FAMAS close auto, medium and long burst" );
	Check( WantedMode( WeaponKind::Rifle, Band::Medium, m4, 0.1f ).mode == kSemi && WantedMode( WeaponKind::Rifle, Band::Close, m4, 0.1f ).mode == kFullAuto && WantedMode( WeaponKind::Rifle, Band::Long, m4, 0.9f ).mode == kSemi, "wanted mode: M4A1 close auto, medium and long semi" );
	const ModeWant a2 = WantedMode( WeaponKind::Rifle, Band::Medium, kFullAuto, 0.2f ), a3 = WantedMode( WeaponKind::Rifle, Band::Long, kFullAuto, 0.7f ), ac = WantedMode( WeaponKind::Rifle, Band::Close, kFullAuto, 0.2f );
	Check( a2.mode == kFullAuto && a2.shortBurst == 2 && a3.mode == kFullAuto && a3.shortBurst == 3, "wanted mode: an auto-only rifle at medium and long fires short bursts of 2 (roll 0.2) or 3 (roll 0.7)" );
	Check( ac.mode == kFullAuto && ac.shortBurst == 0, "wanted mode: an auto-only rifle at close range fires auto with no short burst" );
	Check( WantedMode( WeaponKind::Rifle, Band::Close, kSemi, 0.5f ).mode == kSemi && WantedMode( WeaponKind::Rifle, Band::Medium, kSemi, 0.5f ).mode == kSemi, "wanted mode: a semi-only rifle never asks for an unsupported mode" );
	Check( WantedMode( WeaponKind::Rifle, Band::Medium, famas, NAN ).mode == kBurst && WantedMode( WeaponKind::Rifle, Band::Medium, kFullAuto, NAN ).shortBurst == 3, "wanted mode: a NaN roll gives 3 rounds" );
	Check( WantedMode( WeaponKind::Smg, Band::Medium, famas, 0.1f ).mode == 0 && WantedMode( WeaponKind::Pistol, Band::Close, m4, 0.1f ).mode == 0 && WantedMode( WeaponKind::Shotgun, Band::Close, m4, 0.1f ).mode == 0 && WantedMode( WeaponKind::Sniper, Band::Medium, m4, 0.1f ).mode == 0 && WantedMode( WeaponKind::Other, Band::Medium, m4, 0.1f ).mode == 0, "wanted mode: SMG, pistol, shotgun, sniper and other leave the mode as it is" );
	Check( WantedMode( WeaponKind::Marksman, Band::Medium, m4, 0.1f ).mode == kSemi && WantedMode( WeaponKind::Marksman, Band::Close, m4, 0.1f ).mode == kFullAuto, "wanted mode: AUG medium semi, close auto" );
	Check( WantedMode( WeaponKind::Rifle, Band::None, m4, 0.1f ).mode == 0 && WantedMode( WeaponKind::Rifle, Band::Close, 0, 0.1f ).mode == 0, "wanted mode: no band or no supported mode asks nothing" );
}

void TestZoomWant( void )
{
	Check( ZoomWant( WeaponKind::Sniper, Band::Close ) == 0 && ZoomWant( WeaponKind::Sniper, Band::Medium ) == 1 && ZoomWant( WeaponKind::Sniper, Band::Long ) == 1, "zoom want: a sniper rifle unzoomed close, zoomed medium and long" );
	Check( ZoomWant( WeaponKind::Marksman, Band::Close ) == 0 && ZoomWant( WeaponKind::Marksman, Band::Medium ) == 1 && ZoomWant( WeaponKind::Marksman, Band::Long ) == 1, "zoom want: a marksman rifle unzoomed close, zoomed medium and long" );
	Check( ZoomWant( WeaponKind::Rifle, Band::Medium ) == -1 && ZoomWant( WeaponKind::Pistol, Band::Close ) == -1 && ZoomWant( WeaponKind::Sniper, Band::None ) == -1, "zoom want: other kinds and no band keep the old rule (-1)" );
	FireInput in = {};
	in.canAim = true; in.inCone = true; in.semi = true; in.scoped = true; in.zoomed = false; in.dist = 400.0f; in.weaponAccuracy = 100.0f; in.zoomWant = 1;
	FireOutput o = DecideFire( in );
	Check( o.attack2 && !o.attack, "zoom want: zoom 1 at 400 u unzoomed -> zoom first, no shot" );
	in.zoomed = true; in.dist = 1500.0f; in.zoomWant = 0;
	o = DecideFire( in );
	Check( o.attack2 && o.attack, "zoom want: zoom 0 at 1500 u zoomed -> unzoom and fire" );
	in.zoomed = false; in.dist = 400.0f; in.zoomWant = 0;
	o = DecideFire( in );
	Check( !o.attack2 && o.attack, "zoom want: zoom 0 unzoomed -> fires from the hip" );
	in.zoomed = true; in.zoomWant = 1;
	o = DecideFire( in );
	Check( !o.attack2 && o.attack, "zoom want: zoom 1 zoomed -> fires scoped" );
	in.zoomWant = -1; in.dist = 900.0f; in.zoomed = false;
	o = DecideFire( in );
	Check( o.attack2 && !o.attack, "zoom want: -1 keeps the 800 u rule (900 u unzoomed -> zoom)" );
	in.dist = 700.0f; in.zoomed = true;
	o = DecideFire( in );
	Check( o.attack2, "zoom want: -1 keeps the 800 u rule (700 u zoomed -> unzoom)" );
}

void TestCloseIn( void )
{
	const float m = kUnitsPerMeter;
	Check( fabsf( CloseInTargetU( WeaponKind::Shotgun ) - 5.0f * m ) < 0.01f && fabsf( CloseInTargetU( WeaponKind::Smg ) - 10.0f * m ) < 0.01f, "close in: shotgun 5 m (197 u), SMG 10 m (394 u)" );
	Check( CloseInTargetU( WeaponKind::Rifle ) == 0.0f && CloseInTargetU( WeaponKind::Sniper ) == 0.0f && CloseInTargetU( WeaponKind::Pistol ) == 0.0f && CloseInTargetU( WeaponKind::Marksman ) == 0.0f && CloseInTargetU( WeaponKind::Other ) == 0.0f, "close in: rifle, sniper, marksman, pistol and other do not close in" );
	Check( ApproachFor( WeaponKind::Shotgun, 20.0f * m, false ) == Approach::Cover && ApproachFor( WeaponKind::Shotgun, 20.0f * m, true ) == Approach::Cover, "close in: a shotgun at 20 m hops cover to cover" );
	Check( ApproachFor( WeaponKind::Shotgun, 8.5f * m, false ) == Approach::Rush && ApproachFor( WeaponKind::Shotgun, 9.0f * m, true ) == Approach::Rush && ApproachFor( WeaponKind::Shotgun, 9.1f * m, true ) == Approach::Cover, "close in: a shotgun rushes within 9 m (target + 4 m)" );
	Check( ApproachFor( WeaponKind::Shotgun, 4.9f * m, false ) == Approach::Hold && ApproachFor( WeaponKind::Shotgun, 4.9f * m, true ) == Approach::Hold, "close in: a shotgun at 4.9 m holds" );
	Check( ApproachFor( WeaponKind::Shotgun, 6.9f * m, false ) == Approach::Hold && ApproachFor( WeaponKind::Shotgun, 7.1f * m, false ) == Approach::Rush, "close in: a holding shotgun resumes only past 7 m" );
	Check( ApproachFor( WeaponKind::Shotgun, 6.0f * m, true ) == Approach::Rush, "close in: a closing shotgun keeps going until 5 m" );
	Check( ApproachFor( WeaponKind::Smg, 13.0f * m, false ) == Approach::Rush && ApproachFor( WeaponKind::Smg, 15.0f * m, false ) == Approach::Cover && ApproachFor( WeaponKind::Smg, 30.0f * m, false ) == Approach::Cover && ApproachFor( WeaponKind::Smg, 9.0f * m, false ) == Approach::Hold, "close in: SMG 13 m rush, 15 m and 30 m cover, 9 m hold" );
	Check( ApproachFor( WeaponKind::Smg, 11.5f * m, false ) == Approach::Hold && ApproachFor( WeaponKind::Smg, 12.5f * m, false ) == Approach::Rush, "close in: a holding SMG resumes past 12 m" );
	Check( ApproachFor( WeaponKind::Rifle, 20.0f * m, false ) == Approach::None && ApproachFor( WeaponKind::Rifle, 2.0f * m, true ) == Approach::None && ApproachFor( WeaponKind::Shotgun, NAN, false ) == Approach::None, "close in: a rifle has no approach, a NaN distance none" );
	Check( !strcmp( ApproachName( Approach::Hold ), "hold" ) && !strcmp( ApproachName( Approach::Cover ), "cover" ) && !strcmp( ApproachName( Approach::Rush ), "rush" ), "close in: the names" );
}

void TestFireWhileClosing( void )
{
	const float m = kUnitsPerMeter;
	Check( FireWhileClosing( WeaponKind::Shotgun, 14.9f * m ) && !FireWhileClosing( WeaponKind::Shotgun, 15.1f * m ), "fire while closing: a shotgun fires within 15 m only" );
	Check( FireWhileClosing( WeaponKind::Smg, 29.9f * m ) && !FireWhileClosing( WeaponKind::Smg, 30.1f * m ), "fire while closing: an SMG fires within 30 m only" );
	Check( FireWhileClosing( WeaponKind::Rifle, 90.0f * m ) && FireWhileClosing( WeaponKind::Sniper, 90.0f * m ) && FireWhileClosing( WeaponKind::Pistol, 90.0f * m ) && FireWhileClosing( WeaponKind::Other, 90.0f * m ), "fire while closing: other kinds always" );
}

void TestThrowChance( void )
{
	Check( Near( ThrowMultiplier( Difficulty::Easy ), 1.0f ) && Near( ThrowMultiplier( Difficulty::Normal ), 1.0f ) && Near( ThrowMultiplier( Difficulty::Hard ), 1.5f ) && Near( ThrowMultiplier( Difficulty::Expert ), 2.0f ), "throw multiplier (P15cf.5): 1, 1, 1.5, 2" );
	Check( Near( ThrowMultiplier( (Difficulty)9 ), 1.0f ), "throw multiplier: an unknown difficulty reads 1" );
	Check( Near( ThrowChance( Difficulty::Easy ), 0.4f ) && Near( ThrowChance( Difficulty::Normal ), 0.75f ), "throw chance: easy and normal keep their willingness (0.4, 0.75)" );
	Check( Near( ThrowChance( Difficulty::Hard ), 1.0f ) && Near( ThrowChance( Difficulty::Expert ), 1.0f ), "throw chance: hard 0.75 x 1.5 and expert 0.75 x 2 are capped at 100 %" );
	for( int d = 0; d < 4; d++ )
		Check( ThrowChance( (Difficulty)d ) <= 1.0f && ThrowChance( (Difficulty)d ) > 0.0f, "throw chance: always in ( 0, 1 ]" );
	Check( Near( ThrowCooldownFor( Difficulty::Easy ), 8.0f ) && Near( ThrowCooldownFor( Difficulty::Normal ), 8.0f ) && Near( ThrowCooldownFor( Difficulty::Hard ), 5.333f, 0.01f ) && Near( ThrowCooldownFor( Difficulty::Expert ), 4.0f ), "throw cooldown: 8, 8, 5.33, 4 s" );
	Check( Near( EntryRollGapFor( Difficulty::Easy ), 4.0f ) && Near( EntryRollGapFor( Difficulty::Normal ), 4.0f ) && Near( EntryRollGapFor( Difficulty::Hard ), 2.667f, 0.01f ) && Near( EntryRollGapFor( Difficulty::Expert ), 2.0f ), "entry roll gap: 4, 4, 2.67, 2 s" );
	Check( kBotGrenadeCarry == 2, "the carry cap stays 2 grenades per bot" );
	Check( Near( ThrowWill( Difficulty::Hard ), 0.9f ) && Near( ThrowWill( Difficulty::Expert ), 1.0f ), "ThrowWill itself is unchanged" );
}

void TestCrouchToFire( void )
{
	CrouchIn in = {};
	in.d = Difficulty::Hard;
	in.band = Band::Medium;
	in.kind = WeaponKind::Rifle;
	in.approach = Approach::None;
	in.standingStill = true;
	in.firing = true;
	in.reloading = false;
	in.crouchLosClear = true;
	in.sinceOutmatched = 100.0f;
	Check( CrouchToFire( in ), "crouch: hard, medium, still, firing, line clear -> crouch" );
	CrouchIn x = in;
	x.d = Difficulty::Expert;
	Check( CrouchToFire( x ), "crouch: expert -> crouch" );
	x.band = Band::Long;
	Check( CrouchToFire( x ), "crouch: expert at long range -> crouch" );
	x = in; x.band = Band::Close;
	Check( !CrouchToFire( x ), "crouch: close band -> stand" );
	x.band = Band::None;
	Check( !CrouchToFire( x ), "crouch: no band -> stand" );
	x = in; x.d = Difficulty::Easy;
	Check( !CrouchToFire( x ), "crouch: easy -> unchanged (stand)" );
	x.d = Difficulty::Normal;
	Check( !CrouchToFire( x ), "crouch: normal -> unchanged (stand)" );
	x = in; x.kind = WeaponKind::Smg; x.approach = Approach::Cover;
	Check( !CrouchToFire( x ), "crouch: an SMG bot closing in (cover) -> stand" );
	x.approach = Approach::Rush;
	Check( !CrouchToFire( x ), "crouch: an SMG bot rushing -> stand" );
	x.approach = Approach::Hold;
	Check( CrouchToFire( x ), "crouch: an SMG bot holding at its distance -> crouch" );
	x = in; x.kind = WeaponKind::Other;
	Check( !CrouchToFire( x ), "crouch: a non-gun -> stand" );
	x = in; x.standingStill = false;
	Check( !CrouchToFire( x ), "crouch: moving -> stand" );
	x = in; x.reloading = true;
	Check( !CrouchToFire( x ), "crouch: reloading -> stand" );
	x = in; x.firing = false;
	Check( !CrouchToFire( x ), "crouch: not firing -> stand" );
	x = in; x.crouchLosClear = false;
	Check( !CrouchToFire( x ), "crouch: the crouched line is blocked -> fires standing" );
	x = in; x.sinceOutmatched = 3.9f;
	Check( !CrouchToFire( x ), "crouch: 3.9 s after an outmatched stand-up -> stand" );
	x.sinceOutmatched = 4.0f;
	Check( CrouchToFire( x ), "crouch: 4.0 s after an outmatched stand-up -> crouch again" );
}

void TestOutmatched( void )
{
	OutmatchIn in = { false, 100.0f, 3, 0 };
	Check( !Outmatched( in ), "outmatched: not hit by the target -> no" );
	in = { true, 48.0f, 3, 3 };
	Check( Outmatched( in ), "outmatched: the target's eye 48 u above -> yes" );
	in = { true, 47.0f, 2, 3 };
	Check( !Outmatched( in ), "outmatched: 47 u above, he is seen in full -> no" );
	in = { true, 47.0f, 2, 1 };
	Check( Outmatched( in ), "outmatched: 47 u above, 1 of his points seen, 2 of mine -> yes (he is in cover)" );
	in = { true, 0.0f, 3, 0 };
	Check( Outmatched( in ), "outmatched: none of his points seen, all of mine -> yes" );
	in = { true, 0.0f, 2, 2 };
	Check( !Outmatched( in ), "outmatched: 2 of his points seen -> no" );
	in = { true, 0.0f, 1, 1 };
	Check( !Outmatched( in ), "outmatched: only 1 of my points seen (I am in cover too) -> no" );
	Check( kHighGroundU == 48.0f && kCrouchRetryAfter == 4.0f && kCrouchLosRecheck == 0.5f, "outmatched: constants 48 u, 4 s, 0.5 s" );
}

void TestFetchGiveUp( void )
{
	Check( ShouldGiveUpFetch( true, 0.0f, 0.0f ) == FetchGiveUp::Unreachable && ShouldGiveUpFetch( true, 20.0f, 100.0f ) == FetchGiveUp::Unreachable, "fetch give-up: unreachable at any time" );
	Check( ShouldGiveUpFetch( false, 9.9f, 20.0f ) == FetchGiveUp::None, "fetch give-up: 9.9 s without progress -> none" );
	Check( ShouldGiveUpFetch( false, 10.0f, 20.0f ) == FetchGiveUp::NoProgress && ShouldGiveUpFetch( false, 30.0f, 20.0f ) == FetchGiveUp::NoProgress, "fetch give-up: 10 s without progress -> no-progress" );
	Check( ShouldGiveUpFetch( false, 1.0f, 44.9f ) == FetchGiveUp::None, "fetch give-up: 44.9 s since the drop -> none" );
	Check( ShouldGiveUpFetch( false, 1.0f, 45.0f ) == FetchGiveUp::TooLong && ShouldGiveUpFetch( false, 1.0f, 300.0f ) == FetchGiveUp::TooLong, "fetch give-up: 45 s since the drop -> too-long" );
	Check( ShouldGiveUpFetch( false, 10.0f, 45.0f ) == FetchGiveUp::NoProgress, "fetch give-up: both late -> no-progress is named first" );
	Check( ShouldGiveUpFetch( false, NAN, NAN ) == FetchGiveUp::None && ShouldGiveUpFetch( false, NAN, 1.0f ) == FetchGiveUp::None && ShouldGiveUpFetch( false, 1.0f, NAN ) == FetchGiveUp::None, "fetch give-up: NaN inputs never give up" );
	Check( !strcmp( FetchGiveUpName( FetchGiveUp::None ), "none" ) && !strcmp( FetchGiveUpName( FetchGiveUp::Unreachable ), "unreachable" ) && !strcmp( FetchGiveUpName( FetchGiveUp::NoProgress ), "no-progress" )
		&& !strcmp( FetchGiveUpName( FetchGiveUp::TooLong ), "too-long" ), "fetch give-up: the names" );
}

void TestPickNearest( void )
{
	bool used = true;
	const float d[3] = { 900.0f, 400.0f, 700.0f };
	Check( PickNearest( d, nullptr, 3, -1, 0.75f, used ) == 1 && !used, "pick nearest: the shortest path wins, no straight fallback" );
	Check( PickNearest( d, nullptr, 3, 2, 0.75f, used ) == 1, "pick nearest: a keeper 700 against 400 (400 < 525) is replaced" );
	const float d2[3] = { 900.0f, 600.0f, 700.0f };
	Check( PickNearest( d2, nullptr, 3, 2, 0.75f, used ) == 2, "pick nearest: a keeper 700 against 600 (600 >= 525) stays" );
	Check( PickNearest( d2, nullptr, 3, 0, 0.75f, used ) == 1, "pick nearest: a keeper 900 against 600 (600 < 675) is replaced" );
	Check( PickNearest( d2, nullptr, 3, 7, 0.75f, used ) == 1 && PickNearest( d2, nullptr, 3, -5, 0.75f, used ) == 1, "pick nearest: an out-of-range keeper is ignored" );
	const float none[3] = { -1.0f, -1.0f, -1.0f };
	const float s[3] = { 800.0f, 300.0f, 500.0f };
	used = false;
	Check( PickNearest( none, s, 3, -1, 0.75f, used ) == 1 && used, "pick nearest: no path anywhere -> the straight-line nearest, usedStraight" );
	used = false;
	Check( PickNearest( none, s, 3, 2, 0.75f, used ) == 1 && used, "pick nearest: the straight keeper 500 against 300 (300 < 375) is replaced" );
	const float s2[3] = { 800.0f, 400.0f, 500.0f };
	used = false;
	Check( PickNearest( none, s2, 3, 2, 0.75f, used ) == 2 && used, "pick nearest: the straight keeper 500 against 400 (400 >= 375) stays" );
	const float sn[3] = { NAN, 500.0f, NAN };
	used = false;
	Check( PickNearest( none, sn, 3, -1, 0.75f, used ) == 1 && used, "pick nearest: a NaN straight distance is ignored" );
	const float mixed[3] = { -1.0f, 900.0f, -1.0f };
	used = true;
	Check( PickNearest( mixed, s, 3, -1, 0.75f, used ) == 1 && !used, "pick nearest: one bot with a path beats the straight line of the others" );
	const float nan3[3] = { NAN, NAN, NAN };
	used = true;
	Check( PickNearest( nan3, nan3, 3, -1, 0.75f, used ) == -1 && !used, "pick nearest: all NaN -> -1" );
	Check( PickNearest( d, s, 0, -1, 0.75f, used ) == -1 && PickNearest( nullptr, s, 3, -1, 0.75f, used ) == -1 && PickNearest( none, nullptr, 3, -1, 0.75f, used ) == -1, "pick nearest: n 0, no array, no path and no straight -> -1" );
	Check( PickNearest( d, nullptr, 1, 0, 0.75f, used ) == 0, "pick nearest: one candidate" );
}

void TestGuardSpotScore( void )
{
	GuardSpotIn a = { false, true, 600.0f, false };
	Check( GuardSpotScore( a ) == kGuardNotCandidate, "guard spot: no line of sight is not a candidate" );
	GuardSpotIn cov = { true, true, 600.0f, false }, open = { true, false, 600.0f, false };
	Check( GuardSpotScore( cov ) > GuardSpotScore( open ) && Near( GuardSpotScore( cov ), 150.0f ) && Near( GuardSpotScore( open ), 50.0f ), "guard spot: cover beats no cover at the same distance (150 against 50 at 600 u)" );
	GuardSpotIn near300 = { true, false, 300.0f, false }, far1100 = { true, false, 1100.0f, false };
	Check( GuardSpotScore( open ) > GuardSpotScore( near300 ) && GuardSpotScore( open ) > GuardSpotScore( far1100 ) && Near( GuardSpotScore( near300 ), 25.0f ), "guard spot: 600 u beats 300 u and 1100 u" );
	GuardSpotIn out = { true, false, 1500.0f, false };
	Check( Near( GuardSpotScore( out ), 0.0f ), "guard spot: the distance term is clamped at 0 beyond 1200 u" );
	GuardSpotIn claimed = { true, true, 600.0f, true };
	Check( Near( GuardSpotScore( claimed ), -850.0f ) && GuardSpotScore( claimed ) < GuardSpotScore( open ), "guard spot: a spot a teammate holds costs 1000" );
	GuardSpotIn nan = { true, true, NAN, false };
	Check( Near( GuardSpotScore( nan ), 100.0f ), "guard spot: a NaN distance scores the cover only" );
}

void TestMissionDropEscort( void )
{
	TeamState t = Ts();
	t.c4Dropped = true;
	Order o = Decide( LiveFacts(), Rebel(), t, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Escort && o.task == TaskId::MoveToPosition && o.toBomb && o.site == -1 && !o.wantC4, "drop escort: a Rebel who is not the fetcher goes to the bomb, not to a site" );
	o = Decide( LiveFacts( 0, 30.0f ), Rebel(), t, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Escort && o.toBomb, "drop escort: also under 40 s (nobody carries: the bomb must be picked up)" );
	t.iAmFetcher = true;
	o = Decide( LiveFacts(), Rebel(), t, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Fetch && o.task == TaskId::PickupItem && o.wantC4 && !o.toBomb, "drop escort: the fetcher fetches as before" );
	t.dropGivenUp = true;
	o = Decide( LiveFacts(), Rebel(), t, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Escort && o.task == TaskId::MoveToPosition && o.site == 1 && !o.toBomb, "drop escort: given up -> the fetcher escorts to the plan site" );
	t.iAmFetcher = false;
	o = Decide( LiveFacts(), Rebel(), t, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Escort && o.site == 1 && !o.toBomb, "drop escort: given up -> the others play their normal roles (escort to the plan site)" );
	o = Decide( LiveFacts( 0, 30.0f ), Rebel(), t, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::None, "drop escort: given up -> the under-40-s escort stop is back" );
	o = Decide( LiveFacts(), Rebel( true, false ), t, BombKind::None, false, 0.0f, 10.0f );
	Check( o.role == Role::Carry && !o.toBomb, "drop escort: a carrier is a carrier" );
	TeamState t2 = Ts();
	t2.c4Dropped = true;
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Rebel(), t2, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Guard && !o.toBomb, "drop escort: after the plant the Rebels guard as before" );
	// Special Force
	TeamState g = Ts();
	g.iAmDropGuard = true;
	o = Decide( LiveFacts(), Sf( 0 ), g, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::DropGuard && o.task == TaskId::Camp && Near( o.desire, kDropGuardDesire ) && !o.toBomb, "drop guard: a guard with a known position guards" );
	o = Decide( LiveFacts(), Sf( 0 ), g, BombKind::Dropped, false, 0.0f, 10.0f );
	Check( o.role == Role::Defend, "drop guard: without the position -> today's Defend" );
	o = Decide( LiveFacts(), Sf( -1 ), g, BombKind::Dropped, false, 0.0f, 10.0f );
	Check( o.role == Role::Hunt, "drop guard: without the position and no defended site -> today's Hunt" );
	o = Decide( LiveFacts(), Sf( 0 ), g, BombKind::Carried, true, 0.0f, 10.0f );
	Check( o.role == Role::Defend, "drop guard: a carried C4 is no guard order" );
	TeamState nog = Ts();
	o = Decide( LiveFacts(), Sf( 0 ), nog, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Defend, "drop guard: a bot that is not a guard keeps defending" );
	o = Decide( LiveFacts( 1, 100.0f, 40.0f ), Sf( 0 ), g, BombKind::Planted, true, 40.0f, 10.0f );
	Check( o.role == Role::Cover, "drop guard: after the plant today's rows (cover)" );
	SelfState shield = Sf( 0 );
	shield.shieldCarrier = true;
	o = Decide( LiveFacts(), shield, g, BombKind::Dropped, true, 0.0f, 10.0f );
	Check( o.role == Role::Hunt, "drop guard: a shield carrier never guards (hunts)" );
	Check( !strcmp( RoleName( Role::DropGuard ), "drop-guard" ) && !strcmp( RoleName( Role::VipEscape ), "vip-escape" ), "drop guard: the role name" );
	Check( ShouldFetch( 100.0f, 200.0f, false ) && kEscortBombRadius == 400.0f && kFetchHysteresis == kGuardHysteresis, "drop escort: the old fetch rule and the constants are unchanged" );
}

// ---- P15cf.9: Special Force bots hunt ghosts by shooting to check ----
void TestNoticesGhost( void )
{
	const float m = kUnitsPerMeter;
	Check( NoticesGhost( true, 1.0f * m, true, -1.0f ) == NoticeWhy::None, "ghost notice: a still ghost at 1 m, seen, is not noticed" );
	Check( NoticesGhost( true, 1.0f * m, true, 1.0f ) == NoticeWhy::Hit, "ghost notice: still, he hit the bot 1.0 s ago -> Hit" );
	Check( NoticesGhost( true, 1.0f * m, true, 1.5f ) == NoticeWhy::Hit && NoticesGhost( true, 1.0f * m, true, 1.51f ) == NoticeWhy::None, "ghost notice: the hit counts for 1.5 s" );
	Check( NoticesGhost( true, 50.0f * m, false, 1.6f ) == NoticeWhy::None, "ghost notice: hit 1.6 s ago and still -> None" );
	Check( NoticesGhost( false, 2.9f * m, false, -1.0f ) == NoticeWhy::Touch, "ghost notice: moving at 2.9 m unseen -> Touch" );
	Check( NoticesGhost( false, 3.1f * m, false, -1.0f ) == NoticeWhy::None, "ghost notice: moving at 3.1 m unseen -> None" );
	Check( NoticesGhost( false, 9.9f * m, true, -1.0f ) == NoticeWhy::Sight, "ghost notice: moving, seen at 9.9 m -> Sight" );
	Check( NoticesGhost( false, 10.1f * m, true, -1.0f ) == NoticeWhy::None, "ghost notice: moving, seen at 10.1 m -> None" );
	Check( NoticesGhost( false, 9.9f * m, false, -1.0f ) == NoticeWhy::None, "ghost notice: moving at 9.9 m but not in view -> None" );
	Check( NoticesGhost( false, 2.0f * m, true, -1.0f ) == NoticeWhy::Touch, "ghost notice: within 3 m the touch rule comes before the sight rule" );
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( NoticesGhost( false, nan, true, -1.0f ) == NoticeWhy::None && NoticesGhost( false, -5.0f, true, -1.0f ) == NoticeWhy::None, "ghost notice: a NaN or negative distance -> None" );
	Check( NoticesGhost( false, 5.0f * m, true, nan ) == NoticeWhy::Sight, "ghost notice: a NaN hit time counts as never hit" );
	Check( !strcmp( NoticeWhyName( NoticeWhy::Hit ), "hit" ) && !strcmp( NoticeWhyName( NoticeWhy::Touch ), "touch" ) && !strcmp( NoticeWhyName( NoticeWhy::Sight ), "sight" ) && !strcmp( NoticeWhyName( NoticeWhy::None ), "none" ), "ghost notice: the names" );
}

void TestGhostAim( void )
{
	Check( fabsf( GhostAimAccuracy( 64.0f ) - 32.0f ) < 0.001f && fabsf( GhostAimAccuracy( 68.0f ) - 34.0f ) < 0.001f, "ghost aim: 64 -> 32, 68 -> 34 (half the hit share)" );
	Check( GhostAimAccuracy( 0.0f ) == 0.0f && fabsf( GhostAimAccuracy( 100.0f ) - 50.0f ) < 0.001f, "ghost aim: 0 -> 0, 100 -> 50" );
	Check( fabsf( GhostAimAccuracy( 150.0f ) - 75.0f ) < 0.001f && GhostAimAccuracy( 1000.0f ) == 100.0f, "ghost aim: 150 -> 75, the result is clamped to 100" );
	Check( GhostAimAccuracy( -20.0f ) == 0.0f && GhostAimAccuracy( std::numeric_limits<float>::quiet_NaN()) == 0.0f, "ghost aim: negative and NaN -> 0" );
}

void TestGhostSfHitCut( void )
{
	// P15cl.2: a Special Force bot lands 30 % fewer aimed shots on a ghost, at the shot's real distance
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float kPi = 3.14159265358979f;
	Check( kGhostSfHitCut == 0.70f, "ghost sf cut: the factor is 0.70 (the human's 30 % fewer hits)" );
	const float accs[3] = { 32.0f, 34.0f, 50.0f };
	const float ds[5] = { 3.0f, 5.0f, 10.0f, 20.0f, 40.0f };
	bool shareOk = true, widerOk = true, capOk = true;
	for( int a = 0; a < 3; a++ )
		for( int c = 0; c < 2; c++ )
			for( int i = 0; i < 5; i++ )
			{
				const bool crouched = c == 1;
				const float d = ds[i] * kUnitsPerMeter;
				const float cone = GhostSfAimConeDeg( accs[a], d, crouched );
				const float scale = kAimRefRange / d;
				const float hw = kBodyHalfWidth * scale, hh = ( crouched ? kBodyHalfHeightCrouched : kBodyHalfHeight ) * scale;
				const float s0 = DiscInRectShare( BotAimRadiusFor( accs[a], crouched ), hw, hh );
				const float s1 = DiscInRectShare( kAimRefRange * tanf( cone * kPi / 180.0f ), hw, hh );
				if( cone < tf_npc_aim::kMaxDeviationDeg - 0.01f && fabsf( s1 - kGhostSfHitCut * s0 ) > 0.01f )
					shareOk = false;
				// the aim error is an angle: the cut never gives a cone narrower than today's
				if( cone + 0.001f < BotAimConeDeg( accs[a], crouched ))
					widerOk = false;
				if( cone > tf_npc_aim::kMaxDeviationDeg + 0.0001f || !( cone > 0.0f ))
					capOk = false;
			}
	Check( shareOk, "ghost sf cut: the share of the cone is 0.70 x today's share at 3, 5, 10, 20 and 40 m (acc 32 / 34 / 50, standing and crouched), within 0.01" );
	Check( widerOk, "ghost sf cut: the cone is never narrower than today's (the aim error is an angle)" );
	Check( capOk, "ghost sf cut: the cone is positive and never above kMaxDeviationDeg" );
	const float near32 = GhostSfAimConeDeg( 32.0f, kGhostSfMinDistU, false );
	Check( GhostSfAimConeDeg( 32.0f, 0.0f, false ) == near32 && GhostSfAimConeDeg( 32.0f, -50.0f, false ) == near32 && GhostSfAimConeDeg( 32.0f, nan, false ) == near32 && GhostSfAimConeDeg( 32.0f, 10.0f, false ) == near32, "ghost sf cut: a distance of 0, negative, NaN or under 32 u counts as 32 u" );
	Check( GhostSfAimConeDeg( 0.0f, 400.0f, false ) == tf_npc_aim::kMaxDeviationDeg && GhostSfAimConeDeg( nan, 400.0f, false ) == tf_npc_aim::kMaxDeviationDeg && GhostSfAimConeDeg( -5.0f, 400.0f, true ) == tf_npc_aim::kMaxDeviationDeg, "ghost sf cut: accuracy 0, negative or NaN -> the cap" );
	// a target so near that every ray hits today (s0 = 1) keeps 70 % of them
	{
		const float d = 5.0f * kUnitsPerMeter, scale = kAimRefRange / d;
		const float hw = kBodyHalfWidth * scale, hh = kBodyHalfHeight * scale;
		Check( DiscInRectShare( BotAimRadiusFor( 32.0f, false ), hw, hh ) == 1.0f, "ghost sf cut: at 5 m an accuracy of 32 hits every ray today" );
		const float s1 = DiscInRectShare( kAimRefRange * tanf( GhostSfAimConeDeg( 32.0f, d, false ) * kPi / 180.0f ), hw, hh );
		Check( fabsf( s1 - 0.70f ) < 0.01f, "ghost sf cut: and 70 % of them with the cut" );
	}
	// P15cv.6: a Special Force bot's hold-fire margin reads the cone its shot at a ghost really has (cs_office, task 63: a MAC-10 check shot, accuracy 24 %, cone 4.12 deg, hit the hostage it led at 214 u)
	{
		const float d = 292.0f, reach = d + kHostageBeyondTarget;
		const float plain = BotAimConeDeg( 24.0f, false ), real = GhostSfAimConeDeg( GhostAimAccuracy( 24.0f ), d, false );
		const float hold = GhostSfHoldConeDeg( plain, 24.0f, d, false );
		Check( hold >= real - 0.0001f && hold >= plain, "P15cv.6 hold cone: the hold-fire cone is at least the ghost cone and the plain cone" );
		Check( GhostSfHoldConeDeg( 90.0f, 24.0f, d, false ) == 90.0f && GhostSfHoldConeDeg( NAN, 24.0f, d, false ) == real, "P15cv.6 hold cone: a wider plain cone is kept; a NaN plain cone gives the ghost cone" );
		// a hostage whose body is just outside the plain margin but inside the ghost cone: the old rule fired, the new one holds
		const float mPlain = HostageAimMargin( reach, plain ), mHold = HostageAimMargin( reach, hold );
		const float y = kHostageBodyRadius + 0.5f * ( mPlain + mHold );
		const float feet[1][3] = { { 214.0f, y, -36.0f } }, hgt[1] = { 72.0f };
		const float muz[3] = { 0.0f, 0.0f, 0.0f }, tgt[3] = { reach, 0.0f, 0.0f };
		Check( mHold > mPlain, "P15cv.6 hold cone: the ghost cone widens the margin" );
		Check( !HostageInLineOfFire( muz, tgt, feet, hgt, 1, nullptr, mPlain ) && HostageInLineOfFire( muz, tgt, feet, hgt, 1, nullptr, mHold ), "P15cv.6 hold cone: that hostage was missed by the plain margin and is held by the ghost one" );
	}
}

void TestCheckShots( void )
{
	Check( CheckShots( WeaponKind::Shotgun, 0.0f ) == 1 && CheckShots( WeaponKind::Shotgun, 0.49f ) == 1 && CheckShots( WeaponKind::Shotgun, 0.99f ) == 1, "check shots: a shotgun fires one shot, whatever the roll" );
	Check( CheckShots( WeaponKind::Rifle, 0.2f ) == 2 && CheckShots( WeaponKind::Rifle, 0.8f ) == 3, "check shots: a rifle 2 (roll 0.2) or 3 (roll 0.8)" );
	Check( CheckShots( WeaponKind::Smg, 0.2f ) == 2 && CheckShots( WeaponKind::Smg, 0.8f ) == 3 && CheckShots( WeaponKind::Sniper, 0.2f ) == 2 && CheckShots( WeaponKind::Sniper, 0.8f ) == 3, "check shots: an SMG and a sniper rifle the same as a rifle" );
	Check( CheckShots( WeaponKind::Pistol, 0.5f ) == 3 && CheckShots( WeaponKind::Pistol, 0.4999f ) == 2, "check shots: the roll boundary is 0.5" );
}

void TestCheckMode( void )
{
	Check( CheckModeFor( WeaponKind::Shotgun, false ) == CheckMode::Shotgun && CheckModeFor( WeaponKind::Shotgun, true ) == CheckMode::Shotgun, "check mode: a shotgun fires its one shot" );
	Check( CheckModeFor( WeaponKind::Rifle, true ) == CheckMode::Semi && CheckModeFor( WeaponKind::Smg, true ) == CheckMode::Semi && CheckModeFor( WeaponKind::Pistol, true ) == CheckMode::Semi, "check mode: a weapon with a semi-auto mode uses it" );
	Check( CheckModeFor( WeaponKind::Rifle, false ) == CheckMode::Tap && CheckModeFor( WeaponKind::Smg, false ) == CheckMode::Tap, "check mode: an auto-only weapon taps single shots" );
	Check( !strcmp( CheckModeName( CheckMode::Semi ), "semi" ) && !strcmp( CheckModeName( CheckMode::Tap ), "tap" ) && !strcmp( CheckModeName( CheckMode::Shotgun ), "shotgun" ), "check mode: the names" );
}

void TestPickCue( void )
{
	Cue c[3] = { { 1, Vec3{ 0, 0, 0 }, 10.0f, 300.0f }, { 2, Vec3{ 0, 0, 0 }, 10.5f, 500.0f }, { 3, Vec3{ 0, 0, 0 }, 10.5f, 200.0f } };
	Check( PickCue( c, 3, 11.0f ) == 2, "pick cue: the freshest wins, a tie goes to the nearest" );
	Check( PickCue( c, 1, 11.0f ) == 0 && PickCue( c, 2, 11.0f ) == 1, "pick cue: the freshest of a shorter list" );
	Check( PickCue( c, 3, 12.6f ) == -1, "pick cue: every cue older than 1.5 s is ignored" );
	Check( PickCue( c, 3, 11.9f ) == 2 && PickCue( c, 3, 12.0f ) == 2, "pick cue: 1.5 s old is still fresh" );
	Check( PickCue( c, 3, 11.6f ) == 2, "pick cue: the old one (10.0) is out, the fresh ones stay" );
	Check( PickCue( c, 0, 11.0f ) == -1 && PickCue( nullptr, 0, 11.0f ) == -1, "pick cue: no cue -> -1" );
}

void TestCheckState( void )
{
	const Cue cue = { 4, Vec3{ 100, 200, 30 }, 5.0f, 250.0f };
	CheckState s;
	OnCue( s, cue, 3, 5.0f, false, false );
	Check( s.phase == CheckPhase::Check && s.ghost == 4 && s.shotsLeft == 3 && s.point.x == 100.0f && s.nextShotAt == 5.0f, "check state: Listen + a cue -> Check with its shots and its point" );
	CheckState f;
	OnCue( f, cue, 2, 5.0f, true, false );
	Check( f.phase == CheckPhase::Listen, "check state: a bot in a fight does not check" );
	OnCue( f, cue, 2, 5.0f, false, true );
	Check( f.phase == CheckPhase::Listen, "check state: a blind bot does not check" );
	OnCue( f, cue, 0, 5.0f, false, false );
	Check( f.phase == CheckPhase::Listen, "check state: no shots, no check" );
	// shots counted down
	OnShotFired( s, 5.2f );
	Check( s.phase == CheckPhase::Check && s.shotsLeft == 2 && fabsf( s.nextShotAt - ( 5.2f + kCheckShotGap )) < 0.001f, "check state: a shot fired -> one less, the next one 0.35 s later" );
	OnShotFired( s, 5.6f );
	OnShotFired( s, 6.0f );
	Check( s.phase == CheckPhase::Listen && s.shotsLeft == 0 && s.lastCheckEnd == 6.0f, "check state: the last shot -> Listen (no spray)" );
	// the re-arm
	OnCue( s, cue, 2, 6.5f, false, false );
	Check( s.phase == CheckPhase::Listen, "check state: a check 0.5 s after the last one is blocked" );
	OnCue( s, cue, 2, 7.01f, false, false );
	Check( s.phase == CheckPhase::Check, "check state: 1.0 s after the last one a new check starts" );
	// a hit during Check -> Attack until +3, a second hit restarts it
	OnHitGhost( s, 4, Vec3{ 10, 20, 30 }, 7.2f );
	Check( s.phase == CheckPhase::Attack && fabsf( s.attackUntil - 10.2f ) < 0.001f && s.point.x == 10.0f && s.shotsLeft == 0, "check state: a hit during a check -> Attack until +3 s at the hit point" );
	OnHitGhost( s, 4, Vec3{ 11, 21, 31 }, 9.2f );
	Check( s.phase == CheckPhase::Attack && fabsf( s.attackUntil - 12.2f ) < 0.001f && s.point.x == 11.0f, "check state: a second hit at +2 s -> until +5 s, the point moves" );
	Tick( s, 12.1f );
	Check( s.phase == CheckPhase::Attack, "check state: the window not yet over" );
	Tick( s, 12.21f );
	Check( s.phase == CheckPhase::Listen && s.lastCheckEnd == 12.21f, "check state: Tick past +5 s -> Listen" );
	CheckState l;
	OnHitGhost( l, 7, Vec3{ 1, 2, 3 }, 20.0f );
	Check( l.phase == CheckPhase::Attack && l.ghost == 7 && fabsf( l.attackUntil - 23.0f ) < 0.001f, "check state: a hit in Listen -> Attack" );
	OnShotFired( l, 21.0f );
	Check( l.phase == CheckPhase::Attack, "check state: a shot fired in Attack changes nothing" );
	OnCue( l, cue, 2, 21.0f, false, false );
	Check( l.phase == CheckPhase::Attack, "check state: a cue in Attack does not start a check" );
	Check( !strcmp( CheckPhaseName( CheckPhase::Listen ), "listen" ) && !strcmp( CheckPhaseName( CheckPhase::Check ), "check" ) && !strcmp( CheckPhaseName( CheckPhase::Attack ), "attack" ), "check state: the phase names" );
}

// ---- P15cl.3: probing fire, guess fire, focus rule ----
void TestGhostFocus( void )
{
	Check( FocusFor( NoticeWhy::Hit, false ) == GhostFocus::Focus && FocusFor( NoticeWhy::Hit, true ) == GhostFocus::Focus, "ghost focus: a hit on the bot is always focused" );
	Check( FocusFor( NoticeWhy::Sight, true ) == GhostFocus::Focus, "ghost focus: a running ghost in sight is focused" );
	Check( FocusFor( NoticeWhy::Sight, false ) == GhostFocus::Glimpse, "ghost focus: a walking ghost in sight is a glimpse (a guess), not a lock" );
	Check( FocusFor( NoticeWhy::Touch, true ) == GhostFocus::Focus, "ghost focus: a running ghost within 3 m (his steps are heard) is focused" );
	Check( FocusFor( NoticeWhy::Touch, false ) == GhostFocus::Glimpse, "ghost focus: a walking ghost brushing past within 3 m is a glimpse" );
	Check( FocusFor( NoticeWhy::None, true ) == GhostFocus::None && FocusFor( NoticeWhy::None, false ) == GhostFocus::None, "ghost focus: nothing noticed -> none" );
	Check( !strcmp( GhostFocusName( GhostFocus::None ), "none" ) && !strcmp( GhostFocusName( GhostFocus::Glimpse ), "glimpse" ) && !strcmp( GhostFocusName( GhostFocus::Focus ), "focus" ), "ghost focus: the names" );
}

void TestProbeGap( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( fabsf( ProbeGap( Difficulty::Normal, false, 0.0f ) - 4.0f ) < 0.001f && fabsf( ProbeGap( Difficulty::Normal, false, 1.0f ) - 8.0f ) < 0.001f, "probe gap: 4 s at roll 0, 8 s at roll 1" );
	Check( fabsf( ProbeGap( Difficulty::Hard, true, 0.0f ) - 2.0f ) < 0.001f && fabsf( ProbeGap( Difficulty::Hard, true, 1.0f ) - 4.0f ) < 0.001f, "probe gap: evidence near halves it (2 - 4 s)" );
	Check( fabsf( ProbeGap( Difficulty::Easy, false, 0.0f ) - 6.0f ) < 0.001f && fabsf( ProbeGap( Difficulty::Easy, true, 1.0f ) - 6.0f ) < 0.001f, "probe gap: an Easy bot waits 1.5 times as long" );
	Check( fabsf( ProbeGap( Difficulty::Expert, false, nan ) - 4.0f ) < 0.001f && fabsf( ProbeGap( Difficulty::Expert, false, 5.0f ) - 8.0f ) < 0.001f && fabsf( ProbeGap( Difficulty::Expert, false, -1.0f ) - 4.0f ) < 0.001f, "probe gap: a NaN roll is 0, a roll is clamped to 0..1" );
}

void TestScoreProbePoint( void )
{
	const float m = 39.37f, nan = std::numeric_limits<float>::quiet_NaN();
	ProbePointIn in = {};
	in.distU = 8.0f * m;
	in.clearLine = true;
	Check( fabsf( ScoreProbePoint( in ) - 1.5f ) < 0.001f, "probe point: a plain seen point 8 m away scores 1 + 0.5 (5 - 10 m)" );
	in.distU = 12.0f * m;
	Check( fabsf( ScoreProbePoint( in ) - 1.0f ) < 0.001f, "probe point: a plain point at 12 m scores 1" );
	in.distU = 2.9f * m;
	Check( ScoreProbePoint( in ) == -1.0f, "probe point: below 3 m is no candidate" );
	in.distU = 3.0f * m;
	Check( ScoreProbePoint( in ) == 1.0f, "probe point: exactly 3 m is a candidate" );
	in.distU = 15.0f * m;
	Check( ScoreProbePoint( in ) == 1.0f, "probe point: exactly 15 m is a candidate" );
	in.distU = 15.1f * m;
	Check( ScoreProbePoint( in ) == -1.0f, "probe point: above 15 m is no candidate" );
	in.distU = nan;
	Check( ScoreProbePoint( in ) == -1.0f, "probe point: a NaN distance is no candidate" );
	in.distU = 12.0f * m;
	ProbePointIn t = in;
	t.clearLine = false;
	Check( ScoreProbePoint( t ) == -1.0f, "probe point: no clear line" );
	t = in; t.nearTeammate = true;
	Check( ScoreProbePoint( t ) == -1.0f, "probe point: near a teammate" );
	t = in; t.inTeammateLine = true;
	Check( ScoreProbePoint( t ) == -1.0f, "probe point: in a teammate's line" );
	t = in; t.probedRecently = true;
	Check( ScoreProbePoint( t ) == -1.0f, "probe point: probed in the last 10 s" );
	t = in; t.behind = true;
	Check( fabsf( ScoreProbePoint( t ) - 2.5f ) < 0.001f, "probe point: behind the bot +1.5" );
	t = in; t.nearEvidence = true;
	Check( fabsf( ScoreProbePoint( t ) - 3.0f ) < 0.001f, "probe point: near the evidence +2" );
	t = in; t.narrow = true;
	Check( fabsf( ScoreProbePoint( t ) - 1.5f ) < 0.001f, "probe point: a narrow spot +0.5" );
	t = in; t.distU = 7.0f * m; t.behind = t.nearEvidence = t.narrow = true;
	Check( fabsf( ScoreProbePoint( t ) - 5.5f ) < 0.001f, "probe point: every bonus together 1 + 1.5 + 2 + 0.5 + 0.5" );
}

void TestPickProbePoint( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float none[3] = { -1.0f, -1.0f, 0.0f };
	Check( PickProbePoint( none, 0, 0.5f ) == -1 && PickProbePoint( nullptr, 3, 0.5f ) == -1, "pick probe point: no points -> -1" );
	Check( PickProbePoint( none, 3, 0.5f ) == -1, "pick probe point: every score -1 or 0 -> -1" );
	const float one[4] = { -1.0f, 2.0f, -1.0f, -1.0f };
	Check( PickProbePoint( one, 4, 0.0f ) == 1 && PickProbePoint( one, 4, 0.999f ) == 1, "pick probe point: a single candidate is always picked" );
	// four candidates: 1, 1, 3, 2: the three best are index 2 (3), 3 (2), 0 (1; the tie goes to the lower index): index 1 is never picked
	const float s4[4] = { 1.0f, 1.0f, 3.0f, 2.0f };
	Check( PickProbePoint( s4, 4, 0.0f ) == 2, "pick probe point: roll 0 -> the best" );
	Check( PickProbePoint( s4, 4, 0.55f ) == 3, "pick probe point: roll 0.55 (3.3 of 6) -> the second best" );
	Check( PickProbePoint( s4, 4, 0.999f ) == 0, "pick probe point: roll 0.999 -> the third best (the lower index of the tie)" );
	bool seen1 = false;
	for( int i = 0; i < 100; i++ )
		seen1 = seen1 || PickProbePoint( s4, 4, i / 100.0f ) == 1;
	Check( !seen1, "pick probe point: only the 3 best are drawn" );
	Check( PickProbePoint( s4, 4, nan ) == 2, "pick probe point: a NaN roll counts as 0" );
}

void TestProbeShots( void )
{
	Check( ProbeShots( WeaponKind::Shotgun, 0.0f ) == 1 && ProbeShots( WeaponKind::Shotgun, 0.9f ) == 1, "probe shots: a shotgun fires 1" );
	Check( ProbeShots( WeaponKind::Rifle, 0.49f ) == 1 && ProbeShots( WeaponKind::Rifle, 0.5f ) == 2 && ProbeShots( WeaponKind::Pistol, 0.9f ) == 2, "probe shots: 1 below roll 0.5, else 2" );
	Check( ProbeShots( WeaponKind::Smg, std::numeric_limits<float>::quiet_NaN()) == 2, "probe shots: a NaN roll -> 2" );
}

void TestProbeAllowed( void )
{
	Check( ProbeAllowed( 10, 30 ) && !ProbeAllowed( 9, 30 ), "probe allowed: a magazine of 30 needs 10 rounds" );
	Check( ProbeAllowed( 1, 1 ) && !ProbeAllowed( 0, 1 ), "probe allowed: a magazine of 1 needs the 1 round" );
	Check( ProbeAllowed( 3, 7 ) && !ProbeAllowed( 2, 7 ), "probe allowed: a third rounds up (7 -> 3)" );
	Check( !ProbeAllowed( 5, 0 ) && !ProbeAllowed( -1, 30 ), "probe allowed: no magazine or a negative clip -> no" );
}

void TestGuessPoint( void )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check( GuessRadius( 0.0f ) == 16.0f && fabsf( GuessRadius( 1.0f ) - 84.75f ) < 0.001f, "guess: radius 16 at age 0, 84.75 at 1 s (16 + the walking speed)" );
	Check( GuessRadius( 2.0f ) == 120.0f && GuessRadius( 100.0f ) == 120.0f, "guess: the radius is capped at 120" );
	Check( GuessRadius( nan ) == 120.0f && GuessRadius( -3.0f ) == 16.0f, "guess: a NaN age -> the cap, a negative age -> 16" );
	const Vec3 c = { 100.0f, 200.0f, 30.0f };
	Vec3 p = GuessPoint( c, 100.0f, 0.0f, 0.0f );
	Check( p.x == 100.0f && p.y == 200.0f && p.z == 30.0f, "guess point: roll 0 is the last known position" );
	p = GuessPoint( c, 100.0f, 1.0f, 0.0f );
	Check( fabsf( p.x - 220.0f ) < 0.01f && fabsf( p.y - 200.0f ) < 0.01f, "guess point: roll 1, angle 0 is the radius along x" );
	bool inside = true, spread = false;
	for( int i = 0; i < 50; i++ )
	{
		const Vec3 q = GuessPoint( c, 0.0f, ( i % 10 ) / 10.0f, ( i / 10 ) / 5.0f );
		const float d = sqrtf(( q.x - c.x ) * ( q.x - c.x ) + ( q.y - c.y ) * ( q.y - c.y ));
		inside = inside && d <= 16.001f && q.z == c.z;
		spread = spread || d > 8.0f;
	}
	Check( inside && spread, "guess point: at age 0 every point is inside the 16 u disc, the height unchanged" );
}

void TestGuessBurst( void )
{
	Check( GuessBurst( WeaponKind::Rifle, 0.0f ) == 2 && GuessBurst( WeaponKind::Rifle, 0.9f ) == 3 && GuessBurst( WeaponKind::Smg, 0.9f ) == 3, "guess burst: a rifle or SMG fires 2 or 3" );
	Check( GuessBurst( WeaponKind::Pistol, 0.0f ) == 1 && GuessBurst( WeaponKind::Pistol, 0.9f ) == 2, "guess burst: a pistol fires 1 or 2" );
	Check( GuessBurst( WeaponKind::Shotgun, 0.9f ) == 1 && GuessBurst( WeaponKind::Sniper, 0.9f ) == 1 && GuessBurst( WeaponKind::Marksman, 0.9f ) == 1 && GuessBurst( WeaponKind::Other, 0.9f ) == 1, "guess burst: a shotgun, sniper, marksman or other fires 1" );
	Check( GuessBurst( WeaponKind::Rifle, std::numeric_limits<float>::quiet_NaN()) == 2, "guess burst: a NaN roll -> the low count" );
	Check( !strcmp( CheckPhaseName( CheckPhase::Probe ), "probe" ), "probe: the phase name" );
}

// P15cf.10 (D10.3): the Rebel bot walks unless it is safe to run
void TestSafeToRun( void )
{
	const float m = 39.37f, inf = std::numeric_limits<float>::infinity();
	Check( !SafeToRun( 19.9f * m, false ), "safe to run: a known Special Force player 19.9 m away -> walk" );
	Check( SafeToRun( 20.1f * m, false ), "safe to run: 20.1 m and not in view -> run" );
	Check( !SafeToRun( 50.0f * m, true ), "safe to run: 50 m but in a known view -> walk" );
	Check( SafeToRun( inf, false ), "safe to run: no known Special Force player -> run" );
	Check( !SafeToRun( inf, true ), "safe to run: none near but in a known view -> walk" );
	Check( !SafeToRun( std::numeric_limits<float>::quiet_NaN(), false ), "safe to run: a NaN distance -> walk" );
	Check( SafeToRun( 20.0f * m, false ), "safe to run: exactly 20 m -> run" );
}

void TestInSfView( void )
{
	Check( InSfView( 49.0f, true ), "sf view: 49 degrees off his aim and clear -> in view" );
	Check( !InSfView( 51.0f, true ), "sf view: 51 degrees -> out of view" );
	Check( !InSfView( 10.0f, false ), "sf view: 10 degrees but the line is blocked -> out of view" );
	Check( InSfView( 50.0f, true ) && !InSfView( std::numeric_limits<float>::quiet_NaN(), true ), "sf view: exactly 50 degrees in, NaN out" );
}

void TestGhostAttackSafe( void )
{
	const float m = 39.37f;
	GhostAttackIn a = { 9.0f * m, false, false, false, false, false, 0.0f, false };
	Check( GhostAttackSafe( a ), "attack safe: 9 m, behind him (not in his view), nobody else -> safe" );
	a.distU = 11.0f * m;
	Check( !GhostAttackSafe( a ), "attack safe: 11 m -> not safe (stalk first)" );
	a = GhostAttackIn{ 5.0f * m, true, false, false, false, false, 0.0f, false };
	Check( !GhostAttackSafe( a ), "attack safe: in his view and he is not busy -> not safe" );
	a.reloading = true;
	Check( GhostAttackSafe( a ), "attack safe: in his view but he reloads -> safe" );
	a.reloading = false; a.plantingOrDefusing = true;
	Check( GhostAttackSafe( a ), "attack safe: in his view but he plants or defuses -> safe" );
	a.plantingOrDefusing = false; a.blinded = true;
	Check( GhostAttackSafe( a ), "attack safe: in his view but he is blinded -> safe" );
	a.blinded = false; a.firingElsewhere = true; a.aimOffDeg = 31.0f;
	Check( GhostAttackSafe( a ), "attack safe: firing elsewhere 31 degrees off -> safe" );
	a.aimOffDeg = 29.0f;
	Check( !GhostAttackSafe( a ), "attack safe: firing elsewhere 29 degrees off -> not safe" );
	a = GhostAttackIn{ 5.0f * m, false, false, false, false, false, 0.0f, true };
	Check( !GhostAttackSafe( a ), "attack safe: another Special Force player sees the bot -> not safe" );
	a = GhostAttackIn{ std::numeric_limits<float>::quiet_NaN(), false, false, false, false, false, 0.0f, false };
	Check( !GhostAttackSafe( a ), "attack safe: a NaN distance -> not safe" );
}

void TestShouldFlee( void )
{
	Check( ShouldFlee( 39.0f, 1, 0, 100.0f ), "flee: health 39 and seen by 1 -> flee" );
	Check( !ShouldFlee( 40.0f, 1, 0, 100.0f ), "flee: health 40 and seen -> no" );
	Check( ShouldFlee( 100.0f, 0, 2, 100.0f ), "flee: health 100 and 2 aware -> flee" );
	Check( !ShouldFlee( 100.0f, 0, 1, 100.0f ), "flee: health 100 and 1 aware -> no" );
	Check( !ShouldFlee( 10.0f, 0, 0, 100.0f ), "flee: health 10, seen by none and no one aware -> no" );
	Check( !ShouldFlee( 10.0f, 3, 3, 11.9f ), "flee: a flee condition 11.9 s after a resume -> no" );
	Check( ShouldFlee( 10.0f, 3, 3, 12.0f ), "flee: the same 12 s after a resume -> yes" );
	Check( !ShouldFlee( std::numeric_limits<float>::quiet_NaN(), 3, 0, 100.0f ), "flee: a NaN health -> no" );
}

// ---- P15cu.6: ghost bots sneak and play the mission ----
void TestGhostTargetPick( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	GhostTargetWhy why;
	// as_: the known VIP wins over a nearer lone player
	{
		GhostTargetCand c[2] = { { 3, true, false, false, false, 0, 5.0f * M }, { 7, true, true, false, false, 1, 30.0f * M } };
		const GhostTargetIn in = { GhostMission::Vip, false, false, false };
		const int p = PickGhostTarget( in, c, 2, why );
		Check( p == 1 && why == GhostTargetWhy::Vip, "target as_: the known VIP wins over a nearer lone player" );
		c[1].known = false;
		const int q = PickGhostTarget( in, c, 2, why );
		Check( q == 0 && ( why == GhostTargetWhy::Lone || why == GhostTargetWhy::Nearest ), "target as_: an unknown VIP -> the others by lone then nearest" );
	}
	// de_: the carrier plants (no target), the cover bot takes a player near the site, a defuser first after the plant
	{
		GhostTargetCand c[2] = { { 3, true, false, false, false, 0, 20.0f * M }, { 4, true, false, true, false, 1, 40.0f * M } };
		GhostTargetIn in = { GhostMission::Bomb, true, false, false };
		Check( PickGhostTarget( in, c, 2, why ) == -1 && why == GhostTargetWhy::Plant, "target de_: the carrier gets plant and no target" );
		in = { GhostMission::Bomb, false, true, false };
		Check( PickGhostTarget( in, c, 2, why ) == -1 && why == GhostTargetWhy::PlantCover, "target de_: the cover bot holds when nobody is within 10 m" );
		c[0].pathU = 6.0f * M;
		Check( PickGhostTarget( in, c, 2, why ) == 0 && why == GhostTargetWhy::PlantCover, "target de_: the cover bot takes a player within 10 m" );
		in = { GhostMission::Bomb, false, false, true };
		Check( PickGhostTarget( in, c, 2, why ) == 1 && why == GhostTargetWhy::Defuser, "target de_: after the plant the defuser comes first" );
		in = { GhostMission::Bomb, true, false, true };
		Check( PickGhostTarget( in, c, 2, why ) == 1 && why == GhostTargetWhy::Defuser, "target de_: a carrier after the plant is no planter any more" );
	}
	// cs_: the escort leader first, then lone, ties by path
	{
		GhostTargetCand c[3] = { { 3, true, false, false, false, 0, 5.0f * M }, { 4, true, false, false, true, 1, 30.0f * M }, { 5, true, false, false, false, 0, 9.0f * M } };
		const GhostTargetIn in = { GhostMission::Hostage, false, false, false };
		Check( PickGhostTarget( in, c, 3, why ) == 1 && why == GhostTargetWhy::Escort, "target cs_: the escort leader first" );
		c[1].leadsHostages = false;
		Check( PickGhostTarget( in, c, 3, why ) == 0 && why == GhostTargetWhy::Lone, "target cs_: no leader: the lone player, ties by the shorter path" );
		c[0].watchersOfWay = 2;
		Check( PickGhostTarget( in, c, 3, why ) == 2 && why == GhostTargetWhy::Lone, "target cs_: the one with fewer watchers wins over a nearer one" );
	}
	// no mission: no target -> ambush; an unknown player is no candidate; a single player is nearest
	{
		const GhostTargetIn in = { GhostMission::None, false, false, false };
		Check( PickGhostTarget( in, nullptr, 0, why ) == -1 && why == GhostTargetWhy::Ambush, "target none: nobody -> the ambush reason" );
		GhostTargetCand c[1] = { { 3, false, false, false, false, 0, 5.0f * M } };
		Check( PickGhostTarget( in, c, 1, why ) == -1 && why == GhostTargetWhy::Ambush, "target none: an unknown player is no candidate" );
		c[0].known = true;
		Check( PickGhostTarget( in, c, 1, why ) == 0 && why == GhostTargetWhy::Nearest, "target none: a single known player is the nearest" );
		const GhostTargetIn cs = { GhostMission::Hostage, false, false, false };
		Check( PickGhostTarget( cs, nullptr, 0, why ) == -1 && why == GhostTargetWhy::None, "target cs_: nobody -> no reason" );
		const GhostTargetIn carrier = { GhostMission::Bomb, true, false, false };
		Check( PickGhostTarget( carrier, nullptr, 0, why ) == -1 && why == GhostTargetWhy::Plant, "target de_: the carrier with nobody known still plants" );
	}
	Check( strcmp( GhostTargetWhyName( GhostTargetWhy::PlantCover ), "plant-cover" ) == 0 && strcmp( GhostTargetWhyName( GhostTargetWhy::None ), "none" ) == 0, "target why names" );
}

void TestGhostAttackSide( void )
{
	Check( AttackSideFor( ShieldCarry::None, false, true ) == AttackSide::Back, "side: no shield -> back" );
	Check( AttackSideFor( ShieldCarry::None, true, true ) == AttackSide::Back, "side: no shield -> back even when watched" );
	Check( AttackSideFor( ShieldCarry::InHand, false, true ) == AttackSide::Back, "side: shield in hand -> back" );
	Check( AttackSideFor( ShieldCarry::InHand, true, true ) == AttackSide::Left, "side: in hand, back watched, left nearer -> left" );
	Check( AttackSideFor( ShieldCarry::InHand, true, false ) == AttackSide::Right, "side: in hand, back watched, right nearer -> right" );
	Check( AttackSideFor( ShieldCarry::OnBack, false, true ) == AttackSide::Front, "side: shield on the back -> front" );
	Check( AttackSideFor( ShieldCarry::OnBack, true, false ) == AttackSide::Right, "side: on the back, front watched -> the nearer side" );
	Check( AttackSideFor( ShieldCarry::OnBack, true, true ) != AttackSide::Back && AttackSideFor( ShieldCarry::OnBack, false, false ) != AttackSide::Back, "side: shield on the back is never attacked from behind" );
	Check( InSideArc( AttackSide::Left, 45.0f ) && InSideArc( AttackSide::Left, 135.0f ) && !InSideArc( AttackSide::Left, 44.9f ) && !InSideArc( AttackSide::Left, 135.1f ), "arc: left 45..135 inclusive" );
	Check( InSideArc( AttackSide::Right, -45.0f ) && InSideArc( AttackSide::Right, -135.0f ) && !InSideArc( AttackSide::Right, 90.0f ), "arc: right -135..-45 inclusive" );
	Check( InSideArc( AttackSide::Front, 45.0f ) && InSideArc( AttackSide::Front, -45.0f ) && !InSideArc( AttackSide::Front, 45.1f ), "arc: front within 45" );
	Check( InSideArc( AttackSide::Back, 180.0f ) && InSideArc( AttackSide::Back, -135.0f ) && !InSideArc( AttackSide::Back, 134.9f ), "arc: back 135..180" );
	Check( !InSideArc( AttackSide::Back, std::numeric_limits<float>::quiet_NaN()), "arc: NaN -> false" );
	float t[3] = { 100.0f, 200.0f, 30.0f }, o[3];
	SidePoint( t, 0.0f, AttackSide::Back, 64.0f, o );
	Check( fabsf( o[0] - 36.0f ) < 0.01f && fabsf( o[1] - 200.0f ) < 0.01f && o[2] == 30.0f, "side point: yaw 0 back is 64 u behind (-x)" );
	SidePoint( t, 90.0f, AttackSide::Back, 64.0f, o );
	Check( fabsf( o[0] - 100.0f ) < 0.01f && fabsf( o[1] - 136.0f ) < 0.01f, "side point: yaw 90 back is -y" );
	SidePoint( t, 0.0f, AttackSide::Left, 64.0f, o );
	Check( fabsf( o[0] - 100.0f ) < 0.01f && fabsf( o[1] - 264.0f ) < 0.01f, "side point: yaw 0 left is +y" );
	SidePoint( t, 90.0f, AttackSide::Front, 64.0f, o );
	Check( fabsf( o[0] - 100.0f ) < 0.01f && fabsf( o[1] - 264.0f ) < 0.01f, "side point: yaw 90 front is +y" );
	Check( strcmp( AttackSideName( AttackSide::Right ), "right" ) == 0 && strcmp( ShieldCarryName( ShieldCarry::OnBack ), "back" ) == 0, "side names" );
}

void TestGhostMayStartApproach( void )
{
	Check( MayStartApproach( 0, false ) && MayStartApproach( 1, false ), "approach: 0 and 1 watchers -> may start" );
	Check( !MayStartApproach( 2, false ) && !MayStartApproach( 5, false ), "approach: 2 and 5 watchers -> may not" );
	Check( MayStartApproach( 2, true ) && MayStartApproach( 5, true ), "approach: a blind or busy target -> may start (the P15cl.4 charge)" );
}

void TestGhostPace( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	PaceIn in = { 5.0f * M, false, false, false, false, false, 0, false };
	Check( PaceFor( in ) == SneakPace::Walk, "pace: within 10 m, nobody sees -> walk" );
	in.inHisViewNear = true;
	Check( PaceFor( in ) == SneakPace::Crouch, "pace: his view cone near the path -> crouch" );
	in.inHisViewNear = false;
	in.otherSeers = 1;
	Check( PaceFor( in ) == SneakPace::Crouch, "pace: another Special Force player sees it -> crouch" );
	in.otherSeers = 0;
	in.distU = 10.0f * M;
	Check( PaceFor( in ) == SneakPace::Walk, "pace: exactly 10 m is still the sneak" );
	in.distU = 10.1f * M;
	Check( PaceFor( in ) == SneakPace::Walk, "pace: beyond 10 m and not safe -> walk" );
	in.farSafeRun = true;
	Check( PaceFor( in ) == SneakPace::Run, "pace: beyond 10 m and safe -> run" );
	in.distU = 5.0f * M;
	Check( PaceFor( in ) == SneakPace::Walk, "pace: within 10 m a safe far run does not count" );
	in.targetBlindOrBusy = true;
	Check( PaceFor( in ) == SneakPace::Run, "pace: blind or busy target -> run" );
	in.targetBlindOrBusy = false;
	in.finalDash = true;
	Check( PaceFor( in ) == SneakPace::Run, "pace: the final dash -> run" );
	in.finalDash = false;
	in.fleeing = true;
	Check( PaceFor( in ) == SneakPace::Run, "pace: fleeing -> run" );
	in.fleeing = false;
	in.rush = true;
	Check( PaceFor( in ) == SneakPace::Run, "pace: the carrier's rush -> run" );
	in.rush = false;
	in.distU = std::numeric_limits<float>::quiet_NaN();
	Check( PaceFor( in ) == SneakPace::Walk, "pace: NaN distance -> walk" );
	Check( strcmp( SneakPaceName( SneakPace::Crouch ), "crouch" ) == 0, "pace names" );
}

void TestGhostHeldAndFlank( void )
{
	Check( IsHeld( 0.9f * 39.37f, 3.0f, false ), "held: 0.9 m over 3 s -> held" );
	Check( !IsHeld( 1.1f * 39.37f, 3.0f, false ), "held: 1.1 m -> not held" );
	Check( !IsHeld( 10.0f, 2.9f, false ), "held: 2.9 s -> not yet" );
	Check( !IsHeld( 10.0f, 5.0f, true ), "held: busy -> not held" );
	Check( !IsHeld( std::numeric_limits<float>::quiet_NaN(), 5.0f, false ), "held: NaN -> false" );
	Check( !FlankEntryOk( 59.0f ) && FlankEntryOk( 60.0f ) && FlankEntryOk( -60.0f ) && FlankEntryOk( 180.0f ), "flank entry: 59 no, 60 / -60 / 180 yes" );
	Check( !FlankEntryOk( std::numeric_limits<float>::quiet_NaN()), "flank entry: NaN -> no" );
}

void TestGhostAmbushScore( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	AmbushCand c = { 6.0f * M, false, false, 20.0f * M };
	Check( AmbushScore( c ) > 0.0f, "ambush: 6 m off the route, unseen, no mate -> accepted" );
	AmbushCand a = c;
	a.distToRouteU = 2.9f * M;
	Check( AmbushScore( a ) < 0.0f, "ambush: 2.9 m off the route -> refused" );
	a.distToRouteU = 10.1f * M;
	Check( AmbushScore( a ) < 0.0f, "ambush: 10.1 m off the route -> refused" );
	a = c;
	a.seenFromRoute = true;
	Check( AmbushScore( a ) < 0.0f, "ambush: seen from the route -> refused" );
	a = c;
	a.nearestMateU = 7.9f * M;
	Check( AmbushScore( a ) < 0.0f, "ambush: a mate within 8 m -> refused" );
	a = c;
	a.corner = true;
	Check( AmbushScore( a ) > AmbushScore( c ), "ambush: a corner beats a non-corner at the same distance" );
	a = c;
	a.distToRouteU = 4.0f * M;
	Check( AmbushScore( a ) > AmbushScore( c ), "ambush: nearer the route inside the band scores higher" );
	a.distToRouteU = std::numeric_limits<float>::quiet_NaN();
	Check( AmbushScore( a ) < 0.0f, "ambush: NaN -> refused" );
}

void TestHostageIsNear( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	NearHostageIn in = { 9.99f * M, true, 12.0f * M, true };
	Check( HostageIsNear( in ), "near hostage: 9.99 m, clear, route 12 m -> near" );
	in.distU = 10.0f * M;
	Check( HostageIsNear( in ), "near hostage: 10.00 m is the edge, kept" );
	in.distU = 10.01f * M;
	Check( !HostageIsNear( in ), "near hostage: 10.01 m -> not near" );
	in = { 5.0f * M, false, 6.0f * M, true };
	Check( !HostageIsNear( in ), "near hostage: no clear line (a wall) -> not near" );
	in = { 5.0f * M, true, 15.0f * M, true };
	Check( HostageIsNear( in ), "near hostage: route 15.00 m is the edge, kept" );
	in.routeU = 15.01f * M;
	Check( !HostageIsNear( in ), "near hostage: route 15.01 m -> not near" );
	in.routeU = -1.0f;
	Check( !HostageIsNear( in ), "near hostage: no route (-1) -> not near" );
	in = { 5.0f * M, true, 6.0f * M, false };
	Check( !HostageIsNear( in ), "near hostage: rescued or dead -> not near" );
	in = { nan, true, 6.0f * M, true };
	Check( !HostageIsNear( in ), "near hostage: NaN distance -> not near" );
	in = { 5.0f * M, true, nan, true };
	Check( !HostageIsNear( in ), "near hostage: NaN route -> not near" );
	in = { 0.0f, true, 0.0f, true };
	Check( HostageIsNear( in ), "near hostage: distance 0 -> near" );
}

void TestGhostFirstTarget( void )
{
	Check( GhostFirstTarget( true, true ) == GhostFirst::Hostage, "first target: a near hostage beats a Special Force target (H157)" );
	Check( GhostFirstTarget( true, false ) == GhostFirst::Hostage, "first target: a near hostage alone -> the hostage" );
	Check( GhostFirstTarget( false, true ) == GhostFirst::SfPlayer, "first target: no near hostage -> the Special Force target" );
	Check( GhostFirstTarget( false, false ) == GhostFirst::None, "first target: none" );
}

void TestNearHostageMayGo( void )
{
	Check( NearHostageMayGo( false ), "near hostage go: free when no throw is in progress (no ghost-wait, no sf-near, no hit gate)" );
	Check( !NearHostageMayGo( true ), "near hostage go: held only while a grenade throw is in progress" );
}

void TestHostageDash( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	Check( HostageDash( 3.0f * M, false ), "hostage pace: 3.00 m unseen -> dash (edge)" );
	Check( !HostageDash( 3.01f * M, false ), "hostage pace: 3.01 m unseen -> sneak walk" );
	Check( HostageDash( 9.0f * M, true ), "hostage pace: seen by Special Force at 9 m -> dash" );
	Check( !HostageDash( 9.0f * M, false ), "hostage pace: unseen at 9 m -> sneak walk" );
	Check( HostageDash( std::numeric_limits<float>::quiet_NaN(), false ), "hostage pace: NaN -> dash" );
}

void TestGhostRouteSpotScore( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	const AmbushCand c = { 6.0f * M, false, false, 20.0f * M };
	Check( GhostRouteSpotScore( c, 30.0f * M, false, true ) == AmbushScore( c ), "ghost spot: an escort-route spot 30 m from a hostage start equals AmbushScore" );
	Check( GhostRouteSpotScore( c, 30.0f * M, false, false ) < 0.0f, "ghost spot: an approach route is refused" );
	Check( GhostRouteSpotScore( c, 14.9f * M, false, true ) < 0.0f, "ghost spot: 14.9 m from a hostage start is refused" );
	Check( GhostRouteSpotScore( c, 15.0f * M, false, true ) > 0.0f, "ghost spot: 15.0 m from a hostage start is kept (edge)" );
	Check( GhostRouteSpotScore( c, 30.0f * M, true, true ) < 0.0f, "ghost spot: inside a zone is refused" );
	AmbushCand seen = c;
	seen.seenFromRoute = true;
	Check( GhostRouteSpotScore( seen, 30.0f * M, false, true ) < 0.0f, "ghost spot: a spot the route sees is refused (AmbushScore)" );
	Check( GhostRouteSpotScore( c, std::numeric_limits<float>::quiet_NaN(), false, true ) < 0.0f, "ghost spot: NaN distance to a hostage start is refused" );
}

void TestGhostFrozen( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	Check( FrozenInFront( 3.0f * M, true, 2.0f ), "freeze: 3 m facing 2 s -> frozen" );
	Check( !FrozenInFront( 3.01f * M, true, 2.0f ), "freeze: 3.01 m -> no" );
	Check( !FrozenInFront( 2.0f * M, false, 5.0f ), "freeze: not facing -> no" );
	Check( !FrozenInFront( 2.0f * M, true, 1.9f ), "freeze: 1.9 s -> no" );
	Check( !FrozenInFront( std::numeric_limits<float>::quiet_NaN(), true, 5.0f ), "freeze: NaN -> no" );
}

// P15cu.6b (D7): the hostage hunt of a ghost bot (the Rebel hunters' HunterPick rule), the strike gate, the group wait and the back arc of a blind or busy target
void TestGhostHostageHunt( void )
{
	const float M = tf_bot::kUnitsPerMeter;
	using tf_hostage_control::Control;
	Check( HostageHuntMayGo( 0 ) && HostageHuntMayGo( 1 ), "hostage group wait: 0 and 1 watchers -> go" );
	Check( !HostageHuntMayGo( 2 ) && !HostageHuntMayGo( 4 ), "hostage group wait: 2 or more watchers wait (P15cv.5: the rescue-about-to-finish exception is gone)" );
	Check( WantsBackArc( 3.0f, false ) && WantsBackArc( 1.0f, false ), "back arc: blind for 3 s or exactly 1 s -> the back" );
	Check( !WantsBackArc( 0.99f, false ) && !WantsBackArc( 0.0f, false ), "back arc: blind for less than 1 s -> the nearest way" );
	Check( WantsBackArc( 0.0f, true ), "back arc: a player planting or defusing -> the back" );
	Check( !WantsBackArc( std::numeric_limits<float>::quiet_NaN(), false ), "back arc: NaN -> no" );
	Check( InStrikeArc( AttackSide::Back, 150.0f ) && InStrikeArc( AttackSide::Back, -150.0f ) && InStrikeArc( AttackSide::Back, 180.0f ), "strike arc: the back within 30 degrees of straight behind (150, -150, 180)" );
	Check( !InStrikeArc( AttackSide::Back, 149.9f ) && !InStrikeArc( AttackSide::Back, -140.0f ) && !InStrikeArc( AttackSide::Back, 0.0f ), "strike arc: 149.9 and 140 degrees are outside (the rear arc of 45 is wider), the front is not" );
	Check( InStrikeArc( AttackSide::Left, 90.0f ) && !InStrikeArc( AttackSide::Left, -90.0f ) && InStrikeArc( AttackSide::Front, 10.0f ), "strike arc: a side or the front is the plain arc" );
	Check( !InStrikeArc( AttackSide::Back, std::numeric_limits<float>::quiet_NaN()), "strike arc: NaN -> no" );
}

// P15cl.6 (L6.1 - L6.3): a wounded ghost weighs his teammates (without himself) against the Special Force near him
void TestChooseLowHealth( void )
{
	const float R = 100.0f;		// seconds since the last resume: far past the cooldown
	Check( ChooseLowHealth( 39.0f, 0, 1, R ) == LowHealthChoice::Flee, "low health 39: alone vs 1 -> flee" );
	Check( ChooseLowHealth( 40.0f, 0, 1, R ) == LowHealthChoice::None, "low health 40: not low -> none" );
	Check( ChooseLowHealth( 100.0f, 5, 1, R ) == LowHealthChoice::None, "low health 100 -> none" );
	Check( ChooseLowHealth( 10.0f, 1, 1, R ) == LowHealthChoice::Attack, "1 teammate vs 1 enemy -> attack" );
	Check( ChooseLowHealth( 10.0f, 1, 2, R ) == LowHealthChoice::Flee, "1 teammate vs 2 enemies -> flee" );
	Check( ChooseLowHealth( 10.0f, 2, 2, R ) == LowHealthChoice::Attack, "2 teammates vs 2 enemies -> attack" );
	Check( ChooseLowHealth( 10.0f, 2, 1, R ) == LowHealthChoice::Attack, "2 teammates vs 1 enemy -> attack" );
	Check( ChooseLowHealth( 10.0f, 3, 2, R ) == LowHealthChoice::Attack, "3 teammates vs 2 enemies -> attack" );
	Check( ChooseLowHealth( 10.0f, 0, 0, R ) == LowHealthChoice::None, "no enemy known -> none (the P15cf.10 rules go on)" );
	Check( ChooseLowHealth( 10.0f, 0, -1, R ) == LowHealthChoice::None, "a negative enemy count -> none" );
	Check( ChooseLowHealth( 10.0f, -2, 1, R ) == LowHealthChoice::Flee, "a negative teammate count is 0 -> flee" );
	Check( ChooseLowHealth( 10.0f, 0, 1, 11.9f ) == LowHealthChoice::None, "cooldown (11.9 s after a resume): 0 vs 1 -> no flee" );
	Check( ChooseLowHealth( 10.0f, 0, 1, 12.0f ) == LowHealthChoice::Flee, "12 s after a resume: 0 vs 1 -> flee" );
	Check( ChooseLowHealth( 10.0f, 2, 1, 0.0f ) == LowHealthChoice::Attack, "cooldown: 2 vs 1 -> attack" );
	Check( ChooseLowHealth( 10.0f, 1, 1, 5.0f ) == LowHealthChoice::Attack, "cooldown: 1 vs 1 -> attack" );
	Check( ChooseLowHealth( std::numeric_limits<float>::quiet_NaN(), 3, 1, R ) == LowHealthChoice::None, "a NaN health -> none" );
	Check( !strcmp( LowHealthChoiceName( LowHealthChoice::None ), "none" ) && !strcmp( LowHealthChoiceName( LowHealthChoice::Attack ), "attack" ) && !strcmp( LowHealthChoiceName( LowHealthChoice::Flee ), "flee" ), "low health choice names" );
	Check( kLowHealthEnemyM == 20.0f && kRevengeSeconds == 30.0f && kRevengeMax == 3, "low health constants: 20 m, 30 s, 3 positions" );
}

// P15cl.6 (L6.6): the full-health "2 or more aware" flee is skipped by a group that is not smaller
void TestAwareFleeStays( void )
{
	Check( AwareFleeStays( 2, 2 ) && AwareFleeStays( 3, 3 ) && AwareFleeStays( 4, 2 ), "aware flee: teammates >= aware -> stays" );
	Check( !AwareFleeStays( 1, 2 ) && !AwareFleeStays( 0, 2 ), "aware flee: fewer teammates than aware -> flees" );
	Check( !ShouldFlee( 100.0f, 0, 2, 5.0f ) && ShouldFlee( 100.0f, 0, 2, 12.0f ), "aware flee: ShouldFlee itself is unchanged (cooldown 12 s)" );
}

void TestFleeSpotAndResume( void )
{
	Check( !FleeSpotOk( 590.0f, false ), "flee spot: a path of 590 u (14.99 m) -> no" );
	Check( FleeSpotOk( 592.0f, false ), "flee spot: 592 u and out of sight -> yes" );
	Check( !FleeSpotOk( 592.0f, true ), "flee spot: 592 u but visible from an aware player -> no" );
	Check( !ShouldResume( 9.9f ) && ShouldResume( 10.0f ), "resume: 9.9 s of quiet -> wait, 10.0 s -> resume" );
}

void TestGhostStepRuns( void )
{
	// P15cf.11 (D30): a fleeing bot is never walk-capped; a non-fleeing bot keeps D10.3 / D10.6 / D10.9
	Check( GhostStepRuns( { true, false, false, false, false } ) == GhostRunWhy::Flee && Runs( GhostStepRuns( { true, false, false, false, false } )), "ghost step: fleeing with nothing else asking runs (never walk-capped)" );
	Check( GhostStepRuns( { true, false, false, true, false } ) == GhostRunWhy::Flee && GhostStepRuns( { true, true, true, false, false } ) == GhostRunWhy::Flee && GhostStepRuns( { true, true, true, true, true } ) == GhostRunWhy::Flee, "ghost step: fleeing beats rush, safe and attack" );
	Check( GhostStepRuns( { false, false, false, false, false } ) == GhostRunWhy::Walk && !Runs( GhostRunWhy::Walk ), "ghost step: nothing asks for a run: walk" );
	Check( GhostStepRuns( { false, true, false, false, false } ) == GhostRunWhy::Walk, "ghost step: safe but the 1 s hold is not over: walk" );
	Check( GhostStepRuns( { false, true, true, false, false } ) == GhostRunWhy::Safe, "ghost step: safe and the hold over: run (safe)" );
	Check( GhostStepRuns( { false, false, true, false, false } ) == GhostRunWhy::Walk, "ghost step: hold over but not safe: walk" );
	Check( GhostStepRuns( { false, false, false, true, false } ) == GhostRunWhy::Rush && GhostStepRuns( { false, false, false, false, true } ) == GhostRunWhy::Attack, "ghost step: rush runs, a safe attack runs" );
	Check( GhostStepRuns( { false, true, true, true, true } ) == GhostRunWhy::Attack && GhostStepRuns( { false, true, true, true, false } ) == GhostRunWhy::Rush, "ghost step: attack beats rush and safe, rush beats safe" );
	bool same = true;
	for( int m = 0; m < 16; m++ )
	{
		const bool safe = ( m & 1 ) != 0, hold = ( m & 2 ) != 0, rush = ( m & 4 ) != 0, atk = ( m & 8 ) != 0;
		same = same && Runs( GhostStepRuns( { false, safe, hold, rush, atk } )) == (( safe && hold ) || rush || atk );
	}
	Check( same, "ghost step: a non-fleeing bot keeps decision 26: the 16 combinations equal ( safe && hold ) || rush || attack" );
	Check( !strcmp( GhostRunWhyName( GhostRunWhy::Walk ), "walk" ) && !strcmp( GhostRunWhyName( GhostRunWhy::Safe ), "safe" ) && !strcmp( GhostRunWhyName( GhostRunWhy::Rush ), "rush-plant" )
		&& !strcmp( GhostRunWhyName( GhostRunWhy::Attack ), "attack" ) && !strcmp( GhostRunWhyName( GhostRunWhy::Flee ), "flee" ), "ghost step: the five reason words" );
}

void TestCarrierMustRush( void )
{
	Check( CarrierMustRush( 44.0f, 200.0f ), "carrier rush: 44 s left, a short path -> rush" );
	Check( !CarrierMustRush( 60.0f, 1650.0f ), "carrier rush: 60 s left, 1650 u (24 s walk + 10) -> walk" );
	Check( CarrierMustRush( 30.0f, 200.0f ), "carrier rush: 30 s left -> rush" );
	Check( CarrierMustRush( 50.0f, 3000.0f ), "carrier rush: 3000 u at 50 s (43.6 + 10 = 53.6 > 50) -> rush" );
	Check( !CarrierMustRush( 45.0f, 100.0f ), "carrier rush: exactly 45 s with a short path -> walk" );
	Check( !CarrierMustRush( std::numeric_limits<float>::quiet_NaN(), 100.0f ), "carrier rush: a NaN time -> walk" );
	Check( !strcmp( OpportunityName( Opportunity::GhostCharge ), "ghost-charge" ), "ghost charge: the opportunity name" );
}

// ---- P15cg.1: the no-progress rule, the failed stretch, the ladder ----
void TestNoProgressWatch( void )
{
	using namespace tf_bot_reroute;
	const LinkRef L1 = { 1, 2 };
	Watch w;
	bool hit = false;
	float t = 0.0f;
	Note( w, 7, 500.0f, L1, true, 0.0f );
	for( int i = 0; i < 79; i++ ) { hit = hit || Note( w, 7, 480.0f, L1, true, 0.1f ); t += 0.1f; }
	Check( !hit, "no-progress: 7.9 s counted with the route 20 u shorter (under 1 m) -> not yet" );
	Check( Note( w, 7, 480.0f, L1, true, 0.1f ), "no-progress: 8.0 s counted -> no progress" );
	Check( w.counted == 0.0f && w.best == 480.0f, "no-progress: the watch restarts after the report" );
	Note( w, 7, 480.0f, { 5, 6 }, true, 0.1f );
	Check( w.atBest.from == 5 && w.now.from == 5, "no-progress: after a report the old failed links are not kept (the link of the best is re-based)" );
	Reset( w );
	Note( w, 7, 500.0f, L1, true, 0.0f );
	for( int i = 0; i < 7; i++ ) Note( w, 7, 500.0f, L1, true, 1.0f );
	Note( w, 7, 460.0f, { 2, 3 }, true, 0.0f );
	hit = false;
	for( int i = 0; i < 7; i++ ) hit = hit || Note( w, 7, 460.0f, { 2, 3 }, true, 1.0f );
	Check( !hit && w.atBest.from == 2, "no-progress: a 40 u drop at 7 s restarts the clock (nothing at 8 s)" );
	Check( Note( w, 7, 460.0f, { 2, 3 }, true, 1.0f ), "no-progress: 8 s after the drop -> triggers" );
	Reset( w );
	Note( w, 7, 500.0f, L1, true, 0.0f );
	hit = false;
	for( int i = 0; i < 20; i++ ) hit = hit || Note( w, 7, 500.0f, L1, false, 1.0f );
	Check( !hit && w.counted == 0.0f, "no-progress: 20 s that do not count (hold, fight, wait, lift) -> nothing" );
	for( int i = 0; i < 5; i++ ) Note( w, 7, 500.0f, L1, true, 1.0f );
	for( int i = 0; i < 10; i++ ) Note( w, 7, 500.0f, L1, false, 1.0f );
	Check( Near( w.counted, 5.0f ) && Note( w, 7, 500.0f, L1, true, 3.0f ), "no-progress: the counted time is kept while paused (5 + 3 s triggers)" );
	Reset( w );
	Note( w, 7, 500.0f, L1, true, 0.0f );
	for( int i = 0; i < 7; i++ ) Note( w, 7, 500.0f, L1, true, 1.0f );
	hit = Note( w, 8, 500.0f, L1, true, 1.0f );
	Check( !hit && w.goal == 8 && w.counted == 0.0f, "no-progress: a goal change at 7 s restarts the watch" );
	Reset( w );
	Note( w, 7, 500.0f, L1, true, 0.0f );
	for( int i = 0; i < 4; i++ ) Note( w, 7, 500.0f, L1, true, 1.0f );
	Rebase( w, 900.0f );
	hit = false;
	for( int i = 0; i < 3; i++ ) hit = hit || Note( w, 7, 900.0f, L1, true, 1.0f );
	Check( !hit && Note( w, 7, 900.0f, L1, true, 1.0f ), "no-progress: a re-plan to a longer route keeps the counted time (triggers at 8 s total)" );
	Reset( w );
	Note( w, 7, 500.0f, L1, true, 0.0f );
	Note( w, 7, 500.0f, L1, true, 4.0f );
	Note( w, 7, std::numeric_limits<float>::quiet_NaN(), L1, true, 4.0f );
	Check( Near( w.counted, 4.0f ) && w.best == 500.0f, "no-progress: a NaN remaining changes nothing" );
	Reset( w );
	float rem = 1000.0f;
	hit = false;
	Note( w, 7, rem, L1, true, 0.0f );
	for( int i = 0; i < 100; i++ ) { rem -= 5.0f; hit = hit || Note( w, 7, rem, L1, true, 0.1f ); }
	Check( !hit, "no-progress: a bot falling or climbing toward the goal (50 u/s) never triggers" );
}

void TestFailedStretch( void )
{
	using namespace tf_bot_reroute;
	LinkRef out[kMaxFailedLinks];
	Watch w;
	w.atBest = w.now = { 3, 4 };
	Check( FailedStretch( w, out ) == 1 && out[0].from == 3 && out[0].to == 4, "failed stretch: the same link at best and now -> 1 link" );
	w.now = { 4, 5 };
	Check( FailedStretch( w, out ) == 2 && out[1].from == 4, "failed stretch: two links -> 2" );
	w.atBest = { -1, 3 };
	Check( FailedStretch( w, out ) == 1 && out[0].from == 4, "failed stretch: a link with no start node is dropped" );
	w.now = { -1, -1 };
	Check( FailedStretch( w, out ) == 0, "failed stretch: no link -> 0" );
}

void TestLadder( void )
{
	using namespace tf_bot_reroute;
	Ladder l;
	Facts f = { false, true, true };
	Check( Next( l, 5, f, 10.0f ) == Step::Reroute, "ladder: a route that avoids the failed links -> Reroute" );
	f = { false, false, true };
	Check( Next( l, 5, f, 10.0f ) == Step::OtherTarget, "ladder: no such route, another target of the mission -> OtherTarget" );
	f = { false, false, false };
	Check( Next( l, 5, f, 10.0f ) == Step::Retry && l.retried, "ladder: no route, no other target -> Retry once" );
	f = { true, false, false };
	Check( Next( l, 5, f, 11.0f ) == Step::None && l.retried, "ladder: a busy search decides nothing and changes nothing" );
	f = { false, false, false };
	Check( Next( l, 5, f, 20.0f ) == Step::Wait && Near( l.waitUntil, 25.0f ) && Waiting( l, 24.9f ) && !Waiting( l, 25.0f ), "ladder: after the retry -> Wait 5 s" );
	f = { false, true, false };
	Check( Next( l, 5, f, 26.0f ) == Step::Reroute, "ladder: the cycle starts over after the wait" );
	f = { false, false, false };
	Next( l, 5, f, 30.0f );
	Check( l.retried && Next( l, 6, f, 31.0f ) == Step::Retry && l.goal == 6, "ladder: a goal change resets the ladder (a new Retry)" );
	LinkRef links[6] = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { -1, 7 } };
	Ladder k;
	AddLinks( k, links, 6 );
	Check( k.nLinks == kMaxLadderLinks && k.links[0].from == 2 && k.links[3].from == 5, "ladder: AddLinks keeps at most 4, the oldest dropped, a link with no start never kept" );
	AddLinks( k, links + 4, 1 );
	Check( k.nLinks == kMaxLadderLinks, "ladder: a link already kept is not added twice" );
}

void TestWalkKindNames( void )
{
	using namespace tf_bot_reroute;
	bool ok = true;
	for( int a = 0; a < (int)WalkKind::Count; a++ )
	{
		const char *na = WalkKindName( (WalkKind)a );
		ok = ok && na && na[0] && strcmp( na, "?" );
		for( int b = a + 1; b < (int)WalkKind::Count; b++ )
			ok = ok && strcmp( na, WalkKindName( (WalkKind)b ));
	}
	Check( ok, "walk kinds: every kind has a distinct name" );
	Check( !strcmp( StepName( Step::Reroute ), "reroute" ) && !strcmp( StepName( Step::OtherTarget ), "other-target" ) && !strcmp( StepName( Step::Wait ), "wait" ), "walk kinds: the step names" );
}

// ---- P15ci.5: the human bots of a Zombie match ----
void TestZombieHuntQuiet( void )
{
	Check( !strcmp( ZombieTraitName( Personality::Normal ), "neutral" ) && !strcmp( ZombieTraitName( Personality::Rusher ), "aggressive" ) && !strcmp( ZombieTraitName( Personality::Careful ), "defensive" ) && !strcmp( ZombieTraitName( (Personality)9 ), "?" ), "zombie traits: neutral, aggressive, defensive (Z26), anything else ?" );
	Check( Near( HuntQuietFor( Personality::Rusher ), 45.0f ) && HuntQuietFor( Personality::Normal ) < 0.0f && HuntQuietFor( Personality::Careful ) < 0.0f && kHuntQuietS == 45.0f, "hunt quiet: an aggressive bot waits 45 s, neutral and defensive never hunt (HG1, HG2)" );
	Check( !HuntDue( Personality::Rusher, 44.9f, true ) && HuntDue( Personality::Rusher, 45.0f, true ) && HuntDue( Personality::Rusher, 300.0f, true ), "hunt due: an aggressive bot at 44.9 s no, at 45 s yes" );
	Check( !HuntDue( Personality::Rusher, 100.0f, false ), "hunt due: not while the bot is not settled at its place" );
	Check( !HuntDue( Personality::Rusher, NAN, true ) && !HuntDue( Personality::Rusher, -1.0f, true ) && !HuntDue( Personality::Rusher, 0.0f, true ), "hunt due: NaN, negative or zero quiet time is not due" );
	bool never = true;
	const float at[4] = { 0.0f, 45.0f, 1000.0f, 1e9f };
	for( int i = 0; i < 4; i++ )
		never = never && !HuntDue( Personality::Normal, at[i], true ) && !HuntDue( Personality::Careful, at[i], true ) && !HuntDue( Personality::Normal, at[i], true, 5.0f ) && !HuntDue( Personality::Careful, at[i], true, 5.0f );
	Check( never, "hunt due: neutral and defensive never hunt (at 0, 45, 1000 s), with or without the test override" );
	Check( HuntDue( Personality::Rusher, 5.0f, true, 5.0f ) && !HuntDue( Personality::Rusher, 4.9f, true, 5.0f ) && !HuntDue( Personality::Rusher, 44.0f, true, NAN ) && HuntDue( Personality::Rusher, 45.0f, true, NAN ) && HuntDue( Personality::Rusher, 45.0f, true, -3.0f ), "hunt due: the test override replaces the quiet time; NaN or negative keeps the real 45 s" );
	Check( !strcmp( HumanRoleName( HumanRole::Hunter ), "hunter" ) && !strcmp( HumanRoleName( HumanRole::Holder ), "holder" ) && !strcmp( HumanRoleName( HumanRole::None ), "none" ), "human role names" );
}

void TestHuntOver( void )
{
	Check( HuntOver( false, false, 0.0f ) && HuntOver( false, true, 0.0f ) && HuntOver( false, false, NAN ), "hunt over: the target is dead" );
	Check( HuntOver( true, true, kHuntOverLostS ) && HuntOver( true, true, 60.0f ) && !HuntOver( true, true, kHuntOverLostS - 0.1f ) && !HuntOver( true, true, 0.0f ), "hunt over: fought and 10 s with no zombie seen, not at 9.9 s" );
	Check( !HuntOver( true, false, 60.0f ) && !HuntOver( true, false, 1000.0f ), "hunt over: a bot that has not fought is still walking to it" );
	Check( !HuntOver( true, true, NAN ) && !HuntOver( true, true, -5.0f ), "hunt over: NaN or a negative time is not over" );
	Check( HuntOver( true, false, 0.0f, kHuntGiveUpS ) && HuntOver( true, false, 0.0f, 600.0f ) && !HuntOver( true, false, 0.0f, kHuntGiveUpS - 0.1f ) && !HuntOver( true, false, 0.0f, NAN ), "hunt over: a hunt that never fought ends at 90 s (a target no route leads to), not at 89.9 s, NaN no" );
	Check( !HuntOver( true, true, 0.0f, 600.0f ) && HuntOver( false, false, 0.0f, 0.0f ) && kHuntGiveUpS == 90.0f, "hunt over: the hunt age does not end a hunt that is fighting; the target's death always does" );
}

void TestOverlookAndRoom( void )
{
	const float one[16] = { -1, -1, -1, -1, -1, -1, -1, 160.0f, -1, -1, -1, -1, -1, -1, -1, -1 };
	Check( Near( OverlookDropU( one, 16 ), 160.0f ), "overlook: one open drop of 160 u" );
	const float none[4] = { -1, -1, -1, -1 };
	Check( OverlookDropU( none, 4 ) == 0.0f, "overlook: every direction blocked -> 0" );
	const float nanOne[4] = { NAN, 120.0f, NAN, -1 };
	Check( Near( OverlookDropU( nanOne, 4 ), 120.0f ), "overlook: a NaN entry is skipped" );
	const float several[5] = { 100.0f, 300.0f, 220.0f, -1, 96.0f };
	Check( Near( OverlookDropU( several, 5 ), 300.0f ), "overlook: the largest of several" );
	Check( OverlookDropU( nullptr, 5 ) == 0.0f && OverlookDropU( several, 0 ) == 0.0f && OverlookDropU( several, -3 ) == 0.0f, "overlook: no list or no count -> 0" );
	Check( !HasRoom( 2, 8 ) && HasRoom( 3, 8 ) && HasRoom( 8, 8 ) && HasRoom( 4, 4 ), "room: 2 of 8 no, 3 of 8 yes, 8 of 8, 4 of 4" );
	Check( !HasRoom( -1, 8 ) && !HasRoom( 9, 8 ) && !HasRoom( 3, 0 ) && !HasRoom( 3, -8 ) && !HasRoom( 0, 0 ), "room: a negative or too large count is false" );
	Check( FewWaysIn( 0.0f ) && FewWaysIn( 0.5f ) && FewWaysIn( 4.0f ) && !FewWaysIn( 4.1f ) && !FewWaysIn( 6.5f ) && !FewWaysIn( -1.0f ) && !FewWaysIn( NAN ), "few ways in: 0 to 4 yes, 4.1, 6.5, negative, NaN no" );
	Check( Near( WaysIn( 2, 1 ), 2.5f ) && WaysIn( 0, 0 ) == 0.0f && Near( WaysIn( 0, 1 ), 0.5f ) && Near( WaysIn( 5, 0 ), 5.0f ), "ways in: a walk link counts 1, a jump 0.5" );
	Check( WaysIn( -1, 0 ) == -1.0f && WaysIn( 0, -2 ) == -1.0f, "ways in: a negative count -> -1" );
}

void TestHighGroundScore( void )
{
	Check( HighGroundScore( 95.9f, 0.0f ) < 0.0f && HighGroundScore( 96.0f, 0.0f ) >= 0.0f && HighGroundScore( 0.0f, 0.0f ) < 0.0f, "high ground score: below 96 u is not high ground, 96 u is" );
	Check( HighGroundScore( 192.0f, 2.0f ) > HighGroundScore( 120.0f, 2.0f ) && HighGroundScore( 384.0f, 2.0f ) > HighGroundScore( 300.0f, 2.0f ), "high ground score: higher is better up to 384 u" );
	Check( Near( HighGroundScore( 384.0f, 2.0f ), HighGroundScore( 900.0f, 2.0f )), "high ground score: equal above 384 u" );
	Check( HighGroundScore( 200.0f, 1.0f ) > HighGroundScore( 200.0f, 3.0f ) && Near( HighGroundScore( 200.0f, 8.0f ), HighGroundScore( 200.0f, 40.0f )), "high ground score: fewer ways in is better, equal from 8" );
	Check( HighGroundScore( 320.0f, 0.5f ) > HighGroundScore( 160.0f, 5.0f ) && Near( HighGroundScore( 320.0f, 0.5f ), 320.0f / 48.0f + 7.5f ), "high ground score: the balcony (320 u, 0.5 ways) beats a street over a market (160 u, 5 ways)" );
	Check( HighGroundScore( NAN, 1.0f ) < 0.0f && HighGroundScore( 200.0f, NAN ) < 0.0f && HighGroundScore( 200.0f, -1.0f ) < 0.0f, "high ground score: NaN or negative ways < 0" );
}

void TestHighSpotAssignment( void )
{
	// spot 0: the best score, only bot 3 reaches it; spot 1: three bots reach it; spot 2: a lower score, bots 0..2
	const GroupPos cand[3] = { { 0, 0, 0 }, { 1000, 0, 0 }, { 2000, 0, 0 } };
	const float score[3] = { 14.0f, 8.0f, 6.0f };
	const float bud[4] = { 1500.0f, 1500.0f, 1500.0f, 1500.0f };
	const float inf = -1.0f;
	const float cost[12] = {
		inf, 400.0f, 300.0f,		// bot 0
		inf, 300.0f, 500.0f,		// bot 1
		inf, 500.0f, 200.0f,		// bot 2
		900.0f, inf, inf };		// bot 3
	int spot[4] = { -1, -1, -1, -1 };
	int n = AssignHighSpots( cost, 4, 3, cand, score, bud, kGroupMax, 6.0f * kUnitsPerMeter, nullptr, 0, spot );
	Check( n == 4 && spot[3] == 0 && spot[0] == 1 && spot[1] == 1 && spot[2] == 1, "high spots: the best score first even when a lower spot is reachable by more bots" );
	int s2[4] = { -1, -1, -1, -1 };
	const float score2[3] = { 5.0f, 9.0f, 7.0f };
	n = AssignHighSpots( cost, 4, 3, cand, score2, bud, 2, 6.0f * kUnitsPerMeter, nullptr, 0, s2 );
	Check( n == 4 && s2[0] == 1 && s2[1] == 1 && s2[2] == 2 && s2[3] == 0, "high spots: at most maxPerSpot, the cheapest routes first, then the next best spot" );
	const float tight[4] = { 450.0f, 350.0f, 550.0f, 850.0f };
	int s3[4] = { -1, -1, -1, -1 };
	n = AssignHighSpots( cost, 4, 3, cand, score, tight, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s3 );
	Check( s3[3] == -1 && s3[1] == 1 && s3[0] == 1 && s3[2] == 1 && n == 3, "high spots: a bot over its budget is left for the next tier (-1)" );
	int s4[4] = { -1, -1, -1, -1 };
	const GroupPos taken[1] = { { 1000, 100, 0 } };
	n = AssignHighSpots( cost, 4, 3, cand, score, bud, 4, 6.0f * kUnitsPerMeter, taken, 1, s4 );
	Check( s4[0] != 1 && s4[1] != 1 && s4[2] == 2 && s4[3] == 0, "high spots: a spot within the separation of a taken one is skipped" );
	int s5[4] = { -1, -1, -1, -1 };
	const GroupPos close[3] = { { 0, 0, 0 }, { 100, 0, 0 }, { 2000, 0, 0 } };
	n = AssignHighSpots( cost, 4, 3, close, score, bud, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s5 );
	Check( s5[3] == 0 && s5[0] == 2 && s5[1] == 2 && s5[2] == 2, "high spots: the next spot is at least the separation from the one given" );
	int s6[4] = { -1, 0, -1, -1 };
	n = AssignHighSpots( cost, 4, 3, cand, score, bud, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s6 );
	Check( s6[1] == 0 && s6[3] == -1 && s6[0] == 1 && s6[2] == 1 && n == 2, "high spots: an earlier assignment is kept and its spot not offered again" );
	int s7[4] = { -1, -1, -1, -1 };
	Check( AssignHighSpots( nullptr, 4, 3, cand, score, bud, 4, 100.0f, nullptr, 0, s7 ) == 0 && AssignHighSpots( cost, 0, 3, cand, score, bud, 4, 100.0f, nullptr, 0, s7 ) == 0 && AssignHighSpots( cost, 4, 0, cand, score, bud, 4, 100.0f, nullptr, 0, s7 ) == 0 && AssignHighSpots( cost, 4, 3, cand, score, bud, 0, 100.0f, nullptr, 0, s7 ) == 0 && AssignHighSpots( cost, 4, 3, cand, score, bud, 4, 100.0f, nullptr, 0, nullptr ) == 0, "high spots: null or zero inputs return 0" );
	const float nanScore[3] = { NAN, -1.0f, 3.0f };
	int s8[4] = { -1, -1, -1, -1 };
	n = AssignHighSpots( cost, 4, 3, cand, nanScore, bud, 4, 100.0f, nullptr, 0, s8 );
	Check( n == 3 && s8[3] == -1 && s8[0] == 2, "high spots: a NaN or negative spot score is never used" );
}

void TestLateWalk( void )
{
	Check( KeepWalkingToSpot( 0.0f ) && KeepWalkingToSpot( 14.9f ) && !KeepWalkingToSpot( 15.0f ) && !KeepWalkingToSpot( 60.0f ), "late walk: 0 to 14.9 s after the countdown yes, 15 s no" );
	Check( !KeepWalkingToSpot( -0.1f ) && !KeepWalkingToSpot( NAN ) && kLateWalkS == 15.0f, "late walk: before the end or NaN no" );
}

void TestZombieDrift( void )
{
	Check( DriftedTrait( Personality::Normal, 0 ) == Personality::Normal && DriftedTrait( Personality::Normal, 1 ) == Personality::Normal, "drift: a neutral bot infected in 0 or 1 round stays neutral" );
	Check( DriftedTrait( Personality::Normal, 2 ) == Personality::Careful && DriftedTrait( Personality::Normal, 3 ) == Personality::Careful && DriftedTrait( Personality::Normal, 100 ) == Personality::Careful, "drift: neutral -> defensive from 2 infected rounds (Z28)" );
	Check( DriftedTrait( Personality::Normal, -1 ) == Personality::Normal, "drift: a negative count changes nothing" );
	bool ok = true;
	for( int r = 0; r < 6; r++ )
		ok = ok && DriftedTrait( Personality::Rusher, r ) == Personality::Rusher && DriftedTrait( Personality::Careful, r ) == Personality::Careful;
	Check( ok, "drift: aggressive and defensive bots never change" );
	Check( kDriftInfectedRounds == 2, "drift: the threshold is 2 rounds" );
}

void TestCampSpotScore( void )
{
	const float run = 147.5f;
	const float base = CampSpotScore( 96.0f, 3, 1000.0f, 20.0f, run );
	Check( base > 0.0f, "camp spot: a reachable spot scores above 0" );
	Check( CampSpotScore( 192.0f, 3, 1000.0f, 20.0f, run ) > base && CampSpotScore( 0.0f, 3, 1000.0f, 20.0f, run ) < base, "camp spot: higher ground scores better" );
	Check( CampSpotScore( 96.0f, 1, 1000.0f, 20.0f, run ) > base && CampSpotScore( 96.0f, 6, 1000.0f, 20.0f, run ) < base, "camp spot: fewer ways in score better" );
	Check( CampSpotScore( 96.0f, 3, 500.0f, 20.0f, run ) > base, "camp spot: a nearer spot scores better" );
	Check( CampSpotScore( 96.0f, 3, run * 20.0f + 1.0f, 20.0f, run ) < 0.0f && CampSpotScore( 96.0f, 3, run * 20.0f, 20.0f, run ) >= 0.0f, "camp spot: a spot the run cannot reach in the countdown is < 0, exactly reachable is not" );
	Check( CampSpotScore( 1000.0f, 3, 1000.0f, 20.0f, run ) == CampSpotScore( 384.0f, 3, 1000.0f, 20.0f, run ), "camp spot: the height gain counts up to 8 m" );
	Check( CampSpotScore( 96.0f, 20, 1000.0f, 20.0f, run ) == CampSpotScore( 96.0f, 8, 1000.0f, 20.0f, run ), "camp spot: at most 8 ways in count" );
	Check( CampSpotScore( -50.0f, 3, 1000.0f, 20.0f, run ) == CampSpotScore( 0.0f, 3, 1000.0f, 20.0f, run ), "camp spot: a spot below the spawn counts no height" );
	Check( CampSpotScore( NAN, 3, 1000.0f, 20.0f, run ) < 0.0f && CampSpotScore( 96.0f, 3, NAN, 20.0f, run ) < 0.0f && CampSpotScore( 96.0f, 3, 1000.0f, NAN, run ) < 0.0f && CampSpotScore( 96.0f, 3, 1000.0f, 20.0f, NAN ) < 0.0f, "camp spot: a NaN input is unusable (< 0)" );
	Check( CampSpotScore( 96.0f, -1, 1000.0f, 20.0f, run ) < 0.0f && CampSpotScore( 96.0f, 3, -5.0f, 20.0f, run ) < 0.0f && CampSpotScore( 96.0f, 3, 1000.0f, 0.0f, run ) < 0.0f && CampSpotScore( 96.0f, 3, 1000.0f, 20.0f, 0.0f ) < 0.0f, "camp spot: negative ways or path, no time or no speed are unusable" );
}

void TestIsGrouped( void )
{
	Check( !IsGrouped( 0 ) && !IsGrouped( 1 ) && IsGrouped( 2 ) && IsGrouped( 3 ) && !IsGrouped( -1 ), "grouped: at least 2 other humans within 6 m" );
	Check( kGroupRadiusM == 6.0f && kGroupMax == 4 && kGroupedMates == 2, "grouped: the constants are 6 m, groups of 4, 2 mates" );
}

void TestBackAway( void )
{
	const float m = kUnitsPerMeter;
	Check( BackAway( 7.9f * m, true, false ) && !BackAway( 8.1f * m, true, false ), "back away: 7.9 m yes, 8.1 m no" );
	Check( !BackAway( 7.9f * m, false, false ), "back away: never when the step behind is not floor" );
	Check( !BackAway( 7.9f * m, true, true ), "back away: never into another zombie behind" );
	Check( BackAway( 0.5f * m, true, false ), "back away: a zombie in touch" );
	Check( !BackAway( NAN, true, false ) && !BackAway( -1.0f, true, false ) && !BackAway( 8.0f * m, true, false ), "back away: NaN, negative and exactly 8 m do not" );
}

void TestZombieModeWant( void )
{
	using namespace tf_trigger;
	const int famas = kSemi | kFullAuto | kBurst, m4 = kSemi | kFullAuto;
	Check( ZombieModeWant( WeaponKind::Rifle, false, famas, 0.1f ).mode == kBurst && ZombieModeWant( WeaponKind::Smg, false, famas, 0.1f ).mode == kBurst, "zombie mode: a rifle or SMG with burst, alone, fires burst" );
	Check( ZombieModeWant( WeaponKind::Rifle, false, m4, 0.1f ).mode == kSemi && ZombieModeWant( WeaponKind::Rifle, false, kSemi, 0.1f ).mode == kSemi, "zombie mode: no burst, alone: semi" );
	const ModeWant a2 = ZombieModeWant( WeaponKind::Rifle, false, kFullAuto, 0.2f ), a3 = ZombieModeWant( WeaponKind::Rifle, false, kFullAuto, 0.7f ), an = ZombieModeWant( WeaponKind::Rifle, false, kFullAuto, NAN );
	Check( a2.mode == kFullAuto && a2.shortBurst == 2 && a3.mode == kFullAuto && a3.shortBurst == 3 && an.shortBurst == 3, "zombie mode: auto-only, alone: short bursts of 2 (roll < 0.5), 3 otherwise, NaN 3" );
	Check( ZombieModeWant( WeaponKind::Rifle, true, famas, 0.1f ).mode == kFullAuto && ZombieModeWant( WeaponKind::Smg, true, m4, 0.1f ).mode == kFullAuto && ZombieModeWant( WeaponKind::Rifle, true, kFullAuto, 0.1f ).shortBurst == 0, "zombie mode: grouped fires full auto, no short burst" );
	Check( ZombieModeWant( WeaponKind::Rifle, true, kSemi, 0.1f ).mode == 0 && ZombieModeWant( WeaponKind::Rifle, true, kBurst, 0.1f ).mode == 0, "zombie mode: grouped with no full auto leaves the mode" );
	Check( ZombieModeWant( WeaponKind::Rifle, false, 0, 0.1f ).mode == 0, "zombie mode: no supported mode asks nothing" );
	bool ok = true;
	const WeaponKind other[5] = { WeaponKind::Shotgun, WeaponKind::Pistol, WeaponKind::Marksman, WeaponKind::Sniper, WeaponKind::Other };
	for( int i = 0; i < 5; i++ )
		ok = ok && ZombieModeWant( other[i], false, famas, 0.1f ).mode == 0 && ZombieModeWant( other[i], true, famas, 0.1f ).mode == 0;
	Check( ok, "zombie mode: shotgun, pistol, marksman, sniper and other keep today's rules (mode 0)" );
}

void TestZombieGroups( void )
{
	GroupPos p[9];
	for( int i = 0; i < 9; i++ )
		p[i] = { (float)( i < 4 ? i * 40 : ( i < 8 ? 5000 + i * 40 : 20000 ) ), 0.0f, 0.0f };
	int g[9];
	const int n = MakeGroups( p, 9, g );
	int count[4] = { 0, 0, 0, 0 };
	for( int i = 0; i < 9; i++ )
		count[g[i] < 4 ? g[i] : 3]++;
	Check( n == 3 && count[0] == 4 && count[1] == 4 && count[2] == 1 && g[0] == g[3] && g[4] == g[7] && g[8] == 2, "groups: 9 bots in 3 clusters make groups of 4, 4 and 1 by nearness" );
	GroupPos q[6];
	for( int i = 0; i < 6; i++ )
		q[i] = { (float)( i * 10 ), 0.0f, 0.0f };
	int h[6];
	Check( MakeGroups( q, 6, h ) == 2 && h[0] == 0 && h[3] == 0 && h[4] == 1 && h[5] == 1, "groups: never more than 4 in a group" );
	Check( MakeGroups( nullptr, 3, h ) == 0 && MakeGroups( q, 0, h ) == 0 && MakeGroups( q, 6, nullptr ) == 0, "groups: no input, no groups" );
}

void TestGrenadeHumanGuard( void )
{
	const float in[2] = { 300.0f, 100.0f }, out[2] = { 300.0f, 400.0f };
	Check( GrenadeHumanGuard( out, 2, 240.0f ) && !GrenadeHumanGuard( in, 2, 240.0f ), "grenade guard: a human within the radius of the aim point blocks the throw" );
	Check( !GrenadeHumanGuard( out, 2, 400.0f ) && GrenadeHumanGuard( out, 0, 240.0f ) && GrenadeHumanGuard( nullptr, 2, 240.0f ), "grenade guard: exactly the radius blocks, no humans or no list allow" );
	const float nan[1] = { NAN };
	Check( !GrenadeHumanGuard( nan, 1, 240.0f ), "grenade guard: an unknown distance blocks" );
}

// P15ci.5b (gap 2): the spot is chosen first and every bot is assigned to a spot it can reach in the countdown
// Task zombie-bot-group-4: the meeting point of a bot and its nearest mates
void TestMeetingCentre( void )
{
	const GroupPos b[5] = { { 0, 0, 0 }, { 100, 0, 0 }, { 0, 300, 0 }, { 1000, 0, 0 }, { 5000, 5000, 90 } };
	GroupPos c = { -1, -1, -1 };
	int used = 0;
	Check( MeetingCentre( b, 5, 0, 1, c, &used ) && c.x == 50.0f && c.y == 0.0f && c.z == 0.0f && used == 2, "meeting centre: a bot and its nearest mate: the midpoint" );
	Check( MeetingCentre( b, 5, 0, 2, c, &used ) && fabsf( c.x - 100.0f / 3.0f ) < 0.01f && fabsf( c.y - 100.0f ) < 0.01f && used == 3, "meeting centre: three bots: the centre of the seed and its two nearest" );
	Check( MeetingCentre( b, 5, 0, 3, c, &used ) && fabsf( c.x - 275.0f ) < 0.01f && fabsf( c.y - 75.0f ) < 0.01f && used == 4, "meeting centre: four bots (the largest group): the fourth is the next nearest, not the farthest" );
	Check( MeetingCentre( b, 5, 4, 1, c, nullptr ) && c.z > 44.0f && c.z < 46.0f, "meeting centre: the seed may be the lone far bot, no `used` asked" );
	Check( !MeetingCentre( b, 5, 0, 4, c, &used ) && !MeetingCentre( b, 5, 0, kGroupMax, c, &used ), "meeting centre: more mates than a group holds (kGroupMax - 1): no" );
	Check( !MeetingCentre( b, 5, 0, 0, c, &used ) && !MeetingCentre( b, 5, 0, -1, c, &used ), "meeting centre: no mates: no" );
	Check( !MeetingCentre( b, 2, 0, 2, c, &used ) && MeetingCentre( b, 2, 1, 1, c, &used ) && c.x == 50.0f, "meeting centre: fewer other bots than mates: no; two bots: the midpoint" );
	Check( !MeetingCentre( nullptr, 5, 0, 1, c, &used ) && !MeetingCentre( b, 0, 0, 1, c, &used ) && !MeetingCentre( b, 5, -1, 1, c, &used ) && !MeetingCentre( b, 5, 5, 1, c, &used ) && !MeetingCentre( b, 65, 0, 1, c, &used ), "meeting centre: no bots, a seed out of range or too many bots: no" );
	const GroupPos nan[2] = { { 0, 0, 0 }, { NAN, 0, 0 } };
	Check( !MeetingCentre( nan, 2, 0, 1, c, &used ), "meeting centre: a NaN position: no" );
	Check( kGroupMax == 4, "groups hold up to 4 human bots" );
}

void TestSpotAssignment( void )
{
	Check( SpotBudgetU( 133.0f, 20.0f ) == 133.0f * kSpotTravelShare * ( 20.0f - kSpotStartupS ), "spot budget: the run speed, the travel share, the countdown after the start-up" );
	Check( SpotBudgetU( 133.0f, kSpotStartupS ) == 0.0f && SpotBudgetU( 133.0f, 1.0f ) == 0.0f && SpotBudgetU( 0.0f, 20.0f ) == 0.0f && SpotBudgetU( NAN, 20.0f ) == 0.0f && SpotBudgetU( 133.0f, NAN ) == 0.0f && SpotBudgetU( -5.0f, 20.0f ) == 0.0f, "spot budget: no time, no speed or NaN: 0" );
	Check( ArrivedAtPlace( 20.0f, 150.0f, 0.0f, 32.0f ) && ArrivedAtPlace( 32.0f, 150.0f, 0.0f, 32.0f ) && !ArrivedAtPlace( 33.0f, 150.0f, 0.0f, 32.0f ), "arrived at the place: within the arrival radius, running or not" );
	Check( ArrivedAtPlace( 60.0f, 5.0f, kBlockedArriveS, 32.0f ) && !ArrivedAtPlace( 60.0f, 5.0f, kBlockedArriveS - 0.1f, 32.0f ) && !ArrivedAtPlace( 60.0f, 80.0f, 5.0f, 32.0f ), "arrived at the place: held up (slow) near it for a second counts, a runner or a short wait does not" );
	Check( ArrivedAtPlace( kBlockedArriveM * kUnitsPerMeter, 0.0f, 2.0f, 32.0f ) && !ArrivedAtPlace( kBlockedArriveM * kUnitsPerMeter + 5.0f, 0.0f, 9.0f, 32.0f ), "arrived at the place: held up counts only within kBlockedArriveM" );
	Check( !ArrivedAtPlace( NAN, 0.0f, 9.0f, 32.0f ) && !ArrivedAtPlace( -1.0f, 0.0f, 9.0f, 32.0f ) && !ArrivedAtPlace( 60.0f, NAN, 9.0f, 32.0f ) && !ArrivedAtPlace( 60.0f, 0.0f, NAN, 32.0f ), "arrived at the place: NaN or a negative distance is not arrived" );
	// 5 bots, 3 spots: spot 0 is far from everyone but bot 4, spots 1 and 2 are near bots 0..3
	const GroupPos cand[3] = { { 0, 0, 0 }, { 1000, 0, 0 }, { 2000, 0, 0 } };
	const float score[3] = { 9.0f, 5.0f, 4.0f };
	const float bud[5] = { 1500.0f, 1500.0f, 1500.0f, 1500.0f, 1500.0f };
	const float inf = -1.0f;
	const float cost[15] = {
		inf, 400.0f, 1400.0f,		// bot 0
		inf, 300.0f, 1300.0f,		// bot 1
		inf, 500.0f, 1000.0f,		// bot 2
		inf, 600.0f, 1600.0f,		// bot 3 (spot 2 is over its budget)
		200.0f, inf, inf };		// bot 4
	int spot[5] = { -1, -1, -1, -1, -1 };
	int n = AssignSpots( cost, 5, 3, cand, score, bud, kGroupMax, 6.0f * kUnitsPerMeter, nullptr, 0, spot );
	Check( n == 5 && spot[4] == 0 && spot[0] == 1 && spot[1] == 1 && spot[2] == 1 && spot[3] == 1, "assign spots: the spot with the most reachable bots first, at most 4, the cheapest routes first" );
	int s2[5] = { -1, -1, -1, -1, -1 };
	n = AssignSpots( cost, 5, 3, cand, score, bud, 2, 6.0f * kUnitsPerMeter, nullptr, 0, s2 );
	Check( n == 4 && s2[1] == 1 && s2[0] == 1 && s2[4] == 0 && s2[2] == 2 && s2[3] == -1, "assign spots: a group of 2 at most: the cheapest two take spot 1, the next takes spot 2" );
	const float tight[5] = { 350.0f, 250.0f, 450.0f, 550.0f, 250.0f };
	int s3[5] = { -1, -1, -1, -1, -1 };
	n = AssignSpots( cost, 5, 3, cand, score, tight, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s3 );
	Check( n == 1 && s3[4] == 0 && s3[0] == -1 && s3[1] == -1 && s3[2] == -1 && s3[3] == -1, "assign spots: a bot never goes to a spot beyond its own budget (the rest keep -1)" );
	int s4[5] = { -1, -1, -1, -1, -1 };
	const GroupPos taken[1] = { { 1000, 100, 0 } };
	n = AssignSpots( cost, 5, 3, cand, score, bud, 4, 6.0f * kUnitsPerMeter, taken, 1, s4 );
	Check( s4[0] != 1 && s4[1] != 1 && s4[2] == 2 && s4[4] == 0, "assign spots: a spot within the separation of a taken one is not offered" );
	int s5[5] = { -1, 1, -1, -1, -1 };
	n = AssignSpots( cost, 5, 3, cand, score, bud, 4, 6.0f * kUnitsPerMeter, nullptr, 0, s5 );
	Check( s5[1] == 1 && n == 3 && s5[0] == 2 && s5[2] == 2 && s5[3] == -1 && s5[4] == 0, "assign spots: an earlier assignment is kept and its spot not offered again" );
	int s6[2] = { -1, -1 };
	Check( AssignSpots( nullptr, 2, 3, cand, score, bud, 4, 100.0f, nullptr, 0, s6 ) == 0 && AssignSpots( cost, 0, 3, cand, score, bud, 4, 100.0f, nullptr, 0, s6 ) == 0 && AssignSpots( cost, 2, 3, cand, score, bud, 0, 100.0f, nullptr, 0, s6 ) == 0 && AssignSpots( cost, 2, 3, cand, score, bud, 4, 100.0f, nullptr, 0, nullptr ) == 0, "assign spots: no input, no bots, no capacity: nothing" );
	const float nanScore[3] = { NAN, 5.0f, -1.0f };
	int s7[5] = { -1, -1, -1, -1, -1 };
	n = AssignSpots( cost, 5, 3, cand, nanScore, bud, 4, 100.0f, nullptr, 0, s7 );
	Check( n == 4 && s7[4] == -1, "assign spots: a NaN or negative spot score is never used" );
}

// P15ci.5b: the zombie opportunity of a throw (a human bot of a Zombie match, a zombie in view or not)
void TestZombieThrow( void )
{
	Check( ZombieAimDistU( kZombieThrowMinU - 1.0f ) < 0.0f && ZombieAimDistU( 0.0f ) < 0.0f && ZombieAimDistU( -50.0f ) < 0.0f, "zombie throw: nearer than the blast margin, no throw" );
	Check( ZombieAimDistU( kZombieThrowMinU ) == kZombieThrowMinU && ZombieAimDistU( 400.0f ) == 400.0f && ZombieAimDistU( kZombieReachU ) == kZombieReachU, "zombie throw: within the reach the aim point is the zombie" );
	Check( ZombieAimDistU( kZombieReachU + 1.0f ) == kZombieLandU && ZombieAimDistU( kZombieThrowMaxU ) == kZombieLandU, "zombie throw: beyond the reach the aim point is kZombieLandU out on the line to him" );
	Check( ZombieAimDistU( kZombieThrowMaxU + 1.0f ) < 0.0f && ZombieAimDistU( 5000.0f ) < 0.0f && ZombieAimDistU( NAN ) < 0.0f && ZombieAimDistU( INFINITY ) < 0.0f, "zombie throw: too far, NaN or infinite: no throw" );
	Check( kZombieThrowMinU >= 315.0f + kFragSafetyMargin && kZombieLandU >= kZombieThrowMinU && kZombieLandU <= kZombieReachU, "zombie throw: the window keeps the frag's blast radius plus the margin, the landing is inside the reach" );
	Check( GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Zombie, true } ) && GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Zombie, false } ) && GrenadeOverGun( GunVsGrenadeIn{ Opportunity::Zombie, true, true } ), "zombie throw: a grenade beats the gun, in view or not, shooting or not" );
	Check( !strcmp( OpportunityName( Opportunity::Zombie ), "zombie" ), "zombie throw: the opportunity name" );
	Check( ZombieFragWorks( 0.0f ) && ZombieFragWorks( 68.75f ) && ZombieFragWorks( kZombieSlowU ) && !ZombieFragWorks( kZombieSlowU + 1.0f ) && !ZombieFragWorks( 250.0f ), "zombie throw: a frag is for a zombie at most kZombieSlowU u/s (a stalking one), a runner gets the flashbang" );
	Check( !ZombieFragWorks( NAN ) && !ZombieFragWorks( -1.0f ) && kZombieSlowU > 68.75f && kZombieSlowU < 147.5f && kZombieLeadS > 0.0f, "zombie throw: NaN or negative speed: no frag; the slow limit is above a walk and below a run" );
	GrenadeIn g = {};
	g.live = true;
	g.opp = Opportunity::Zombie;
	g.willRoll = true;
	g.hasFrag = g.fragLanding = true;
	g.hasFlash = g.flashLanding = true;
	g.willPush = false;
	Check( DecideGrenade( g ) == GrenadeKind::Frag, "zombie throw: a frag first (both ready)" );
	g.fragCooldown = true;
	Check( DecideGrenade( g ) == GrenadeKind::Flash, "zombie throw: the frag cooling down, the flashbang" );
	g.flashLanding = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "zombie throw: no flash landing either: none" );
	g.fragCooldown = false;
	g.fragLanding = false;
	g.flashLanding = true;
	Check( DecideGrenade( g ) == GrenadeKind::Flash, "zombie throw: no frag landing, a flashbang landing: the flashbang" );
	g.hasFlash = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "zombie throw: nothing ready: none" );
	g.hasFrag = g.fragLanding = true;
	g.willRoll = false;
	Check( DecideGrenade( g ) == GrenadeKind::None, "zombie throw: the roll lost: none" );
	g.willRoll = true;
	g.frozen = true;
	Check( DecideGrenade( g ) == GrenadeKind::None, "zombie throw: a frozen round: none" );
}

// ---- P15ci.6: the zombie bots ----
void TestZombiePhase( void )
{
	Check( ZombiePhaseFor( 1, 10, ZombiePhase::Surprise ) == ZombiePhase::Surprise && ZombiePhaseFor( 1, 10, ZombiePhase::Swarm ) == ZombiePhase::Surprise, "zombie phase: 1 of 10 is surprise (from either side)" );
	Check( ZombiePhaseFor( 4, 10, ZombiePhase::Surprise ) == ZombiePhase::Swarm, "zombie phase: 4 of 10 (exactly 40 %) is swarm" );
	Check( ZombiePhaseFor( 3, 10, ZombiePhase::Surprise ) == ZombiePhase::Surprise, "zombie phase: 3 of 10 (30 %) is surprise" );
	Check( ZombiePhaseFor( 3, 9, ZombiePhase::Surprise ) == ZombiePhase::Surprise && ZombiePhaseFor( 4, 9, ZombiePhase::Surprise ) == ZombiePhase::Swarm, "zombie phase: 3 of 9 surprise, 4 of 9 swarm" );
	Check( ZombiePhaseFor( 3, 9, ZombiePhase::Swarm ) == ZombiePhase::Swarm, "zombie phase: hysteresis, 3 of 9 stays swarm when it was swarm" );
	Check( ZombiePhaseFor( 2, 9, ZombiePhase::Swarm ) == ZombiePhase::Surprise, "zombie phase: hysteresis, 2 of 9 (a whole player below) goes back to surprise" );
	Check( ZombiePhaseFor( 0, 0, ZombiePhase::Swarm ) == ZombiePhase::Surprise && ZombiePhaseFor( 0, 0, ZombiePhase::Surprise ) == ZombiePhase::Surprise, "zombie phase: no living player is surprise" );
	Check( ZombiePhaseFor( -3, 10, ZombiePhase::Surprise ) == ZombiePhase::Surprise && ZombiePhaseFor( 5, -1, ZombiePhase::Surprise ) == ZombiePhase::Surprise, "zombie phase: negative counts count as 0" );
	Check( ZombiePhaseFor( 1, 2, ZombiePhase::Surprise ) == ZombiePhase::Swarm, "zombie phase: 1 zombie against 1 human is swarm (50 %)" );
	Check( kSwarmShare == 0.40f && kFleeShare == 0.30f && kHealResumeShare == 0.50f && kFleePercent == 30 && kHealResumePercent == 50 && kZombieRushM == 20.0f && kEngageM == 10.0f && kPackM == 15.0f && kSprintRushM == 15.0f, "zombie phase: the design constants (P15cp.2: rush from 20 m, engage 10 m, pack 15 m)" );
	Check( !strcmp( ZombiePhaseName( ZombiePhase::Surprise ), "surprise" ) && !strcmp( ZombiePhaseName( ZombiePhase::Swarm ), "swarm" ), "zombie phase: the names" );
	Check( !strcmp( ZombieStateName( ZombieState::Roam ), "roam" ) && !strcmp( ZombieStateName( ZombieState::Stalk ), "stalk" ) && !strcmp( ZombieStateName( ZombieState::Rush ), "rush" )
		&& !strcmp( ZombieStateName( ZombieState::Flee ), "flee" ) && !strcmp( ZombieStateName( ZombieState::Heal ), "heal" ) && !strcmp( ZombieStateName( ZombieState::LastStand ), "laststand" ) && !strcmp( ZombieStateName( (ZombieState)99 ), "?" ), "zombie state: the names" );
}

void TestPickIsolatedHuman( void )
{
	const HumanSeen a[3] = { { 5, 2, 100.0f }, { 6, 0, 900.0f }, { 7, 1, 50.0f } };
	Check( PickIsolatedHuman( a, 3 ) == 6, "isolated human: the fewest mates wins even when farther" );
	const HumanSeen b[3] = { { 5, 1, 900.0f }, { 6, 1, 300.0f }, { 7, 1, 600.0f } };
	Check( PickIsolatedHuman( b, 3 ) == 6, "isolated human: equal mates, the shortest path wins" );
	const HumanSeen c[2] = { { 5, 0, NAN }, { 6, 0, 800.0f } };
	Check( PickIsolatedHuman( c, 2 ) == 6, "isolated human: an unknown path is the longest" );
	const HumanSeen d[2] = { { 5, 0, -1.0f }, { 6, 0, 800.0f } };
	Check( PickIsolatedHuman( d, 2 ) == 6, "isolated human: a negative path is the longest" );
	const HumanSeen e[1] = { { 9, 3, 10.0f } };
	Check( PickIsolatedHuman( e, 1 ) == 9 && PickIsolatedHuman( e, 0 ) == -1 && PickIsolatedHuman( nullptr, 3 ) == -1, "isolated human: one human is picked, none or no list is -1" );
	const HumanSeen f[2] = { { 5, 1, 500.0f }, { 6, 1, 500.0f } };
	Check( PickIsolatedHuman( f, 2 ) == 5, "isolated human: a full tie keeps the first" );
}

void TestPickSwarmTarget( void )
{
	const GroupSeen a[3] = { { 0, 3, 100.0f }, { 1, 1, 900.0f }, { 2, 2, 50.0f } };
	Check( PickSwarmTarget( a, 3 ) == 1, "swarm target: the group with the fewest humans wins even when farther" );
	const GroupSeen b[2] = { { 0, 2, 900.0f }, { 1, 2, 300.0f } };
	Check( PickSwarmTarget( b, 2 ) == 1, "swarm target: equal humans, the smaller summed path wins" );
	const GroupSeen c[2] = { { 0, 0, 10.0f }, { 1, 2, 300.0f } };
	Check( PickSwarmTarget( c, 2 ) == 1, "swarm target: an empty group is never a target" );
	const GroupSeen d[2] = { { 0, 1, NAN }, { 1, 1, 800.0f } };
	Check( PickSwarmTarget( d, 2 ) == 1 && PickSwarmTarget( d, 0 ) == -1 && PickSwarmTarget( nullptr, 2 ) == -1, "swarm target: NaN path is the longest, none or no list is -1" );
	const GroupSeen e[1] = { { 4, 0, 1.0f } };
	Check( PickSwarmTarget( e, 1 ) == -1, "swarm target: only empty groups is -1" );
}

void TestZombiePlanFor( void )
{
	const float m = kUnitsPerMeter;
	auto base = []() { ZombiePlanIn in = {}; in.phase = ZombiePhase::Surprise; in.current = ZombieState::Roam; in.haveTarget = true; in.targetU = 50.0f * kUnitsPerMeter; in.hurtAgoS = 99.0f; in.engageU = 1e9f; in.stalkPathFound = true; return in; };
	ZombiePlanIn in = base();
	in.phase = ZombiePhase::Swarm; in.swarmActive = true; in.swarmTargetReachable = true;
	ZombiePlanOut o = ZombiePlanFor( in );
	Check( o.state == ZombieState::Rush && o.swarmRush && !strcmp( o.why, "swarm" ) && !o.retargetToEngage, "zombie plan: swarm with a reachable group is a swarm rush at once" );
	in.current = ZombieState::Stalk;
	Check( ZombiePlanFor( in ).state == ZombieState::Rush, "zombie plan: a bot that was stalking rushes the moment the swarm starts (no gather)" );
	in = base(); in.phase = ZombiePhase::Swarm; in.swarmActive = false;
	o = ZombiePlanFor( in );
	Check( o.state == ZombieState::Roam && !o.swarmRush && !strcmp( o.why, "no-target-yet" ), "zombie plan: swarm with no group yet hunts (roam)" );
	in.swarmActive = true; in.swarmTargetReachable = false;
	Check( ZombiePlanFor( in ).state == ZombieState::Roam && !strcmp( ZombiePlanFor( in ).why, "swarm-target-unreachable" ), "zombie plan: swarm with no reachable member hunts (roam)" );
	in = base();
	o = ZombiePlanFor( in );
	Check( o.state == ZombieState::Stalk && !o.swarmRush && !strcmp( o.why, "isolated" ), "zombie plan: surprise, far, unseen, a path found -> stalk" );
	in.targetU = 19.9f * m;
	Check( ZombiePlanFor( in ).state == ZombieState::Rush && !strcmp( ZombiePlanFor( in ).why, "within-20m" ), "zombie plan: surprise at 19.9 m rushes" );
	in.targetU = 20.1f * m;
	Check( ZombiePlanFor( in ).state == ZombieState::Stalk, "zombie plan: surprise at 20.1 m stalks" );
	in = base(); in.targetSeesMe = true;
	Check( ZombiePlanFor( in ).state == ZombieState::Rush && !strcmp( ZombiePlanFor( in ).why, "seen" ), "zombie plan: seen by the target rushes" );
	in = base(); in.targetBusy = true;
	Check( ZombiePlanFor( in ).state == ZombieState::Rush && !strcmp( ZombiePlanFor( in ).why, "unaware" ), "zombie plan: a busy target rushes" );
	in = base(); in.hurtAgoS = 1.4f;
	Check( ZombiePlanFor( in ).state == ZombieState::Rush && !strcmp( ZombiePlanFor( in ).why, "hit" ), "zombie plan: hurt 1.4 s ago rushes" );
	in.hurtAgoS = 1.6f;
	Check( ZombiePlanFor( in ).state == ZombieState::Stalk, "zombie plan: hurt 1.6 s ago stalks" );
	in = base(); in.engageU = 9.9f * m;
	o = ZombiePlanFor( in );
	Check( o.state == ZombieState::Rush && o.retargetToEngage && !strcmp( o.why, "engage" ), "zombie plan: a human seen at 9.9 m is engaged and becomes the target" );
	in.engageU = 10.1f * m;
	Check( ZombiePlanFor( in ).state == ZombieState::Stalk && !ZombiePlanFor( in ).retargetToEngage, "zombie plan: a human seen at 10.1 m is not engaged" );
	in = base(); in.phase = ZombiePhase::Swarm; in.swarmActive = true; in.swarmTargetReachable = true; in.engageU = 5.0f * m;
	o = ZombiePlanFor( in );
	Check( o.state == ZombieState::Rush && o.retargetToEngage && o.swarmRush, "zombie plan: in the swarm a human on the way is engaged first (still a swarm rush)" );
	in = base(); in.current = ZombieState::Rush; in.currentRushIsSwarm = false;
	Check( ZombiePlanFor( in ).state == ZombieState::Rush && !strcmp( ZombiePlanFor( in ).why, "rush-on" ), "zombie plan: a rush on a non-swarm target stays a rush" );
	in.currentRushIsSwarm = true;
	Check( ZombiePlanFor( in ).state == ZombieState::Stalk, "zombie plan: a swarm rush does not carry over into the surprise phase" );
	in = base(); in.stalkPathFound = false;
	Check( ZombiePlanFor( in ).state == ZombieState::Rush && !strcmp( ZombiePlanFor( in ).why, "no-hidden-path" ), "zombie plan: no stalk path rushes, never waits" );
	in = base(); in.haveTarget = false;
	Check( ZombiePlanFor( in ).state == ZombieState::Roam, "zombie plan: surprise with no target hunts (roam)" );
	in = base(); in.targetU = NAN; in.engageU = NAN; in.hurtAgoS = NAN;
	Check( ZombiePlanFor( in ).state == ZombieState::Stalk, "zombie plan: NaN distances count as far, a NaN hurt time is not recent" );
	bool never = true;
	for( int ph = 0; ph < 2; ph++ )
		for( int cur = 0; cur < 6; cur++ )
			for( int k = 0; k < 32; k++ )
			{
				ZombiePlanIn x = base();
				x.phase = (ZombiePhase)ph; x.current = (ZombieState)cur; x.currentRushIsSwarm = k & 1; x.haveTarget = k & 2; x.targetSeesMe = k & 4; x.targetBusy = k & 8; x.swarmActive = k & 16; x.swarmTargetReachable = k & 1; x.stalkPathFound = k & 2;
				const ZombieState s = ZombiePlanFor( x ).state;
				never = never && s != ZombieState::Flee && s != ZombieState::Heal && s != ZombieState::LastStand;
			}
	Check( never, "zombie plan: never returns flee, heal or last stand (those stay in the think)" );
}

// P15cp.3: a zombie bot's failed jump link is tried again in 3 s; a try lost under fire teaches nothing
void TestZombieLinkAvoid( void )
{
	namespace bc = tf_bot_climb;
	const float nan = NAN;
	Check( bc::ZombieLinkAvoidS( true, 1, 60.0f ) == 3.0f && bc::ZombieLinkAvoidS( true, 1, 30.0f ) == 3.0f && bc::ZombieLinkAvoidS( true, 0, 1.0e9f ) == 3.0f, "zombie link avoid: a jump link is avoided 3 s (was 60 s, 30 s, the round)" );
	Check( bc::ZombieLinkAvoidS( true, 5, 60.0f ) == 3.0f && bc::ZombieLinkAvoidS( true, 6, 60.0f ) == 20.0f && bc::ZombieLinkAvoidS( true, 9, 60.0f ) == 20.0f, "zombie link avoid: 5 fails in the window 3 s, 6 and more 20 s" );
	Check( bc::ZombieLinkAvoidS( false, 1, 30.0f ) == 30.0f && bc::ZombieLinkAvoidS( false, 9, 60.0f ) == 60.0f && bc::ZombieLinkAvoidS( false, 1, 1.0e9f ) == 1.0e9f, "zombie link avoid: a walk link keeps today's avoid whatever the fails" );
	Check( bc::ZombieLinkAvoidS( true, 1, nan ) != bc::ZombieLinkAvoidS( true, 1, nan ) && bc::ZombieLinkAvoidS( true, 1, -1.0f ) == -1.0f && bc::ZombieLinkAvoidS( false, 1, -5.0f ) == -5.0f, "zombie link avoid: NaN or negative today's value is returned unchanged" );
	Check( !bc::ZombieReportsLink( true ) && bc::ZombieReportsLink( false ), "zombie reports link: a jump link is never reported map-wide, a walk link is" );
	Check( !bc::TryCounts( 0.9f, 100.0f ) && !bc::TryCounts( 100.0f, 0.9f ) && !bc::TryCounts( 0.0f, 0.0f ), "try counts: hurt or shoved within 1 s -> the failed try does not count" );
	Check( bc::TryCounts( 1.1f, 1.1f ) && bc::TryCounts( 1.0f, 1.0f ) && bc::TryCounts( 1.0e9f, 1.0e9f ), "try counts: 1.0 s and longer ago -> it counts" );
	Check( bc::TryCounts( nan, nan ) && !bc::TryCounts( nan, 0.5f ) && !bc::TryCounts( 0.5f, nan ), "try counts: NaN counts as long ago, the other clock still decides" );
}

// ---- P15cp.5: lone humans are high-value targets ----
void TestKitFromVisible( void )
{
	Check( KitFromVisible( false, false ) == VisibleKit::Light, "visible kit: nothing in the primary slot shown is Light" );
	Check( KitFromVisible( true, false ) == VisibleKit::Armed && KitFromVisible( false, true ) == VisibleKit::Armed && KitFromVisible( true, true ) == VisibleKit::Armed, "visible kit: a primary in hand or on the back is Armed" );
	Check( !strcmp( VisibleKitName( VisibleKit::Light ), "light" ) && !strcmp( VisibleKitName( VisibleKit::Armed ), "armed" ), "visible kit: the names" );
}

void TestHumanAlone( void )
{
	const float m = kUnitsPerMeter;
	Check( !HumanAlone( 9.9f * m, false ) && HumanAlone( 10.1f * m, false ), "human alone: 10 m for a new target" );
	Check( !HumanAlone( 5.9f * m, true ) && HumanAlone( 6.1f * m, true ), "human alone: 6 m once taken (a mate at 7 to 10 m does not flicker him)" );
	Check( HumanAlone( 1e9f, false ) && HumanAlone( 1e9f, true ), "human alone: no mate at all" );
	Check( !HumanAlone( NAN, false ) && !HumanAlone( NAN, true ) && !HumanAlone( -1.0f, false ), "human alone: NaN and negative are not alone" );
}

void TestPickHighValue( void )
{
	const float m = kUnitsPerMeter;
	auto row = []( int id, VisibleKit k, float dm ) { HighValueSeen h = { id, true, true, true, k, dm * kUnitsPerMeter }; return h; };
	HighValueSeen h[4];
	h[0] = row( 1, VisibleKit::Armed, 5.0f ); h[1] = row( 2, VisibleKit::Light, 39.0f );
	Check( PickHighValue( h, 2 ) == 2, "high value: Light at 39 m beats Armed at 5 m" );
	h[1] = row( 2, VisibleKit::Light, 41.0f );
	Check( PickHighValue( h, 2 ) == 1, "high value: Light at 41 m is out of range, the Armed one is picked" );
	h[0] = row( 1, VisibleKit::Armed, 24.0f );
	Check( PickHighValue( h, 1 ) == 1, "high value: Armed at 24 m" );
	h[0] = row( 1, VisibleKit::Armed, 26.0f );
	Check( PickHighValue( h, 1 ) == -1, "high value: Armed at 26 m is not picked" );
	h[0] = row( 1, VisibleKit::Light, 30.0f ); h[0].seen = false;
	Check( PickHighValue( h, 1 ) == -1, "high value: unseen never picked" );
	h[0].seen = true; h[0].reachable = false;
	Check( PickHighValue( h, 1 ) == -1, "high value: unreachable never picked" );
	h[0].reachable = true; h[0].alone = false;
	Check( PickHighValue( h, 1 ) == -1, "high value: not alone never picked" );
	h[0] = row( 1, VisibleKit::Light, 20.0f ); h[1] = row( 2, VisibleKit::Light, 10.0f );
	Check( PickHighValue( h, 2 ) == 2, "high value: two Light, the nearest" );
	h[0] = row( 1, VisibleKit::Armed, 20.0f ); h[1] = row( 2, VisibleKit::Armed, 10.0f );
	Check( PickHighValue( h, 2 ) == 2, "high value: two Armed, the nearest" );
	h[0] = row( 1, VisibleKit::Light, 1.0f ); h[0].distU = NAN; h[1] = row( 2, VisibleKit::Armed, 20.0f );
	Check( PickHighValue( h, 2 ) == 2, "high value: a NaN distance is skipped" );
	Check( PickHighValue( h, 0 ) == -1 && PickHighValue( nullptr, 3 ) == -1, "high value: no rows" );
	( void )m;
}

// P15cs.4: the nemesis bots (D4.1 - D4.3)
void TestNemesisPickNearest( void )
{
	NemesisTargetIn h[4] = { { 1, true, 900.0f }, { 2, true, 400.0f }, { 3, false, 100.0f }, { 4, true, 400.0f } };
	Check( PickNearestReachable( h, 4 ) == 2, "nemesis pick: the shortest reachable route wins, an unreachable nearer one is skipped, ties by the lower id" );
	h[1].reachable = false; h[3].reachable = false;
	Check( PickNearestReachable( h, 4 ) == 1, "nemesis pick: the next reachable one when the nearest is unreachable" );
	h[0].routeU = -1.0f; h[3].reachable = true;
	Check( PickNearestReachable( h, 4 ) == 4, "nemesis pick: an unknown route (negative) counts last" );
	h[3].routeU = NAN;
	Check( PickNearestReachable( h, 4 ) == 1, "nemesis pick: two unknown routes, the lower id" );
	h[0].reachable = false; h[3].reachable = false;
	Check( PickNearestReachable( h, 4 ) == -1, "nemesis pick: none reachable -> -1" );
	Check( PickNearestReachable( nullptr, 3 ) == -1 && PickNearestReachable( h, 0 ) == -1, "nemesis pick: no list -> -1" );
}

void TestNemesisPlan( void )
{
	const float m = kUnitsPerMeter;
	NemesisPlanIn in = {};
	in.haveNearest = true; in.nearestU = 30.0f * m; in.engageU = 1e9f; in.currentTargetU = 1e9f;
	NemesisPlanOut o = NemesisPlanFor( in );
	Check( o.state == ZombieState::Rush && !strcmp( o.why, "nearest" ) && !o.retargetToEngage && !o.retargetToHighValue, "nemesis plan: no one near -> Rush the nearest reachable human (never a stalk)" );
	in.engageU = 9.9f * m;
	o = NemesisPlanFor( in );
	Check( o.state == ZombieState::Rush && o.retargetToEngage && !strcmp( o.why, "engage" ), "nemesis plan: a seen reachable human at 9.9 m is engaged" );
	in.engageU = 10.1f * m;
	Check( !NemesisPlanFor( in ).retargetToEngage, "nemesis plan: a human at 10.1 m is not engaged (the nearest is rushed)" );
	in.engageU = 5.0f * m; in.highValueId = 7;
	o = NemesisPlanFor( in );
	Check( o.retargetToHighValue && !o.retargetToEngage && !strcmp( o.why, "highvalue" ), "nemesis plan: the lone human comes first" );
	in.currentTargetU = 2.9f * m;
	o = NemesisPlanFor( in );
	Check( !o.retargetToHighValue && o.retargetToEngage, "nemesis plan: a current target about to be hit (2.9 m) keeps the plan" );
	in = {}; in.haveNearest = false; in.engageU = 1e9f; in.currentTargetU = 1e9f;
	o = NemesisPlanFor( in );
	Check( o.state == ZombieState::Roam && !strcmp( o.why, "no-reachable" ), "nemesis plan: no reachable human -> Roam toward the nearest" );
	in.engageU = NAN; in.haveNearest = true;
	Check( NemesisPlanFor( in ).state == ZombieState::Rush && !NemesisPlanFor( in ).retargetToEngage, "nemesis plan: a NaN engage distance counts as far" );
	bool never = true;
	for( int hv = 0; hv < 2; hv++ )
		for( int hn = 0; hn < 2; hn++ )
			for( int e = 0; e < 3; e++ )
			{
				NemesisPlanIn x = {}; x.haveNearest = hn != 0; x.highValueId = hv; x.engageU = e == 0 ? 1.0f : ( e == 1 ? 1e9f : 20.0f * m ); x.currentTargetU = 1e9f;
				const ZombieState st = NemesisPlanFor( x ).state;
				never = never && ( st == ZombieState::Rush || st == ZombieState::Roam );
			}
	Check( never, "nemesis plan: only Rush or Roam, never Stalk, Flee, Heal or LastStand" );
}

void TestNemesisSkillUse( void )
{
	Check( NemesisSkillUse( true, true, ZombieState::Rush ), "nemesis skill: ready with a target -> sprint" );
	Check( NemesisSkillUse( true, true, ZombieState::Flee ) && NemesisSkillUse( true, true, ZombieState::Roam ), "nemesis skill: also while fleeing or roaming" );
	Check( !NemesisSkillUse( false, true, ZombieState::Rush ), "nemesis skill: not ready -> no" );
	Check( !NemesisSkillUse( true, false, ZombieState::Rush ), "nemesis skill: no target -> no" );
	Check( !NemesisSkillUse( true, true, ZombieState::Heal ), "nemesis skill: healing -> no" );
}

void TestZombieResumeCap( void )
{
	const float farU = 40.0f * kUnitsPerMeter;
	Check( !ZombieResume( 7499, 10000, farU, 75 ), "resume cap: 7499 / 10000 with no human near keeps healing" );
	Check( ZombieResume( 7500, 10000, farU, 75 ), "resume cap: 7500 resumes" );
	Check( ZombieResume( 3000, 10000, 9.0f * kUnitsPerMeter, 75 ), "resume cap: a human at 9 m resumes" );
	Check( !ZombieResume( 3000, 10000, 10.5f * kUnitsPerMeter, 75 ), "resume cap: a human at 10.5 m does not" );
	Check( ZombieResume( 5000, 10000, farU ) && !ZombieResume( 4999, 10000, farU ), "resume cap: the 3-argument overload still ends at 50 %" );
	Check( ZombieResume( 5000, 10000, farU, 0 ) && !ZombieResume( 4999, 10000, farU, 0 ), "resume cap: capPercent 0 means 50 %" );
	Check( ZombieResume( 100, 10000, NAN, 75 ), "resume cap: a NaN distance counts as near" );
}

void TestZombiePlanForHighValue( void )
{
	const float m = kUnitsPerMeter;
	auto base = []() { ZombiePlanIn in = {}; in.phase = ZombiePhase::Surprise; in.current = ZombieState::Roam; in.haveTarget = true; in.targetU = 50.0f * kUnitsPerMeter; in.hurtAgoS = 99.0f; in.engageU = 1e9f; in.stalkPathFound = true; in.currentTargetU = 1e9f; return in; };
	ZombiePlanIn in = base();
	in.engageU = 5.0f * m; in.highValueId = 7; in.highValueKit = VisibleKit::Light;
	ZombiePlanOut o = ZombiePlanFor( in );
	Check( o.state == ZombieState::Rush && o.retargetToHighValue && !o.retargetToEngage && !strcmp( o.why, "highvalue-light" ), "plan high value: beats engage at 5 m (light)" );
	in.highValueKit = VisibleKit::Armed;
	Check( !strcmp( ZombiePlanFor( in ).why, "highvalue-armed" ), "plan high value: the armed reason" );
	in = base(); in.phase = ZombiePhase::Swarm; in.swarmActive = true; in.swarmTargetReachable = true; in.highValueId = 7;
	o = ZombiePlanFor( in );
	Check( o.state == ZombieState::Rush && o.swarmRush && o.retargetToHighValue, "plan high value: beats the swarm target" );
	in = base(); in.highValueId = 7; in.currentTargetU = 2.9f * m;
	Check( !ZombiePlanFor( in ).retargetToHighValue, "plan high value: a current target at 2.9 m is kept" );
	in.currentTargetU = 3.1f * m;
	Check( ZombiePlanFor( in ).retargetToHighValue, "plan high value: at 3.1 m it switches" );
	in.currentTargetU = NAN;
	Check( ZombiePlanFor( in ).retargetToHighValue, "plan high value: a NaN current distance does not keep" );
	in = base(); in.highValueId = 0; in.engageU = 5.0f * m;
	o = ZombiePlanFor( in );
	Check( o.retargetToEngage && !o.retargetToHighValue, "plan high value: none picked leaves the engage row (P15cp.2)" );
}

void TestZombieMayFlee( void )
{
	Check( ZombieMayFlee( 749, 2500, ZombiePhase::Surprise, 0 ), "zombie may flee: 29.96 % in the surprise phase alone" );
	Check( !ZombieMayFlee( 749, 2500, ZombiePhase::Surprise, 1 ), "zombie may flee: not with another zombie within 15 m" );
	Check( !ZombieMayFlee( 749, 2500, ZombiePhase::Swarm, 0 ), "zombie may flee: never in the swarm phase" );
	Check( !ZombieMayFlee( 751, 2500, ZombiePhase::Surprise, 0 ) && !ZombieMayFlee( 750, 2500, ZombiePhase::Surprise, 0 ), "zombie may flee: 30 % and above is no flee" );
	Check( ZombieMayFlee( 749, 2500, ZombiePhase::Surprise, -3 ), "zombie may flee: a negative count counts as 0" );
	Check( !ZombieMayFlee( 0, 2500, ZombiePhase::Surprise, 0 ) && !ZombieMayFlee( 100, 0, ZombiePhase::Surprise, 0 ), "zombie may flee: the base rule (a dead bot, no start health) is kept" );
}

void TestDecideMeleeApproachUnaimed( void )
{
	MeleeFireInput in = {};
	in.canAim = false; in.inCone = true; in.reachDist = 400.0f; in.reach = 48.0f; in.approachUnaimed = true;
	MeleeFireOutput o = DecideMeleeFire( in );
	Check( o.approach && !o.attack, "melee unaimed: a zombie bot out of reach closes in before its reaction time, never attacks" );
	in.reachDist = 30.0f;
	o = DecideMeleeFire( in );
	Check( !o.approach && !o.attack, "melee unaimed: in reach it waits for its reaction time (no swing yet)" );
	in.reachDist = 400.0f; in.approachUnaimed = false;
	o = DecideMeleeFire( in );
	Check( !o.approach && !o.attack, "melee unaimed: without the flag every other bot does as before (nothing)" );
	in.approachUnaimed = true; in.frozen = true;
	Check( !DecideMeleeFire( in ).approach, "melee unaimed: a frozen round never approaches" );
	in.frozen = false; in.reachDist = NAN;
	Check( !DecideMeleeFire( in ).approach, "melee unaimed: a NaN distance is neither" );
	in.reachDist = 400.0f; in.canAim = true;
	o = DecideMeleeFire( in );
	Check( o.approach && !o.attack, "melee unaimed: with a clear aim the result is the usual approach" );
}

void TestZombieFleeResume( void )
{
	Check( ZombieShouldFlee( 749, 2500 ) && !ZombieShouldFlee( 750, 2500 ) && !ZombieShouldFlee( 751, 2500 ), "zombie flee: below 30 % flees, at 30 % and above does not" );
	Check( ZombieShouldFlee( 29, 100 ) && !ZombieShouldFlee( 30, 100 ) && !ZombieShouldFlee( 31, 100 ), "zombie flee: 29 / 30 / 31 % of 100" );
	Check( !ZombieShouldFlee( 0, 2500 ) && !ZombieShouldFlee( -5, 2500 ) && !ZombieShouldFlee( 10, 0 ) && !ZombieShouldFlee( 10, -1 ), "zombie flee: a dead zombie and no start health never flee" );
	const float farU = 20.0f * kUnitsPerMeter;
	Check( !ZombieResume( 1249, 2500, farU ) && ZombieResume( 1250, 2500, farU ) && ZombieResume( 2500, 2500, farU ) && !ZombieResume( 1499, 3001, farU ) && ZombieResume( 1500, 3001, farU ), "zombie resume (P15cr.1): at the heal cap, half of the start health (1250 of 2500, 1500 of 3001)" );
	Check( ZombieResume( 100, 2500, 9.9f * kUnitsPerMeter ) && !ZombieResume( 100, 2500, 10.1f * kUnitsPerMeter ), "zombie resume: a human within 10 m ends the heal at any health" );
	Check( ZombieResume( 100, 2500, NAN ) && !ZombieResume( 100, 0, farU ), "zombie resume: an unknown distance counts as near, no start health never heals" );
}

void TestLastStand( void )
{
	const float farU = 30.0f * kUnitsPerMeter;
	Check( LastStand( false, 1e9f, farU, false ) == LastStandWhy::NoSpot, "last stand: no spot -> nospot" );
	Check( LastStand( true, 4.9f * kUnitsPerMeter, farU, false ) == LastStandWhy::Path && LastStand( true, 5.1f * kUnitsPerMeter, farU, false ) == LastStandWhy::None, "last stand: a way within 5 m of a human -> path, 5.1 m is fine" );
	Check( LastStand( true, 1e9f, 2.9f * kUnitsPerMeter, true ) == LastStandWhy::Cornered && LastStand( true, 1e9f, 3.1f * kUnitsPerMeter, true ) == LastStandWhy::None, "last stand: a human within 3 m with the way out blocked -> cornered" );
	Check( LastStand( true, 1e9f, 2.0f * kUnitsPerMeter, false ) == LastStandWhy::None, "last stand: a human within 3 m with the way out open is no last stand" );
	Check( LastStand( true, NAN, farU, false ) == LastStandWhy::None && LastStand( true, 1e9f, NAN, true ) == LastStandWhy::None, "last stand: NaN inputs decide nothing" );
	Check( LastStand( false, 1.0f, 1.0f, true ) == LastStandWhy::NoSpot && LastStand( true, 1.0f, 1.0f, true ) == LastStandWhy::Path, "last stand: the first reason wins (nospot, path, cornered)" );
	Check( !strcmp( LastStandWhyName( LastStandWhy::NoSpot ), "nospot" ) && !strcmp( LastStandWhyName( LastStandWhy::Path ), "path" ) && !strcmp( LastStandWhyName( LastStandWhy::Cornered ), "cornered" ) && !strcmp( LastStandWhyName( LastStandWhy::None ), "none" ), "last stand: the names" );
}

// P15cp.1: the expected damage of the live frags and the lethal check
void TestFragExpectedDamage( void )
{
	const tf_grenade::Def *d = tf_grenade::DefFor( WEAPON_M61 );
	Check( d != nullptr && d->maxDamage == 150.0f && d->blastRadius > 0.0f, "frag damage: the M61 row is 150 at the centre" );
	if( !d )
		return;
	const float rad = d->blastRadius;
	const float dists[5] = { 0.0f, 2.0f * kUnitsPerMeter, 4.0f * kUnitsPerMeter, rad, rad + 1.0f * kUnitsPerMeter };
	bool same = true;
	for( int i = 0; i < 5; i++ )
	{
		const LiveFrag f = { dists[i], rad, d->maxDamage };
		const float got = FragExpectedDamage( &f, 1, 0.0f ), want = tf_grenade::BlastDamageAt( dists[i], *d );
		same = same && fabsf( got - want ) < 0.01f;
	}
	Check( same, "frag damage: one frag with nearer 0 equals tf_grenade::BlastDamageAt at 0 / 2 / 4 / 8 / 9 m" );
	const LiveFrag at2 = { 2.0f * kUnitsPerMeter, rad, 150.0f };
	Check( fabsf( FragExpectedDamage( &at2, 1, kFragNearerM * kUnitsPerMeter ) - 131.25f ) < 0.05f, "frag damage: nearer 1 m at 2 m = 131.25" );
	const LiveFrag two[2] = { { 0.0f, rad, 150.0f }, { 4.0f * kUnitsPerMeter, rad, 150.0f } };
	Check( fabsf( FragExpectedDamage( two, 2, 0.0f ) - 225.0f ) < 0.05f, "frag damage: two frags add (150 + 75)" );
	const LiveFrag neg = { -5.0f, rad, 150.0f }, nan = { NAN, rad, 150.0f };
	Check( FragExpectedDamage( &neg, 1, 0.0f ) == 150.0f && FragExpectedDamage( &nan, 1, 0.0f ) == 150.0f, "frag damage: a negative or NaN distance is the centre" );
	const LiveFrag noRad = { 10.0f, 0.0f, 150.0f }, nanDmg = { 10.0f, rad, NAN }, negDmg = { 10.0f, rad, -20.0f }, nanRad = { 10.0f, NAN, 150.0f };
	Check( FragExpectedDamage( &noRad, 1, 0.0f ) == 0.0f && FragExpectedDamage( &nanDmg, 1, 0.0f ) == 0.0f && FragExpectedDamage( &negDmg, 1, 0.0f ) == 0.0f && FragExpectedDamage( &nanRad, 1, 0.0f ) == 0.0f, "frag damage: radius 0 or NaN, damage NaN or negative: 0" );
	Check( FragExpectedDamage( &at2, 0, 0.0f ) == 0.0f && FragExpectedDamage( nullptr, 3, 0.0f ) == 0.0f && FragExpectedDamage( &at2, -1, 0.0f ) == 0.0f, "frag damage: no frags, a null list, a negative count: 0" );
	Check( FragExpectedDamage( &at2, 1, NAN ) == FragExpectedDamage( &at2, 1, 0.0f ) && FragExpectedDamage( &at2, 1, -50.0f ) == FragExpectedDamage( &at2, 1, 0.0f ), "frag damage: a NaN or negative nearer shift is no shift" );
	const LiveFrag edge = { kFragNearerM * kUnitsPerMeter, rad, 150.0f };
	Check( FragExpectedDamage( &edge, 1, kFragNearerM * kUnitsPerMeter ) == 150.0f, "frag damage: a frag within the nearer shift counts as the centre" );
}

void TestZombieFragLethal( void )
{
	Check( !ZombieFragLethal( 2500, 150.0f ), "frag lethal: 2500 HP vs 150 is not lethal" );
	Check( ZombieFragLethal( 150, 150.0f ) && ZombieFragLethal( 149, 150.0f ), "frag lethal: 150 and 149 HP vs 150 are lethal" );
	Check( !ZombieFragLethal( 151, 150.0f ), "frag lethal: 151 HP vs 150 is not" );
	Check( !ZombieFragLethal( 0, 150.0f ) && !ZombieFragLethal( -3, 150.0f ), "frag lethal: a dead zombie is never lethal" );
	Check( ZombieFragLethal( 2500, NAN ) && !ZombieFragLethal( 0, NAN ), "frag lethal: an unknown damage counts as dangerous (a living zombie only)" );
	Check( !ZombieFragLethal( 100, 0.0f ), "frag lethal: no damage is not lethal" );
}

void TestSkillUseFor( void )
{
	const float near14 = 14.0f * kUnitsPerMeter, far16 = 16.0f * kUnitsPerMeter;
	Check( SkillUseFor( 1, ZombieState::Rush, false, near14, 2500, 2500, 500, true ), "skill use: a ready sprint on a rush within 15 m" );
	Check( !SkillUseFor( 1, ZombieState::Rush, false, near14, 2500, 2500, 500, false ), "skill use: not ready never" );
	Check( !SkillUseFor( 1, ZombieState::Rush, false, far16, 2500, 2500, 500, true ), "skill use: a rush at 16 m waits" );
	Check( SkillUseFor( 1, ZombieState::Rush, true, far16, 2500, 2500, 500, true ), "skill use: a swarm rush sprints at any distance" );
	Check( SkillUseFor( 1, ZombieState::Rush, false, near14, 1250, 2500, 500, true ) && !SkillUseFor( 1, ZombieState::Rush, false, near14, 1249, 2500, 500, true ), "skill use: the health after the cost must stay at 30 % (750 of 2500)" );
	Check( SkillUseFor( 1, ZombieState::Flee, false, far16, 501, 2500, 500, true ) && !SkillUseFor( 1, ZombieState::Flee, false, far16, 500, 2500, 500, true ), "skill use: a flee only needs 1 HP after the cost" );
	Check( !SkillUseFor( 0, ZombieState::Rush, true, near14, 2500, 2500, 500, true ) && !SkillUseFor( 2, ZombieState::Rush, true, near14, 2500, 2500, 500, true ), "skill use: no skill kind never" );
	Check( !SkillUseFor( 1, ZombieState::Rush, false, NAN, 2500, 2500, 500, true ) && SkillUseFor( 1, ZombieState::Rush, true, NAN, 2500, 2500, 500, true ), "skill use: a NaN distance is no rush range, a swarm rush needs none" );
	Check( !SkillUseFor( 1, ZombieState::Stalk, false, near14, 2500, 2500, 500, true ) && !SkillUseFor( 1, ZombieState::Heal, false, near14, 2500, 2500, 500, true ) && !SkillUseFor( 1, ZombieState::Roam, false, near14, 2500, 2500, 500, true ),
		"skill use: stalking, healing and roaming never sprint" );
	Check( !SkillUseFor( 1, ZombieState::Rush, false, near14, 2500, 0, 500, true ) && !SkillUseFor( 1, ZombieState::Rush, false, near14, 2500, 2500, -1, true ), "skill use: no start health or a negative cost never" );
	Check( SkillUseFor( 1, ZombieState::Rush, false, near14, 2500, 2500, 0, true ), "skill use: a free skill is allowed" );
	Check( SkillUseFor( 1, ZombieState::Rush, false, near14, 300, 2500, 0, true ) && SkillUseFor( 1, ZombieState::Rush, true, far16, 1, 2500, 0, true ) && SkillUseFor( 1, ZombieState::Flee, false, far16, 1, 2500, 0, true ), "skill use (P15cr.1): cost 0: a rush at 300 of 2500, a swarm rush at 1 HP and a flee at 1 HP all sprint" );
	Check( !SkillUseFor( 1, ZombieState::Rush, false, far16, 300, 2500, 0, true ) && !SkillUseFor( 1, ZombieState::Stalk, false, near14, 300, 2500, 0, true ) && !SkillUseFor( 1, ZombieState::Rush, false, near14, 300, 2500, 0, false ) && !SkillUseFor( 1, ZombieState::Rush, false, NAN, 300, 2500, 0, true ), "skill use (P15cr.1): cost 0 still asks the state, the distance and the clock" );
}

// ---- P15cm.6: the bots in a hostage rescue round ----
HostageView HV( int ent, float x, float y, float z = 0.0f )
{
	HostageView v = {};
	v.ent = ent;
	v.pos[0] = x;
	v.pos[1] = y;
	v.pos[2] = z;
	v.height = 72.0f;
	v.alive = true;
	v.pathToMe = -1.0f;
	return v;
}

void TestGroupHostages( void )
{
	const float m = kHostageUnitsPerMeter;
	int g[16];
	float c[4][3];
	// four hostages in a 3 m square: one group, the centre in the middle
	HostageView sq[4] = { HV( 1, 0, 0 ), HV( 2, 3 * m, 0 ), HV( 3, 0, 3 * m ), HV( 4, 3 * m, 3 * m ) };
	int n = GroupHostages( sq, 4, g, c, 4 );
	Check( n == 1 && g[0] == 0 && g[1] == 0 && g[2] == 0 && g[3] == 0, "hostage groups: four hostages in a 3 m square form one group" );
	Check( fabsf( c[0][0] - 1.5f * m ) < 0.01f && fabsf( c[0][1] - 1.5f * m ) < 0.01f, "hostage groups: the centre is the mean position" );
	// two pairs 20 m apart: two groups numbered by their first hostage
	HostageView pairs[4] = { HV( 1, 0, 0 ), HV( 2, 2 * m, 0 ), HV( 3, 20 * m, 0 ), HV( 4, 22 * m, 0 ) };
	n = GroupHostages( pairs, 4, g, c, 4 );
	Check( n == 2 && g[0] == 0 && g[1] == 0 && g[2] == 1 && g[3] == 1, "hostage groups: two pairs 20 m apart form two groups" );
	Check( fabsf( c[1][0] - 21.0f * m ) < 0.01f, "hostage groups: the second centre" );
	// a chain at 5 m steps: single link joins it all
	HostageView chain[5] = { HV( 1, 0, 0 ), HV( 2, 5 * m, 0 ), HV( 3, 10 * m, 0 ), HV( 4, 15 * m, 0 ), HV( 5, 20 * m, 0 ) };
	n = GroupHostages( chain, 5, g, c, 4 );
	Check( n == 1 && g[4] == 0, "hostage groups: a chain at 5 m steps is one group (single link)" );
	// the radius is 6 m: 6.0 joins, 6.1 does not
	HostageView edge[2] = { HV( 1, 0, 0 ), HV( 2, 6.0f * m, 0 ) };
	Check( GroupHostages( edge, 2, g, c, 4 ) == 1, "hostage groups: 6.0 m apart joins" );
	edge[1] = HV( 2, 6.1f * m, 0 );
	Check( GroupHostages( edge, 2, g, c, 4 ) == 2, "hostage groups: 6.1 m apart does not" );
	// none, null, no capacity
	Check( GroupHostages( sq, 0, g, c, 4 ) == 0 && GroupHostages( nullptr, 3, g, c, 4 ) == 0 && GroupHostages( sq, 4, g, c, 0 ) == 0 && GroupHostages( sq, 4, nullptr, c, 4 ) == 0, "hostage groups: no hostages, a null table, no capacity or no output: 0 groups" );
	// the cap: five hostages 20 m apart with room for 3 groups: the last two share group 2
	HostageView far5[5] = { HV( 1, 0, 0 ), HV( 2, 20 * m, 0 ), HV( 3, 40 * m, 0 ), HV( 4, 60 * m, 0 ), HV( 5, 80 * m, 0 ) };
	n = GroupHostages( far5, 5, g, c, 3 );
	Check( n == 3 && g[0] == 0 && g[1] == 1 && g[2] == 2 && g[3] == 2 && g[4] == 2, "hostage groups: more groups than the cap are merged into the last one" );
	Check( GroupHostages( far5, 5, g, nullptr, 3 ) == 3, "hostage groups: the centres are optional" );
	Check( kMaxHostageGroups == kMaxSites, "hostage groups: the cap is the size of the target tables" );
}

void TestDecideHostageTask( void )
{
	const float m = kHostageUnitsPerMeter;
	HostageSelfIn me = { true, 3, { 0, 0, 0 } };
	HostageView h[3] = { HV( 10, 30 * m, 0 ), HV( 11, 50 * m, 0 ), HV( 12, 5 * m, 0 ) };
	// far away: go to the nearest by straight distance (no path known)
	HostageOut o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 12 && o.followers == 0, "hostage task: nobody in call range -> GoTo the nearest (12)" );
	// the path decides when it is known: 10 has the shorter path
	h[0].pathToMe = 400.0f;
	h[1].pathToMe = 2000.0f;
	h[2].pathToMe = 900.0f;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 10, "hostage task: the nearest BY PATH wins over the straight distance" );
	h[1].pathToMe = -1.0f;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 12, "hostage task: a path length known for only some candidates is not mixed with straight distances (all straight: 12)" );
	// the target is kept unless another one is clearly nearer
	h[0].pathToMe = h[1].pathToMe = h[2].pathToMe = -1.0f;
	h[0] = HV( 10, 30 * m, 0 );
	h[2] = HV( 12, 27 * m, 0 );
	me.keepEnt = 10;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 10, "hostage task: the kept target stays while the other is only 10 % nearer" );
	h[2] = HV( 12, 5 * m, 0 );
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 12, "hostage task: a clearly nearer hostage takes the walk over" );
	me.keepEnt = 10;
	h[2] = HV( 12, 5 * m, 0 );
	me.strongKeep = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 10, "hostage task: right after the choice the kept target stays even when another is much nearer (strong keep)" );
	h[0].refusesMe = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 12, "hostage task: the strong keep ends when the kept hostage is no longer a candidate" );
	h[0].refusesMe = false;
	me.strongKeep = false;
	me.keepEnt = 99;
	h[2] = HV( 12, 27 * m, 0 );
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.targetEnt == 12, "hostage task: a kept target that is not a candidate (99) is ignored" );
	me.keepEnt = 0;
	h[0] = HV( 10, 30 * m, 0 );
	h[2] = HV( 12, 5 * m, 0 );
	// a hostage a teammate works on counts 1.6 x farther: the team spreads over the hostages
	{
		HostageView two[2] = { HV( 30, 20 * m, 0 ), HV( 31, 25 * m, 0 ) };
		two[0].claimed = true;
		HostageSelfIn solo = { true, 3, { 0, 0, 0 } };
		o = DecideHostageTask( solo, two, 2, kCallStand );
		Check( o.task == HostageTask::GoTo && o.targetEnt == 31, "hostage task: the nearer hostage is claimed by a teammate (20 m x 1.6 = 32 m): the walk goes to the other one (25 m)" );
		two[1].pos[0] = 40 * m;
		o = DecideHostageTask( solo, two, 2, kCallStand );
		Check( o.task == HostageTask::GoTo && o.targetEnt == 30, "hostage task: a claimed hostage is still taken when the other one is much farther (40 m)" );
		two[1].claimed = true;
		two[1].pos[0] = 25 * m;
		o = DecideHostageTask( solo, two, 2, kCallStand );
		Check( o.task == HostageTask::GoTo && o.targetEnt == 30, "hostage task: both claimed: the nearest" );
		two[0].pos[0] = 0.5f * m;
		o = DecideHostageTask( solo, two, 2, kCallStand );
		Check( o.task == HostageTask::Call && o.targetEnt == 30, "hostage task: a claimed hostage inside the call stand is still called (a call decides, only the walk spreads)" );
		Check( kClaimedPenalty > 1.0f && kStartSpreadS > 0.0f, "hostage task: the spread constants" );
	}
	// inside the call stand: Call (the nearest of two)
	h[1] = HV( 11, 1.5f * m, 0 );
	h[2] = HV( 12, 1.0f * m, 0 );
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 12, "hostage task: two in the call stand -> Call the nearest" );
	// refused, locked, following someone else, dead, rescued, unreachable are skipped
	h[2].refusesMe = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 11, "hostage task: a hostage that refuses the bot is skipped" );
	h[1].lockedForMe = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 11, "hostage task: the lock of a failed far call does not stop a close call (H17: inside 2 m every hostage follows)" );
	h[1].lockedForMe = false;
	h[1].following = true;
	h[1].leader = 7;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 10, "hostage task: a hostage that follows someone else is skipped" );
	h[1].alive = false;
	h[0].rescued = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Hunt && o.targetEnt == 0, "hostage task: dead, rescued, refusing and followed-by-others hostages: nothing left -> Hunt" );
	h[0] = HV( 10, 30 * m, 0 );
	h[0].unreachable = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Hunt, "hostage task: an unreachable hostage out of call range is not a goal" );
	h[0].pos[0] = 1.0f * m;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 10, "hostage task: an unreachable hostage right here is still called" );
	// followers: LeadOut, whatever else is around
	h[0] = HV( 10, 30 * m, 0 );
	h[0].following = true;
	h[0].leader = 3;
	h[2] = HV( 12, 1.0f * m, 0 );
	o = DecideHostageTask( me, h, 3, kCallStand );
	h[2].refusesMe = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::LeadOut && o.targetEnt == 10 && o.followers == 1, "hostage task: a follower and no callable hostage near -> LeadOut (the one next to it refuses)" );
	h[2].refusesMe = false;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 12 && o.followers == 1, "hostage task: a leader first calls a callable hostage inside the call stand (the group is collected)" );
	h[2] = HV( 12, 6.0f * m, 0 );
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 12 && o.followers == 1, "hostage task: a callable hostage 6 m away is walked to first (inside the 8 m collect range)" );
	h[2] = HV( 12, 8.5f * m, 0 );
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::LeadOut, "hostage task: a callable hostage beyond 8 m does not hold the leader back" );
	{
		// the cap: a leader with kMaxLeadFollowers followers collects no more
		// P15cm.6b: the cap is 4 (decided by the main session under the human's final-result pre-approval; the follow tie-break ended the doorway deadlock the cap of 2 worked around)
		HostageView cap[5] = { HV( 40, 30 * m, 0 ), HV( 41, 30 * m, 5 * m ), HV( 44, 31 * m, 0 ), HV( 45, 31 * m, 2 * m ), HV( 42, 1.0f * m, 0 ) };
		for( int i = 0; i < 4; i++ )
		{
			cap[i].following = true;
			cap[i].leader = 3;
		}
		o = DecideHostageTask( me, cap, 5, kCallStand );
		Check( o.task == HostageTask::LeadOut && o.followers == 4, "hostage task: a leader with four followers collects no fifth" );
		cap[3].following = false;
		o = DecideHostageTask( me, cap, 5, kCallStand );
		Check( o.task == HostageTask::Call && o.followers == 3 && o.targetEnt == 42, "hostage task: with three followers the next callable hostage is called" );
		Check( kMaxLeadFollowers == 4, "hostage task: the follower cap is 4" );
	}
	h[2] = HV( 12, 6.0f * m, 0 );
	h[2].unreachable = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::LeadOut, "hostage task: an unreachable hostage is not collected" );
	h[2] = HV( 12, 1.0f * m, 0 );
	h[0].alive = false;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Call && o.followers == 0, "hostage task: a dead follower is no follower" );
	Check( kCollectRange > kCallStand && kCollectRange > kHostageGroupRadius, "hostage task: the collect range covers a group (6 m) and exceeds the call stand" );
	// a hostage that was mine and fled: called first in range; gone back for first out of range
	HostageView fl[2] = { HV( 20, 1.0f * m, 0 ), HV( 21, 40 * m, 0 ) };
	fl[1].wasMine = true;
	o = DecideHostageTask( me, fl, 2, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 20, "hostage task: the near hostage is called first even when another one fled" );
	fl[0].pos[0] = 20 * m;
	o = DecideHostageTask( me, fl, 2, kCallStand );
	Check( o.task == HostageTask::Return && o.targetEnt == 21, "hostage task: a hostage that stopped following me -> Return, before a nearer one that never did" );
	fl[0].pos[0] = 1.0f * m;
	fl[1].pos[0] = 1.2f * m;
	o = DecideHostageTask( me, fl, 2, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 21, "hostage task: both in the call stand: the one that fled is called first" );
	// a Rebel, no hostages, null
	HostageSelfIn rebel = { false, 4, { 0, 0, 0 } };
	Check( DecideHostageTask( rebel, h, 3, kCallStand ).task == HostageTask::None, "hostage task: a Rebel has no hostage task (the guard split is the team's)" );
	Check( DecideHostageTask( me, h, 0, kCallStand ).task == HostageTask::Hunt && DecideHostageTask( me, nullptr, 3, kCallStand ).task == HostageTask::Hunt, "hostage task: no hostages -> Hunt" );
	Check( !strcmp( HostageTaskName( HostageTask::LeadOut ), "lead" ) && !strcmp( HostageTaskName( HostageTask::Return ), "return" ) && !strcmp( HostageTaskName( HostageTask::Call ), "call" ) && !strcmp( HostageTaskName( HostageTask::GoTo ), "goto" )
		&& !strcmp( HostageTaskName( HostageTask::Hunt ), "hunt" ) && !strcmp( HostageTaskName( HostageTask::None ), "none" ), "hostage task: the names" );
	Check( kCallStand < 2.0f * kHostageUnitsPerMeter, "hostage task: the call stand is inside the 2 m close range (no roll)" );
}

// ---- P15cx.6 (fixes 1 to 3, H173 to H175): the collect without thrash, the call from a stall, the file through a small zone, the guards, the leash, no wait ----
void TestCollectRing( void )
{
	const float m = kHostageUnitsPerMeter;
	Check( InCollectRing( 8.0f * m, 6.0f * m, false ) && !InCollectRing( 8.01f * m, 6.0f * m, false ), "collect ring: enters at 8 m of path (8.0 in, 8.01 out)" );
	Check( InCollectRing( 10.0f * m, 6.0f * m, true ) && !InCollectRing( 10.01f * m, 6.0f * m, true ), "collect ring: stays until 10 m of path (10.0 in, 10.01 out): the hysteresis" );
	Check( !InCollectRing( 9.0f * m, 6.0f * m, false ) && InCollectRing( 9.0f * m, 6.0f * m, true ), "collect ring: a hostage at 9 m of path is in the ring only when it was in it before" );
	Check( !InCollectRing( 12.5f * m, 8.0f * m, true ) && !InCollectRing( 11.0f * m, 8.0f * m, true ), "collect ring: 12.5 m of path is out (the 12 m cap), 11 m is out (beyond the 10 m leave ring)" );
	Check( InCollectRing( 7.0f * m, 2.5f * m, false ) && !InCollectRing( 7.5f * m, 2.5f * m, false ), "collect ring: the path may be at most 2 x the straight distance plus the 2 m slack (2.5 m straight: 7.0 in, 7.5 out)" );
	Check( !InCollectRing( -1.0f, 3.0f * m, true ) && !InCollectRing( NAN, 3.0f * m, true ) && !InCollectRing( 3.0f * m, NAN, true ) && !InCollectRing( 3.0f * m, -1.0f, true ), "collect ring: an unknown path (-1), a NaN path or a NaN straight distance is never in the ring" );
	Check( InCollectRing( 0.0f, 0.0f, false ), "collect ring: standing on it" );
}

void TestDecideHostageTaskCollect( void )
{
	const float m = kHostageUnitsPerMeter;
	HostageSelfIn me = { true, 3, { 0, 0, 0 } };
	me.newRules = true;
	HostageView h[3] = { HV( 10, 30 * m, 0 ), HV( 11, 6.0f * m, 0 ), HV( 12, 6.0f * m, 2.0f * m ) };
	h[0].following = true;
	h[0].leader = 3;
	h[1].pathToMe = 7.5f * m;
	h[2].pathToMe = 7.9f * m;
	me.sinceFirstFollowerS = 1.0f;
	HostageOut o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 11 && o.followers == 1 && o.endWhy == 0, "collect (fix 1): two callable hostages at 7.5 and 7.9 m of path: the nearer by path is walked to" );
	me.collectKeepEnt = 12;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 12, "collect (fix 1): the kept target stays while it is in the ring, though another is nearer: no flip between two near hostages" );
	h[1].pathToMe = 7.0f * m;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.targetEnt == 12, "collect (fix 1): the kept target stays whatever the other's path does" );
	h[2].pathToMe = 13.0f * m;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 11, "collect (fix 1): the kept target leaves the ring (13 m of path): the other one is collected" );
	me.collectKeepEnt = 0;
	h[2].pathToMe = 9.0f * m;
	h[1].pathToMe = -1.0f;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::LeadOut && o.endWhy == 3, "collect (fix 1): 9 m of path and not in the ring before does not enter it; path unknown is not in the ring: he leads out (none-left)" );
	h[2].ringBefore = true;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 12, "collect (fix 1): 9 m of path and in the ring before: still collected (the edge does not flip in and out)" );
	h[2].pathToMe = 7.0f * m;
	h[2].pos[1] = 0.0f;
	h[2].pos[0] = 2.0f * m;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::LeadOut && o.endWhy == 3, "collect (fix 1): 2 m straight but 7 m of path (a wall between): the path factor keeps it out of the ring, he leads out" );
	h[2] = HV( 12, 1.0f * m, 0 );
	h[2].pathToMe = 1.2f * m;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 12, "collect (fix 1): a hostage in the call stand is called" );
	// the cap and the full group
	h[2] = HV( 12, 6.0f * m, 2.0f * m );
	h[2].pathToMe = 7.0f * m;
	me.sinceFirstFollowerS = 7.9f;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.endWhy == 0, "collect (fix 1): 7.9 s after the first follower he still collects" );
	me.sinceFirstFollowerS = 8.0f;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::LeadOut && o.endWhy == 1 && o.targetEnt == 10, "collect (fix 1): 8.0 s after the first follower he leads out with whoever follows (cap)" );
	me.sinceFirstFollowerS = 1.0f;
	HostageView four[5] = { HV( 40, 30 * m, 0 ), HV( 41, 30 * m, 5 * m ), HV( 44, 31 * m, 0 ), HV( 45, 31 * m, 2 * m ), HV( 42, 1.0f * m, 0 ) };
	for( int i = 0; i < 4; i++ )
	{
		four[i].following = true;
		four[i].leader = 3;
	}
	four[4].pathToMe = 1.2f * m;
	o = DecideHostageTask( me, four, 5, kCallStand );
	Check( o.task == HostageTask::LeadOut && o.endWhy == 2 && o.followers == 4, "collect (fix 1): four followers: he leads out at once (full)" );
	// the old rule: unchanged
	me.newRules = false;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 11 && o.endWhy == 0, "collect (fix 1): newRules false = the old rule (the nearest by straight distance within 8 m, no cap)" );
	me.sinceFirstFollowerS = 50.0f;
	o = DecideHostageTask( me, h, 3, kCallStand );
	Check( o.task == HostageTask::GoTo, "collect (fix 1): newRules false ignores the cap" );
	Check( kCollectCapS == 8.0f && kGotoGiveUpNewS == 8.0f && kUnreachableForgetNewS == 30.0f && kStallWindowS == 2.0f, "collect (fix 1): the constants (cap 8 s, give-up 8 s, forget 30 s, stall window 2 s)" );
}

void TestCallFromStall( void )
{
	const float m = kHostageUnitsPerMeter;
	Check( CallFromStall( 0.49f * m, 2.0f, true, 5.0f * m ) && !CallFromStall( 0.5f * m, 2.0f, true, 5.0f * m ), "stall call (fix 2): a gain of 0.49 m in 2 s is a stall, 0.5 m is not" );
	Check( !CallFromStall( 0.0f, 1.99f, true, 5.0f * m ) && CallFromStall( 0.0f, 2.0f, true, 5.0f * m ), "stall call (fix 2): the window is 2 s" );
	Check( !CallFromStall( 0.0f, 2.0f, false, 5.0f * m ), "stall call (fix 2): the hostage must be in sight (a body, a follower or another hostage in the way blocks it)" );
	Check( CallFromStall( 0.0f, 2.0f, true, 15.0f * m ) && !CallFromStall( 0.0f, 2.0f, true, 15.01f * m ), "stall call (fix 2): within 15 m (15.0 in, 15.01 out)" );
	Check( CallFromStall( -3.0f * m, 2.0f, true, 5.0f * m ), "stall call (fix 2): a walk that lost ground is a stall" );
	Check( !CallFromStall( 0.0f, 2.0f, true, -1.0f ) && !CallFromStall( 0.0f, 2.0f, true, NAN ), "stall call (fix 2): an unknown distance never calls" );
}

void TestFileThroughZone( void )
{
	const float m = kHostageUnitsPerMeter;
	Check( FileLengthU( 0 ) == 0.0f && FileLengthU( -1 ) == 0.0f, "file: no follower, no file" );
	Check( fabsf( FileLengthU( 1 ) - 1.5f * m ) < 0.01f && fabsf( FileLengthU( 2 ) - 2.6f * m ) < 0.01f && fabsf( FileLengthU( 3 ) - 3.7f * m ) < 0.01f && fabsf( FileLengthU( 4 ) - 4.8f * m ) < 0.01f, "file: 1.5 m + 1.1 m per further follower (1.5, 2.6, 3.7, 4.8 m)" );
	// the 128 u point zone of cs_italy: the leader at its middle, 64 u (1.6 m) in, 128 u (3.25 m) deep
	Check( !FileFitsZone( 128.0f, 64.0f, 4 ) && !FileFitsZone( 128.0f, 64.0f, 2 ) && FileFitsZone( 128.0f, 64.0f, 1 ), "file: in a 128 u box with the leader at the middle a file of 4 or 2 does not fit, one follower does (1.5 m <= 1.6 m)" );
	Check( FileFitsZone( 10.0f * m, 5.0f * m, 4 ) && !FileFitsZone( 10.0f * m, 4.7f * m, 4 ), "file: a 10 m brush with the leader 5 m in fits 4 followers (4.8 m); 4.7 m in does not" );
	Check( !FileFitsZone( 2.0f * m, 6.0f * m, 4 ), "file: the room is at most the zone's own depth" );
	Check( fabsf( WalkThroughPastEdgeU( 4 ) - 5.3f * m ) < 0.01f && fabsf( WalkThroughPastEdgeU( 0 ) - 0.5f * m ) < 0.01f, "file: the walk goes on past the far edge by the file plus 0.5 m (5.3 m for 4 followers)" );
}

void TestGuardRoles( void )
{
	namespace es = tf_bot_escort;
	Check( es::GuardsWanted76( 1, 1 ) == 0 && es::GuardsWanted76( 2, 1 ) == 1 && es::GuardsWanted76( 3, 1 ) == 1 && es::GuardsWanted76( 4, 1 ) == 1 && es::GuardsWanted76( 5, 2 ) == 2 && es::GuardsWanted76( 6, 2 ) == 2 && es::GuardsWanted76( 10, 2 ) == 2, "guards (task 76, tf_dev_rescue_76; CHANGED by H177 P15cx.7: the default rule is GuardsWanted, this is the kept 76 rule under its new name): one per rescuer, never more than the players that are not rescuers (1 -> 0, 2 to 4 -> 1, 5 or more -> 2)" );
	Check( es::GuardsWanted76( 0, 1 ) == 0 && es::GuardsWanted76( 5, 0 ) == 0 && es::GuardsWanted76( 2, 2 ) == 0 && es::GuardsWanted76( 3, 5 ) == 0, "guards: no players, no rescuers or all rescuers -> 0" );
	es::RoleSplit3 r = es::RescueGuardRoles( 5, 0, 5, true );
	Check( r.botRescuers == 2 && r.guards == 2 && r.attackers == 1 && r.dropped == 0, "guard roles (task 76 rule, rescue76 true): a 5 v 5 of bots: 2 rescuers, 2 guards, 1 attacker" );
	r = es::RescueGuardRoles( 5, 0, 5 );
	Check( r.botRescuers == 2 && r.guards == 1 && r.attackers == 2 && r.dropped == 0, "guard roles (H177, CHANGED row: was 2 / 2 / 1): a 5 v 5 of bots: 2 rescuers, 1 guard, 2 attackers" );
	r = es::RescueGuardRoles( 1, 0, 1 );
	Check( r.botRescuers == 1 && r.guards == 0 && r.attackers == 0 && r.dropped == 0, "guard roles: a lone bot rescues (no guard, no attacker)" );
	r = es::RescueGuardRoles( 2, 0, 2 );
	Check( r.botRescuers == 1 && r.guards == 0 && r.attackers == 1 && r.dropped == 0, "guard roles (H177, CHANGED row: was 1 / 1 / 0): two bots: a rescuer and an attacker, no guard" );
	r = es::RescueGuardRoles( 2, 0, 1 );
	Check( r.botRescuers == 1 && r.guards == 0 && r.attackers == 0 && r.dropped == 0, "guard roles (H177, CHANGED: dropped was 2): one bot and a human who does not lead: the bot rescues, no guard wanted" );
	r = es::RescueGuardRoles( 5, 1, 4 );
	Check( r.botRescuers == 1 && r.guards == 1 && r.attackers == 2, "guard roles (H177, CHANGED row: was 1 / 2 / 1): a human leads: one bot rescuer and one guard, two attackers" );
	r = es::RescueGuardRoles( 5, 0, 3 );
	Check( r.botRescuers == 2 && r.guards == 1 && r.attackers == 0 && r.dropped == 1, "guard roles (H177, CHANGED: dropped was 2): 5 players with 3 bots: 2 rescuers, 1 guard, no attacker" );
	r = es::RescueGuardRoles( 5, 0, 4 );
	Check( r.botRescuers == 2 && r.guards == 1 && r.attackers == 1 && r.dropped == 0, "guard roles (H177, CHANGED row: was 2 / 2 / 0): 4 bots: 2 rescuers, 1 guard, 1 attacker" );
	r = es::RescueGuardRoles( 10, 0, 0 );
	Check( r.botRescuers == 0 && r.guards == 0 && r.attackers == 0, "guard roles: no bots, no roles" );
	r = es::RescueGuardRoles( 10, 0, 9 );
	Check( r.botRescuers == 2 && r.guards == 1 && r.attackers == 6, "guard roles (H177, CHANGED row: was 2 / 2 / 5): a big team: 2 rescuers, 1 guard, the rest attack (H137)" );
	Check( es::GuardAction( false, 0.0f ) == es::GuardMove::Cover && es::GuardAction( false, 16.0f * es::kUnitsPerMeter ) == es::GuardMove::Cover && es::GuardAction( false, 16.1f * es::kUnitsPerMeter ) == es::GuardMove::Return, "guard action: collecting: cover the group, beyond 8 m + 8 m walk back" );
	Check( es::GuardAction( true, 5.0f * es::kUnitsPerMeter ) == es::GuardMove::Ahead && es::GuardAction( true, 17.0f * es::kUnitsPerMeter ) == es::GuardMove::Return, "guard action: on the lead: ahead of the leader, beyond the leash walk back" );
	Check( !strcmp( es::GuardMoveName( es::GuardMove::Cover ), "cover" ) && !strcmp( es::GuardMoveName( es::GuardMove::Ahead ), "ahead" ) && !strcmp( es::GuardMoveName( es::GuardMove::Return ), "return" ), "guard action: the names" );
	Check( es::GuardMayFight( 20.0f * es::kUnitsPerMeter, false ) && !es::GuardMayFight( 20.1f * es::kUnitsPerMeter, false ) && es::GuardMayFight( 50.0f * es::kUnitsPerMeter, true ), "guard fight: an enemy within 20 m of the group, or one that hit him" );
	const bool ga[2] = { false, true };
	const float ad[2] = { 30.0f, 10.0f };
	const bool aa[2] = { true, false };
	bool isGuard = false;
	Check( es::PickSuccessor( ga, 2, ad, aa, 2, &isGuard ) == 1 && isGuard, "successor: a living guard takes the dead rescuer's place first" );
	const bool gn[2] = { false, false };
	Check( es::PickSuccessor( gn, 2, ad, aa, 2, &isGuard ) == 0 && !isGuard, "successor: no living guard: the nearest living attacker (H136)" );
	const bool ab[2] = { true, true };
	Check( es::PickSuccessor( nullptr, 0, ad, ab, 2, &isGuard ) == 1 && !isGuard, "successor: the nearest attacker of two" );
	Check( es::PickSuccessor( gn, 2, ad, nullptr, 0, &isGuard ) == -1 && es::PickSuccessor( nullptr, 0, nullptr, nullptr, 0, nullptr ) == -1, "successor: nobody -> -1" );
}

void TestRescuerLeash( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	Check( es::RescuerMayFight( 15.0f * m, 30.0f * m, 10.0f, false ) && !es::RescuerMayFight( 15.1f * m, 30.0f * m, 10.0f, false ), "rescuer leash (H173): an enemy within 15 m of him is fought (15.0 in, 15.1 out)" );
	Check( es::RescuerMayFight( 30.0f * m, 15.0f * m, 10.0f, false ) && !es::RescuerMayFight( 30.0f * m, 15.1f * m, 10.0f, false ), "rescuer leash (H173): an enemy within 15 m of the hostage group is fought" );
	Check( es::RescuerMayFight( 40.0f * m, 40.0f * m, 2.0f, false ) && !es::RescuerMayFight( 40.0f * m, 40.0f * m, 2.1f, false ) && !es::RescuerMayFight( 40.0f * m, 40.0f * m, -1.0f, false ), "rescuer leash (H173): a far enemy is fought only when he hit the bot within 2 s" );
	Check( es::RescuerMayFight( 90.0f * m, 90.0f * m, 99.0f, true ), "rescuer leash (H173): a leader fights by H111" );
	Check( !es::RescuerMayThrow( false ) && es::RescuerMayThrow( true ), "rescuer leash (H173): no grenade before he leads" );
	Check( es::RescuerMustReturn( 15.1f * m, false ) && !es::RescuerMustReturn( 15.0f * m, false ) && !es::RescuerMustReturn( 80.0f * m, true ), "rescuer leash (H173): beyond 15 m of the group he walks back, a leader does not" );
}

void TestPickRescueRouteNow( void )
{
	namespace es = tf_bot_escort;
	using S = es::RouteState;
	const S a[2] = { S::Unsafe, S::Unsafe };
	const float la[2] = { 3000.0f, 2000.0f }, va[2] = { 0.8f, 0.6f };
	es::RouteChoiceIn in = { 2, a, la, va, nullptr, 0.0f };
	Check( es::PickRescueRouteNow( in ) == 0, "route now (H174): every route unsafe: he still leaves at once on the best-valued one" );
	const S b[2] = { S::Unsafe, S::Unknown };
	const float vb[2] = { 0.9f, 0.3f };
	in = { 2, b, la, vb, nullptr, 0.0f };
	Check( es::PickRescueRouteNow( in ) == 1, "route now (H174): an unsafe route is skipped while another one is not" );
	const S c[3] = { S::Unknown, S::HalfClear, S::Clear };
	const float lc[3] = { 3000.0f, 2000.0f, 2500.0f }, vc[3] = { 0.62f, 0.60f, 0.3f };
	in = { 3, c, lc, vc, nullptr, 0.0f };
	Check( es::PickRescueRouteNow( in ) == 1, "route now (H174): the state does not matter, only the value: a tie within 0.05 goes to the shorter (a clear route of value 0.3 loses)" );
	const float vd[3] = { 0.9f, 0.6f, 0.8f };
	in.value = vd;
	Check( es::PickRescueRouteNow( in ) == 0, "route now (H174): the best value wins whatever the state" );
	in.value = nullptr;
	Check( es::PickRescueRouteNow( in ) == 1, "route now (H174): no values: the shortest" );
	in.n = 0;
	Check( es::PickRescueRouteNow( in ) == -1, "route now (H174): no route -> -1" );
	es::RouteChoiceIn none = { 2, nullptr, la, va, nullptr, 0.0f };
	Check( es::PickRescueRouteNow( none ) == -1, "route now (H174): no states -> -1" );
	Check( es::RescuerSwitchesNow( S::Unsafe, S::Unknown, 0.5f, 0.5f, true ) && es::RescuerSwitchesNow( S::Unsafe, S::Clear, 0.5f, 0.9f, true ), "switch now (H174): at a junction from an unsafe route to a route that is not unsafe and not worse" );
	Check( !es::RescuerSwitchesNow( S::Unsafe, S::Clear, 0.5f, 0.4f, true ) && !es::RescuerSwitchesNow( S::Unsafe, S::Clear, 0.5f, 0.9f, false ) && !es::RescuerSwitchesNow( S::Clear, S::Clear, 0.5f, 0.9f, true ) && !es::RescuerSwitchesNow( S::Unsafe, S::Unsafe, 0.5f, 0.9f, true ), "switch now (H174): not to a worse route, not away from a junction, not from a safe route, not to an unsafe one" );
}

// ---- P15cx.7 (H177 to H181) ----
void TestGuardsWantedH177( void )
{
	namespace es = tf_bot_escort;
	Check( es::GuardsWanted( 5, 2 ) == 1 && es::GuardsWanted( 10, 2 ) == 1 && es::GuardsWanted( 3, 2 ) == 1 && es::GuardsWanted( 2, 2 ) == 0, "guards H177: 2 rescuers -> 1 guard (none when nobody else is left)" );
	Check( es::GuardsWanted( 1, 1 ) == 0 && es::GuardsWanted( 2, 1 ) == 0 && es::GuardsWanted( 3, 1 ) == 1 && es::GuardsWanted( 8, 1 ) == 1, "guards H177: 1 rescuer -> a guard only with at least 2 other players (2 players: none, 3: one)" );
	Check( es::GuardsWanted( 0, 1 ) == 0 && es::GuardsWanted( 5, 0 ) == 0, "guards H177: no players or no rescuer -> 0" );
	bool ok = true;
	for( int players = 1; players <= 8; players++ )
		for( int humans = 0; humans <= 2 && humans < players; humans++ )
			for( int lead = 0; lead <= 2 && lead <= humans; lead++ )
			{
				const int bots = players - humans;
				const es::RoleSplit3 r = es::RescueGuardRoles( players, lead, bots );
				if( r.botRescuers + r.guards + r.attackers != bots || r.guards > 1 || r.guards < 0 || r.attackers < 0 )
					ok = false;
			}
	Check( ok, "guard roles H177: players 1 to 8 x humans 0-2 x human leaders 0-2: the roles add up to the bots, at most one guard" );
	const es::RoleSplit3 r3 = es::RescueGuardRoles( 3, 0, 3 ), r2 = es::RescueGuardRoles( 2, 0, 2 );
	Check( r3.botRescuers == 1 && r3.guards == 1 && r3.attackers == 1 && r2.botRescuers == 1 && r2.guards == 0 && r2.attackers == 1, "guard roles H177: 3 bots: rescuer, guard, attacker; 2 bots: rescuer, attacker" );
}

void TestPickCoveredRescuer( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	es::CoverCand c[2] = { { 0, 100.0f * m, true }, { 0, 80.0f * m, false } };
	Check( es::PickCoveredRescuer( c, 2, -1, 99.0f ) == 0, "cover H177: nobody leads: the rescuer assigned at Live" );
	c[1].followers = 1;
	Check( es::PickCoveredRescuer( c, 2, -1, 99.0f ) == 1, "cover H177: the one who leads followers" );
	c[0].followers = 2;
	Check( es::PickCoveredRescuer( c, 2, -1, 99.0f ) == 0, "cover H177: both lead: more followers" );
	c[1].followers = 2;
	Check( es::PickCoveredRescuer( c, 2, -1, 99.0f ) == 0, "cover H177: a tie of followers: the one farther from his zone" );
	c[1].routeToZoneU = 120.0f * m;
	Check( es::PickCoveredRescuer( c, 2, -1, 99.0f ) == 1, "cover H177: ... the farther one is the other" );
	Check( es::PickCoveredRescuer( c, 2, 0, 4.9f ) == 0 && es::PickCoveredRescuer( c, 2, 0, 5.0f ) == 1, "cover H177: a switch only after 5 s" );
	Check( es::PickCoveredRescuer( c, 0, -1, 9.0f ) == -1 && es::PickCoveredRescuer( nullptr, 2, -1, 9.0f ) == -1, "cover H177: nobody -> -1" );
}

void TestLeaderNoStop( void )
{
	namespace es = tf_bot_escort;
	bool any = false;
	for( float d = 0.0f; d < 3000.0f; d += 37.0f )
		for( float t = 0.0f; t < 10.0f; t += 0.3f )
			any = any || es::LeaderStopsForFight( false, d, t );
	Check( !any, "leader H178: a leader never stops for a fight (any distance, any time)" );
	Check( es::LeaderStopsForFight( true, 15.0f * es::kUnitsPerMeter, 1.9f ) && !es::LeaderStopsForFight( true, 15.1f * es::kUnitsPerMeter, 1.0f ) && !es::LeaderStopsForFight( true, 5.0f * es::kUnitsPerMeter, 2.0f ), "leader H178: tf_dev_rescue_76 keeps the 2 s stop within 15 m" );
}

void TestNextGroup( void )
{
	namespace es = tf_bot_escort;
	Check( es::GroupDone( 0 ) && !es::GroupDone( 1 ), "second trip H180: a group is done when no living hostage of it is free" );
	es::GroupCand g[4] = { { 0, false, 10.0f }, { 2, true, 20.0f }, { 1, false, 90.0f }, { 3, false, 50.0f } };
	Check( es::PickNextGroup( g, 4 ) == 3, "second trip H180: the nearest group with something to fetch that nobody else has" );
	g[3].claimedByOther = true;
	Check( es::PickNextGroup( g, 4 ) == 2, "second trip H180: a claimed group is skipped" );
	g[2].fetchable = 0;
	Check( es::PickNextGroup( g, 4 ) == -1 && es::PickNextGroup( nullptr, 3 ) == -1 && es::PickNextGroup( g, 0 ) == -1, "second trip H180: none left -> -1 (he hunts)" );
	es::GroupCand u[2] = { { 1, false, -1.0f }, { 1, false, 30.0f } };
	Check( es::PickNextGroup( u, 2 ) == 1, "second trip H180: a known path beats an unknown one" );
}

void TestRescuerAt30( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	Check( es::RescuerAt30( 15.0f * m, 0.0f, true ) == es::At30State::AtGroup && es::RescuerAt30( 15.01f * m, 0.0f, false ) == es::At30State::Strayed, "at30 H181: at the group within 15 m (15.0 in, 15.01 out with no gain)" );
	Check( es::RescuerAt30( 40.0f * m, 5.0f * m, false ) == es::At30State::Walking && es::RescuerAt30( 40.0f * m, 4.9f * m, false ) == es::At30State::Strayed, "at30 H181: walking when the way to the group shrank by 5 m in 5 s (5.0 yes, 4.9 no)" );
	Check( es::RescuerAt30( 40.0f * m, 9.0f * m, true ) == es::At30State::Strayed && es::RescuerAt30( -1.0f, 9.0f * m, false ) == es::At30State::Walking, "at30 H181: a hunt since Live is strayed whatever the gain" );
	Check( !strcmp( es::At30StateName( es::At30State::AtGroup ), "at-group" ) && !strcmp( es::At30StateName( es::At30State::Walking ), "walking" ) && !strcmp( es::At30StateName( es::At30State::Strayed ), "strayed" ), "at30 H181: the names" );
}

// ---- P15cx.8 (H182) ----
void TestFrontAlong( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	es::FrontMark a[5] = { { 40 * m, 1, true, true, 2 * m }, { 90 * m, 1, false, true, 2 * m }, { 80 * m, 1, true, false, 2 * m }, { 70 * m, 1, true, true, 8.1f * m }, { 60 * m, 20.0f, true, true, 1 * m } };
	Check( fabsf( es::FrontAlong( a, 5 ) - 40 * m ) < 0.01f, "front C1: dead, not clearing, beyond 8 m of the route and 20 s old marks are ignored" );
	a[3].lateralU = 8.0f * m;
	Check( fabsf( es::FrontAlong( a, 5 ) - 70 * m ) < 0.01f, "front C1: exactly 8 m off the route counts; the greatest along wins" );
	a[4].ageS = 19.9f;
	Check( fabsf( es::FrontAlong( a, 5 ) - 70 * m ) < 0.01f && es::FrontAlong( nullptr, 3 ) == -1.0f && es::FrontAlong( a, 0 ) == -1.0f, "front C1: 19.9 s old still counts (60 m < 70 m); no marks -> -1" );
}

void TestRescuerFollow( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	es::GoAloneWhy w;
	es::FollowIn in = { 10 * m, 18.1f * m, false, false, 0.0f };
	Check( es::RescuerFollow( in, &w ) == es::FollowMove::Walk && w == es::GoAloneWhy::None, "follow C2: the front more than 8 m ahead: walk" );
	in.frontAlong = 18.0f * m;
	Check( es::RescuerFollow( in, &w ) == es::FollowMove::Hold, "follow C2: the front exactly 8 m ahead: hold" );
	in.frontAlong = -1.0f;
	Check( es::RescuerFollow( in, &w ) == es::FollowMove::Hold, "follow C5: no cleared front: hold (never alone)" );
	Check( fabsf( es::FollowTargetAlong( 30 * m ) - 22 * m ) < 0.01f && es::FollowTargetAlong( 3 * m ) == 0.0f, "follow C2: the walk target is 8 m behind the front, never below 0" );
	in.lastAlive = true;
	Check( es::RescuerFollow( in, &w ) == es::FollowMove::GoAlone && w == es::GoAloneWhy::LastAlive && !strcmp( es::GoAloneWhyName( w ), "last-alive" ), "follow C5 a: the last living Special Force player goes alone" );
	in.lastAlive = false;
	in.onlyHumansLeft = true;
	in.humansAbsentS = 19.9f;
	Check( es::RescuerFollow( in, &w ) == es::FollowMove::Hold, "follow C5 b: only humans left, 19.9 s: still holds" );
	in.humansAbsentS = 20.0f;
	Check( es::RescuerFollow( in, &w ) == es::FollowMove::GoAlone && w == es::GoAloneWhy::NoBotTeammate, "follow C5 b: 20 s with no human within the band: goes" );
	in.onlyHumansLeft = false;
	in.frontAlong = 60 * m;
	Check( es::RescuerFollow( in, &w ) == es::FollowMove::Walk, "follow: with teammates and a front he walks" );
}

void TestClearerHolds( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	Check( !es::ClearerHolds( 30.0f * m, false ) && es::ClearerHolds( 30.1f * m, false ), "clearer C2: holds beyond 30 m ahead (30.0 goes on)" );
	Check( es::ClearerHolds( 25.0f * m, true ) && es::ClearerHolds( 20.1f * m, true ) && !es::ClearerHolds( 20.0f * m, true ), "clearer C2: a holding clearer goes on only within 20 m (hysteresis)" );
	Check( !es::ClearerHolds( 25.0f * m, false ) && !es::ClearerHolds( -5.0f * m, true ), "clearer C2: 25 m ahead does not start a hold; behind the rescuer never holds" );
}

void TestDealClearers( void )
{
	namespace es = tf_bot_escort;
	int per[4] = {};
	const int f1[1] = { 2 };
	const float l1[1] = { 100.0f };
	Check( es::DealClearers( f1, l1, 1, 3, per ) == 3 && per[0] == 3, "clearers C3: one leader takes all the attackers" );
	const int f2[2] = { 1, 3 };
	const float l2[2] = { 100.0f, 90.0f };
	Check( es::DealClearers( f2, l2, 2, 3, per ) == 3 && per[0] == 1 && per[1] == 2, "clearers C3: two leaders, 3 attackers: 2 to the one with more followers, 1 to the other" );
	const int f3[2] = { 2, 2 };
	Check( es::DealClearers( f3, l2, 2, 3, per ) == 3 && per[0] == 2 && per[1] == 1, "clearers C3: a tie of followers goes to the longer route" );
	Check( es::DealClearers( f2, l2, 2, 1, per ) == 1 && per[0] == 0 && per[1] == 1, "clearers C3: one attacker, two leaders: the one with more followers" );
	Check( es::DealClearers( f2, l2, 2, 0, per ) == 0 && per[0] == 0 && per[1] == 0 && es::DealClearers( f2, l2, 0, 3, per ) == 0, "clearers C3: no attacker, or no leader: none dealt" );
}

void TestGroupEscortP15cx11( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	// H191: the attackers dealt over the rescuers
	{
		int per[8] = {};
		const int h1[2] = { 3, 1 };
		Check( es::DealGroupAttackers( h1, 2, 3, per ) == 3 && per[0] == 2 && per[1] == 1, "P15cx.11 DealGroupAttackers: 3 attackers, hostages 3 / 1: 2 and 1 (one each first, then the most hostages per attacker)" );
		Check( es::DealGroupAttackers( h1, 2, 1, per ) == 1 && per[0] == 1 && per[1] == 0, "P15cx.11 DealGroupAttackers: one attacker goes to the rescuer with the most hostages" );
		const int h2[2] = { 2, 2 };
		Check( es::DealGroupAttackers( h2, 2, 4, per ) == 4 && per[0] == 2 && per[1] == 2, "P15cx.11 DealGroupAttackers: equal hostages: split evenly" );
		Check( es::DealGroupAttackers( h2, 0, 4, per ) == 0 && es::DealGroupAttackers( h2, 2, 0, per ) == 0 && per[0] == 0, "P15cx.11 DealGroupAttackers: no rescuer or no attacker: none" );
	}
	// H191: the group state (10 m, min( 2, alive ), 15 s)
	using es::GroupState;
	Check( es::GroupStateFor( false, 2, 2, 99.0f ) == GroupState::Gathering, "P15cx.11 GroupState: the collect has not ended: gathering" );
	Check( es::GroupStateFor( true, 2, 2, 1.0f ) == GroupState::Moving && es::GroupStateFor( true, 1, 2, 1.0f ) == GroupState::Forming, "P15cx.11 GroupState: two of two attackers near: moving; one of two: forming" );
	Check( es::GroupStateFor( true, 1, 1, 0.0f ) == GroupState::Moving && es::GroupStateFor( true, 0, 1, 0.0f ) == GroupState::Forming, "P15cx.11 GroupState: min( 2, alive ) = 1 with one attacker" );
	Check( es::GroupStateFor( true, 0, 3, 14.9f ) == GroupState::Forming && es::GroupStateFor( true, 0, 3, 15.0f ) == GroupState::Moving, "P15cx.11 GroupState: forming lasts at most 15 s after the collect" );
	Check( es::GroupStateFor( true, 0, 0, 0.0f ) == GroupState::Moving && !strcmp( es::GroupStateName( GroupState::Forming ), "forming" ) && !strcmp( es::GroupStateName( GroupState::Moving ), "moving" ) && !strcmp( es::GroupStateName( GroupState::Gathering ), "gathering" ), "P15cx.11 GroupState: no attacker alive: moving at once; the names" );
	// H190: the guide
	{
		const float along[3] = { 30 * m, 12 * m, 5 * m };
		bool alive[3] = { true, true, true };
		Check( es::PickGuide( along, alive, 3, 10 * m ) == 1, "P15cx.11 PickGuide: the nearest ahead of the first hostage" );
		alive[1] = false;
		Check( es::PickGuide( along, alive, 3, 10 * m ) == 0, "P15cx.11 PickGuide: a dead one is skipped" );
		alive[0] = false;
		Check( es::PickGuide( along, alive, 3, 10 * m ) == 2, "P15cx.11 PickGuide: none ahead: the nearest behind" );
		alive[2] = false;
		Check( es::PickGuide( along, alive, 3, 10 * m ) == -1 && es::PickGuide( along, alive, 0, 0 ) == -1, "P15cx.11 PickGuide: none alive: -1 (the rescuer guides)" );
	}
	// H192: the formation targets
	Check( fabsf( es::PointTargetAlong( 20 * m ) - 28 * m ) < 0.01f && es::PointTargetAlong( 20 * m ) - 20 * m <= es::kPointCapU, "P15cx.11 PointTargetAlong: guide + 8 m, within 6-10 m and the 15 m cap" );
	Check( fabsf( es::RearTargetAlong( 20 * m ) - 16 * m ) < 0.01f && es::RearTargetAlong( 2 * m ) == 0.0f, "P15cx.11 RearTargetAlong: last hostage - 4 m (3-5 m), never below 0" );
	Check( es::RearFacesBack( false ) && !es::RearFacesBack( true ), "P15cx.11 RearFacesBack: back unless an enemy is seen ahead" );
	// H193: the stops and the stuck ladder
	using es::GroupStopWhy;
	Check( es::GroupStopAllowed( GroupStopWhy::None, 5.0f ) && !es::GroupStopAllowed( GroupStopWhy::None, 5.1f ), "P15cx.11 GroupStopAllowed: no reason: at most 5 s" );
	Check( es::GroupStopAllowed( GroupStopWhy::Call, 60.0f ) && es::GroupStopAllowed( GroupStopWhy::HostageLag, 6.0f ) && es::GroupStopAllowed( GroupStopWhy::InZone, 30.0f ) && es::GroupStopAllowed( GroupStopWhy::Forming, 15.0f ) && !es::GroupStopAllowed( GroupStopWhy::Stuck, 0.1f ), "P15cx.11 GroupStopAllowed: a named reason is allowed, stuck never" );
	Check( !strcmp( es::GroupStopName( GroupStopWhy::HostageLag ), "lag" ) && !strcmp( es::GroupStopName( GroupStopWhy::None ), "none" ), "P15cx.11 GroupStopName" );
	using es::StuckAct;
	Check( es::LeaderStuck( 0.4f * m, 2.9f ) == StuckAct::None && es::LeaderStuck( 0.4f * m, 3.0f ) == StuckAct::Replan && es::LeaderStuck( 0.4f * m, 6.0f ) == StuckAct::Unstuck && es::LeaderStuck( 0.4f * m, 9.0f ) == StuckAct::SkipNode && es::LeaderStuck( 0.5f * m, 20.0f ) == StuckAct::None, "P15cx.11 LeaderStuck: 3 s replan, 6 s unstuck, 9 s skip-node, 0.5 m of progress is none" );
	// H194: the 30 s check
	Check( es::At30AtSpawn( 7.9f * m, false ) && !es::At30AtSpawn( 8.1f * m, false ) && !es::At30AtSpawn( 2.0f * m, true ) && !es::At30AtSpawn( -1.0f, false ), "P15cx.11 At30AtSpawn: within 8 m of its start and not forming fails; forming passes; no start passes" );
	// H196: the Ghost match group
	Check( es::GhostGroupMode( true, true ) && !es::GhostGroupMode( true, false ) && !es::GhostGroupMode( false, true ), "P15cx.11 GhostGroupMode: a Ghost match and a hostage round" );
	Check( es::GhostSectorFor( 0, 1, false ) == 0.0f && es::GhostSectorFor( 1, 2, false ) == 180.0f && es::GhostSectorFor( 1, 3, false ) == 135.0f && es::GhostSectorFor( 2, 3, false ) == -135.0f && es::GhostSectorFor( 3, 4, false ) == 180.0f && es::GhostSectorFor( 0, 4, true ) == 180.0f, "P15cx.11 GhostSectorFor: front, rear, the two rear quarters; the leading rescuer takes the rear" );
	using es::GhostPace;
	Check( es::GhostGroupPace( 8.0f * m, 0, 0 ) == GhostPace::Walk && es::GhostGroupPace( 10.0f * m, 0, 0 ) == GhostPace::Slow && es::GhostGroupPace( 15.0f * m, 4.4f, 0 ) == GhostPace::Slow && es::GhostGroupPace( 15.0f * m, 4.5f, 0 ) == GhostPace::Hold, "P15cx.11 GhostGroupPace (H197 tuned): walk, slow beyond 9 m, hold beyond 14 m for 4.5 s" );
	Check( es::GhostGroupPace( 15.0f * m, 9.0f, 9.9f ) == GhostPace::Hold && es::GhostGroupPace( 15.0f * m, 20.0f, 10.0f ) == GhostPace::Slow, "P15cx.11 GhostGroupPace: a hold lasts at most 10 s" );
	Check( !es::GhostMayHunt( true ) && es::GhostMayHunt( false ), "P15cx.11 H199 GhostMayHunt: never while a hostage needs rescue, the old behaviour when none is left" );
	Check( es::GhostMayChase( 7.0f * m ) && !es::GhostMayChase( 7.1f * m ), "P15cx.11 GhostMayChase: within 7 m of the centre" );
}

void TestKeeperCount( void )
{
	using tf_bot_route_ambush::KeeperCount;
	Check( KeeperCount( 0, 1 ) == 0 && KeeperCount( 1, 1 ) == 0 && KeeperCount( 5, 0 ) == 0, "P15cx.10 H189 KeeperCount: no bot, one bot or no cluster -> no keeper" );
	Check( KeeperCount( 2, 1 ) == 1 && KeeperCount( 3, 1 ) == 1 && KeeperCount( 3, 2 ) == 1, "P15cx.10 H189 KeeperCount: 2-3 bots -> 1 keeper, never over half" );
	Check( KeeperCount( 5, 1 ) == 1 && KeeperCount( 5, 2 ) == 2 && KeeperCount( 9, 5 ) == 2 && KeeperCount( 4, 3 ) == 2, "P15cx.10 H189 KeeperCount: 5 bots: 1 on one cluster, 2 on two; never over 2 or over half" );
}

void TestFrontStalledAt30( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	Check( !es::FrontStalled( 9.9f ) && es::FrontStalled( 10.0f ), "stall C5: the front stalls after 10 s" );
	Check( es::RescuerAt30H182( 10 * m, 0, false, false ) == es::At30State2::AtGroup && es::RescuerAt30H182( 40 * m, 5 * m, false, false ) == es::At30State2::Walking && es::RescuerAt30H182( 40 * m, 0, false, true ) == es::At30State2::Held && es::RescuerAt30H182( 40 * m, 0, false, false ) == es::At30State2::Strayed, "at30 C6: at-group, walking, held (behind the front), strayed" );
	Check( !strcmp( es::At30State2Name( es::At30State2::Held ), "held" ) && !strcmp( es::At30State2Name( es::At30State2::Strayed ), "strayed" ), "at30 C6: the names" );
}

void TestHostageLineOfFire( void )
{
	{
		// P15cv.5 (H127): a Special Force shooter holds for every living hostage, a Rebel for none
		using namespace tf_hostage_control;
		const Control all[] = { Control::Held, Control::LedBySf, Control::Lost, Control::EscapingAlone };
		bool sfAll = true, rebelNone = true;
		for( Control c : all )
		{
			sfAll = sfAll && HoldsFireFor( false, c );
			rebelNone = rebelNone && !HoldsFireFor( true, c );
		}
		Check( sfAll, "P15cv.5 H127: a Special Force shooter holds fire for a hostage in every state" );
		Check( rebelNone, "P15cv.5 H127: a Rebel holds fire for no hostage (Held, Led by SF, Lost, Escaping alone)" );
		Check( !HoldsFireFor( true, Control::Rescued ) && !HoldsFireFor( true, Control::Dead ) && !HoldsFireFor( false, Control::Dead ) && !HoldsFireFor( false, Control::Rescued ), "P15cq.9 D9.6: a rescued or dead hostage protects nothing" );
	}
	const float muzzle[3] = { 0, 0, 64 }, target[3] = { 1000, 0, 64 };
	float feet[1][3] = { { 500, 0, 0 } };
	float hgt[1] = { 72.0f };
	int which = -2;
	Check( HostageInLineOfFire( muzzle, target, feet, hgt, 1, &which ) && which == 0, "line of fire: a hostage between the muzzle and the target holds the shot" );
	feet[0][1] = 15.9f;
	Check( HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: beside the ray at 15.9 u: held" );
	feet[0][1] = 16.1f;
	which = -2;
	Check( !HostageInLineOfFire( muzzle, target, feet, hgt, 1, &which ) && which == -1, "line of fire: beside the ray at 16.1 u: not held (which = -1)" );
	feet[0][1] = 0.0f;
	feet[0][0] = 1020.0f;
	Check( !HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: behind the target (20 u): not held" );
	Check( HostageInLineOfFire( muzzle, target, feet, hgt, 1, nullptr, 10.0f ), "line of fire: behind the target (20 u) but inside the aim margin (16 + 10): held" );
	feet[0][0] = 1010.0f;
	Check( HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: right behind the target (10 u): a hostage beside the target is not shot at" );
	feet[0][0] = 995.0f;
	Check( HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: at the target's end (5 u short): held" );
	Check( AimMargin( 1000.0f ) == 20.0f && AimMargin( 5000.0f ) == kHostageAimMarginMax && AimMargin( 0.0f ) == 0.0f && AimMargin( -4.0f ) == 0.0f && AimMargin( NAN ) == 0.0f, "line of fire: the aim margin is 2 % of the distance, at most 24 u" );
	feet[0][0] = 960.0f;
	Check( HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: 40 u short of the target: held" );
	feet[0][0] = 500.0f;
	feet[0][2] = 90.0f;
	Check( !HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: a hostage standing far above the ray (feet 26 u over it): not held" );
	feet[0][2] = 64.0f - 72.0f - 17.0f;
	Check( !HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: the head 17 u under the ray: not held" );
	feet[0][2] = 64.0f - 8.0f - 72.0f;
	Check( HostageInLineOfFire( muzzle, target, feet, hgt, 1 ), "line of fire: the head just under the ray (within the radius): held" );
	feet[0][2] = 0.0f;
	// a shot straight down at a target at the hostage's feet
	const float down[3] = { 500, 0, 0 }, high[3] = { 500, 0, 300 };
	feet[0][0] = 500;
	feet[0][1] = 0.0f;
	Check( HostageInLineOfFire( high, down, feet, hgt, 1 ), "line of fire: a shot straight down through the hostage's body to its feet is held (the line runs along the capsule)" );
	// two hostages: the second one holds, which = 1
	float two[2][3] = { { 500, 100, 0 }, { 300, 5, 0 } };
	float h2[2] = { 72.0f, 72.0f };
	which = -2;
	Check( HostageInLineOfFire( muzzle, target, two, h2, 2, &which ) && which == 1, "line of fire: the one in the line is reported (second of two)" );
	Check( !HostageInLineOfFire( muzzle, target, feet, hgt, 0 ) && !HostageInLineOfFire( muzzle, target, nullptr, hgt, 1 ) && !HostageInLineOfFire( nullptr, target, feet, hgt, 1 ) && !HostageInLineOfFire( muzzle, nullptr, feet, hgt, 1 )
		&& !HostageInLineOfFire( muzzle, target, feet, nullptr, 1 ), "line of fire: no hostage, a null table, a null muzzle or target: not held" );
	// a zero-length shot
	float one[1][3] = { { 0, 0, 0 } };
	Check( HostageInLineOfFire( muzzle, muzzle, one, hgt, 1 ), "line of fire: a zero-length shot from inside a hostage's body is held" );
	one[0][0] = 500.0f;
	Check( !HostageInLineOfFire( muzzle, muzzle, one, hgt, 1 ), "line of fire: a zero-length shot far from the hostage holds nothing" );
	const float land[3] = { 0, 0, 0 };
	float hf[2][3] = { { 100, 0, 0 }, { 500, 0, 0 } };
	Check( HostageNearBlast( land, hf, 2, 150.0f ) && !HostageNearBlast( land, hf, 2, 99.0f ) && !HostageNearBlast( land, hf, 0, 150.0f ) && !HostageNearBlast( nullptr, hf, 2, 150.0f ), "frag blast: a hostage within the radius of the landing point stops the throw" );
}

// ---- P15ct.4: the Rebel holders and hunters, the real aim point ----
void TestZoneHolderCount( void )
{
	bool ok = true, atLeastHalf = true, notAbove = true, oneBotHolds = true;
	for( int zones = 1; zones <= 4; zones++ )
		for( int n = 0; n <= 32; n++ )
		{
			const int h = ZoneHolderCount( n, zones );
			if( n <= 0 )
			{
				ok = ok && h == 0;
				continue;
			}
			atLeastHalf = atLeastHalf && h >= ( n + 1 ) / 2;
			notAbove = notAbove && h <= n;
			const int half = ( n + 1 ) / 2, perZone = zones < n ? zones : n;
			ok = ok && h == ( half > perZone ? half : perZone );
			if( n == 1 )
				oneBotHolds = oneBotHolds && h == 1;
		}
	Check( ok, "P15ct.4 H87: ZoneHolderCount = max( ceil( n / 2 ), min( zones, n )) for n 0..32 and 1..4 zones, 0 for no bot" );
	Check( atLeastHalf && notAbove && oneBotHolds, "P15ct.4 H87: holders are at least half (rounded up), never more than the bots, and a single bot holds" );
	Check( ZoneHolderCount( 2, 1 ) == 1 && ZoneHolderCount( 5, 1 ) == 3 && ZoneHolderCount( 3, 4 ) == 3 && ZoneHolderCount( 8, 2 ) == 4 && ZoneHolderCount( 1, 3 ) == 1, "P15ct.4 H87: 2 bots 1 zone: 1 holder 1 hunter; 5 bots: 3 / 2; 3 bots 4 zones: 3 holders 0 hunters; 8 bots 2 zones: 4" );
	Check( ZoneHolderCount( 5, 0 ) == 3 && ZoneHolderCount( 4, -1 ) == 2 && ZoneHolderCount( -3, 2 ) == 0 && ZoneHolderCount( 0, 2 ) == 0, "P15ct.4 H87: no rescue zone: ceil( n / 2 ) with no per-zone minimum; no bot: 0" );
}

void TestDealZones( void )
{
	int out[8];
	const int routes1[] = { 1, 3, 2 };
	Check( DealZones( routes1, 3, 3, out ) == 3 && out[0] == 1 && out[1] == 1 && out[2] == 1, "P15ct.4 DealZones: three holders over three zones: one each" );
	Check( DealZones( routes1, 3, 5, out ) == 5 && out[1] == 3 && out[2] == 1 && out[0] == 1, "P15ct.4 DealZones: five holders: one each, then the zone with the most routes per holder (3 routes: it takes the extra two)" );
	Check( DealZones( routes1, 3, 2, out ) == 2 && out[1] == 1 && out[2] == 1 && out[0] == 0, "P15ct.4 DealZones: fewer holders than zones: the zones with the most routes first" );
	const int tie[] = { 2, 2, 2 };
	Check( DealZones( tie, 3, 2, out ) == 2 && out[0] == 1 && out[1] == 1 && out[2] == 0, "P15ct.4 DealZones: a tie goes to the lower zone index" );
	const int none[] = { 0, 0 };
	Check( DealZones( none, 2, 2, out ) == 2 && out[0] == 1 && out[1] == 1, "P15ct.4 DealZones: a zone no route reaches still gets one holder while holders last" );
	Check( DealZones( none, 2, 5, out ) == 5 && out[0] + out[1] == 5 && out[0] >= 2 && out[1] >= 2, "P15ct.4 DealZones: zones with no route share the extra holders" );
	Check( DealZones( nullptr, 3, 2, out ) == 0 && DealZones( routes1, 0, 2, out ) == 0 && DealZones( routes1, 3, 0, out ) == 0 && DealZones( routes1, 3, -2, out ) == 0 && DealZones( routes1, 3, 2, nullptr ) == 0, "P15ct.4 DealZones: no table, no zone, no holder, no output: nothing dealt" );
	out[0] = out[1] = out[2] = 9;
	DealZones( routes1, 3, 0, out );
	Check( out[0] == 0 && out[1] == 0 && out[2] == 0, "P15ct.4 DealZones: the output is cleared first" );
	Check( IsHostageRole( Role::HoldZone ) && !strcmp( RoleName( Role::HoldZone ), "hold-zone" ) && !strcmp( RoleName( Role::HuntRescue ), "hunt-rescue" ) && !strcmp( RoleName( Role::GuardHostages ), "guard-hostages" ), "P15ct.4: the zone holder is a hostage role named hold-zone (the others keep their names)" );
}

// P15cv.5 (H127): the Rebel hunter's goal
void TestRebelHunterGoal( void )
{
	// sfThreat wins over everything: the normal fight picks the Special Force target
	Check( RebelHunterGoal( { true, true, true, 2, true } ) == RebelGoal::None && RebelHunterGoal( { false, false, true, 0, false } ) == RebelGoal::None, "P15cv.5 goal: a Special Force player within 15 m (or who shot the bot) comes before a hostage: none" );
	Check( RebelHunterGoal( { true, false, false, 0, false } ) == RebelGoal::ShootHostage && RebelHunterGoal( { true, true, false, 3, true } ) == RebelGoal::ShootHostage, "P15cv.5 goal: a hostage in sight is shot, even with a leader in sight" );
	Check( RebelHunterGoal( { false, true, false, 2, true } ) == RebelGoal::ShootLeader, "P15cv.5 goal: no hostage in sight, a leader in sight: the leader" );
	Check( RebelHunterGoal( { false, false, false, 1, true } ) == RebelGoal::KnownGroup, "P15cv.5 goal: a known reachable group: walk to it" );
	Check( RebelHunterGoal( { false, false, false, 2, false } ) == RebelGoal::HuntSf, "P15cv.5 goal: a known group nobody can reach: hunt Special Force" );
	Check( RebelHunterGoal( { false, false, false, 0, true } ) == RebelGoal::HuntSf, "P15cv.5 goal: no known group left: hunt Special Force" );
	Check( !strcmp( RebelGoalName( RebelGoal::None ), "none" ) && !strcmp( RebelGoalName( RebelGoal::ShootHostage ), "shoot-hostage" ) && !strcmp( RebelGoalName( RebelGoal::ShootLeader ), "shoot-leader" )
		&& !strcmp( RebelGoalName( RebelGoal::KnownGroup ), "known-group" ) && !strcmp( RebelGoalName( RebelGoal::HuntSf ), "hunt-sf" ), "P15cv.5 goal: the names" );
	Check( fabsf( kSfThreatNearU - 15.0f * 39.37f ) < 0.01f && kSfThreatHitS == 2.0f && fabsf( kHostageHearU - 20.0f * 39.37f ) < 0.01f && fabsf( kHostageSeeU - 50.0f * 39.37f ) < 0.01f && fabsf( kGoneReachU - 3.0f * 39.37f ) < 0.01f && kGoneAfterS == 2.0f, "P15cv.5: the 15 m threat, 2 s hit, 20 m hearing, 50 m sight, 3 m / 2 s gone constants" );
}

void TestRebelShootsHostage( void )
{
	const float inside = 10.0f * 39.37f, outside = 30.0f * 39.37f;
	Check( RebelShootsHostage( true, inside, true, false ), "P15cv.5: a holder shoots a hostage in sight inside its area" );
	Check( !RebelShootsHostage( true, outside, true, false ), "P15cv.5: a holder never shoots a hostage beyond its leash (23 m of the zone)" );
	Check( RebelShootsHostage( true, kGuardRadius + kGuardLeash, true, false ) && !RebelShootsHostage( true, kGuardRadius + kGuardLeash + 1.0f, true, false ), "P15cv.5: the holder's limit is exactly 15 m + 8 m" );
	Check( !RebelShootsHostage( true, inside, true, true ) && !RebelShootsHostage( false, 0.0f, true, true ), "P15cv.5: a Special Force threat comes before the hostage (holder and hunter)" );
	Check( !RebelShootsHostage( true, inside, false, false ) && !RebelShootsHostage( false, 0.0f, false, false ), "P15cv.5: no hostage in sight: no shot" );
	Check( RebelShootsHostage( false, 1e9f, true, false ), "P15cv.5: a hunter shoots a hostage in sight wherever it is" );
	Check( !RebelShootsHostage( true, std::numeric_limits<float>::quiet_NaN(), true, false ), "P15cv.5: a NaN distance is not inside the holder's area" );
}

void TestKnownGroups( void )
{
	IntelView v[5] = {};
	const float M = 39.37f;
	auto set = [&]( int i, float x, float y, bool gone, bool valid )
	{
		v[i].pos[0] = x;
		v[i].pos[1] = y;
		v[i].pos[2] = 0.0f;
		v[i].gone = gone;
		v[i].valid = valid;
	};
	// the start places: two near each other (3 m), one far (60 m)
	set( 0, 0, 0, false, true );
	set( 1, 3.0f * M, 0, false, true );
	set( 2, 60.0f * M, 0, false, true );
	float c[4][3];
	int cnt[4];
	int n = KnownGroups( v, 3, c, cnt, 4 );
	Check( n == 2 && cnt[0] == 2 && cnt[1] == 1 && fabsf( c[0][0] - 1.5f * M ) < 0.01f, "P15cv.5 known groups: the start places grouped (3 m apart: one group of 2; 60 m away: another)" );
	set( 2, 60.0f * M, 0, true, true );
	n = KnownGroups( v, 3, c, cnt, 4 );
	Check( n == 1 && cnt[0] == 2, "P15cv.5 known groups: a gone place is ignored" );
	set( 1, 30.0f * M, 0, false, true );		// a sighting moves the hostage far from its start place
	n = KnownGroups( v, 3, c, cnt, 4 );
	Check( n == 2 && cnt[0] == 1 && cnt[1] == 1, "P15cv.5 known groups: a seen move regroups (the place the bot saw it at, not where it started)" );
	set( 3, 0, 0, false, false );
	n = KnownGroups( v, 4, c, cnt, 4 );
	Check( n == 2, "P15cv.5 known groups: an entry that is not valid is ignored" );
	set( 0, 0, 0, true, true );
	set( 1, 0, 0, true, true );
	Check( KnownGroups( v, 2, c, cnt, 4 ) == 0 && KnownGroups( nullptr, 2, c, cnt, 4 ) == 0 && KnownGroups( v, 0, c, cnt, 4 ) == 0 && KnownGroups( v, 2, c, cnt, 0 ) == 0, "P15cv.5 known groups: nothing known: 0 groups; no table, no entries, no room: 0" );
	IntelView many[6] = {};
	for( int i = 0; i < 6; i++ )
	{
		many[i].pos[0] = 100.0f * M * (float)i;
		many[i].valid = true;
	}
	Check( KnownGroups( many, 6, c, cnt, 4 ) == 4, "P15cv.5 known groups: at most maxGroups groups (the extra ones merge into the last)" );
}

void TestHostageLineAimPoint( void )
{
	const float muzzle[3] = { 0, 0, 64 };
	const float head[3] = { 1000, 0, 82 }, chest[3] = { 1000, 0, 64 }, lsh[3] = { 1000, 10, 72 }, rsh[3] = { 1000, -10, 72 };
	float pts[4][3];
	auto setPts = [&]( const float *a, const float *b, const float *c, const float *d )
	{
		for( int k = 0; k < 3; k++ )
		{
			pts[0][k] = a[k];
			pts[1][k] = b[k];
			pts[2][k] = c[k];
			pts[3][k] = d[k];
		}
	};
	setPts( head, chest, lsh, rsh );
	float feet[1][3] = { { 500, 0, 0 } };
	float hgt[1] = { 40.0f };		// a crouched hostage: its head is at z 40, under every aim line (the muzzle is at 64)
	int block = -2;
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet, hgt, 1, &block ) == 0 && block == -1, "P15ct.4 aim point: a hostage under the lines: the first point is clear" );
	hgt[0] = 72.0f;
	feet[0][1] = 5.0f;		// 5 u beside the axis, from its feet to its head: inside the 16 u body radius of every line at 500 u (the lines run 0 to 18 u over the muzzle height)
	feet[0][2] = 20.0f;
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet, hgt, 1, &block ) == -1 && block == 0, "P15ct.4 aim point: a hostage 5 u beside the axis (16 u radius covers the head, chest and both shoulder lines at 500 u): every point is held" );
	// the capsule: radius 16 u. 20 u beside the line (cone 0) is clear for every point
	feet[0][1] = 20.0f;
	feet[0][2] = 0.0f;
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet, hgt, 1 ) == 0, "P15ct.4 aim point: a hostage 20 u beside the line with a zero cone: the head point is clear" );
	// a low hostage: the head line passes over it, the chest line does not
	float feet2[1][3] = { { 500, 0, 0 } };
	float h2[1] = { 40.0f };		// its top is at z 40 (+ the 16 u radius = 56): under the chest line (z 64) and the head line (z 73 at 500 u)
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet2, h2, 1, &block ) == 0, "P15ct.4 aim point: a low hostage under every line: the first point (head) is chosen" );
	h2[0] = 52.0f;		// the top at z 52 + the 16 u radius: 68: the chest line (z 64) is held, the head line at 500 u is at z 73 (clear)
	setPts( chest, head, lsh, rsh );
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet2, h2, 1, &block ) == 1 && block == 0, "P15ct.4 aim point: the chest line is held by the hostage, the head line is clear: the head (index 1) is chosen and the hostage is reported for the first point" );
	// head and chest blocked, a shoulder clear: put a tall hostage on the axis but beside the shoulder lines is impossible at 500 u (shoulders are 10 u off): use a thin check with a hostage 30 u to the right
	setPts( head, chest, lsh, rsh );
	float feet3[1][3] = { { 500, -9.0f, 0 } };
	float h3[1] = { 120.0f };		// 9 u to the right of the axis: the head and chest lines are inside the 16 u radius; the left shoulder line at 500 u is 5 u to the left: 14 u from it: held; the right shoulder is 5 u to the right: held too
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet3, h3, 1, &block ) == -1 && block == 0, "P15ct.4 aim point: every point blocked: -1, and the blocking hostage index" );
	feet3[0][1] = -22.0f;		// 22 u to the right at 500 u: the head and chest lines (on the axis) are 22 u away: clear. (the past-the-target stretch is tested below)
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet3, h3, 1 ) == 0, "P15ct.4 aim point: a hostage 22 u to the side: the first point is clear" );
	float feet4[1][3] = { { 500, -17.0f, 0 } };
	// 17 u to the right: the axis lines are outside 16 u; the right shoulder line (5 u to the right at 500 u) is 12 u from it: held; the left shoulder is 22 u: clear
	setPts( rsh, head, chest, lsh );
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet4, h3, 1 ) == 1, "P15ct.4 aim point: the preferred right shoulder is held, the head line clear: the second point" );
	setPts( rsh, lsh, head, chest );
	const float rshHigh[3] = { 1000, -10, 72 };
	( void )rshHigh;
	Check( PickClearAimPoint( muzzle, pts, 4, 0.0f, feet4, h3, 1 ) == 1, "P15ct.4 aim point: the order given is the order tried (right shoulder held, left shoulder clear: index 1)" );
	// past the target: a hostage 80 u behind the target, on the axis, is in the line of a miss inside the cone; the same hostage 120 u to the side is not
	setPts( chest, head, lsh, rsh );
	float feet5[1][3] = { { 1080, 0, 0 } };
	float h5[1] = { 100.0f };
	const int behind = PickClearAimPoint( muzzle, pts, 1, 1.0f, feet5, h5, 1, &block );
	Check( behind == -1 && block == 0, "P15ct.4 aim point: a hostage 80 u past the target on the axis blocks the shot (a miss would hit it, inside the cone)" );
	feet5[0][1] = 60.0f;
	Check( PickClearAimPoint( muzzle, pts, 1, 1.0f, feet5, h5, 1 ) == 0, "P15ct.4 aim point: the hostage 80 u past the target but 60 u to the side is outside the 1 degree cone (16 u + 19 u at 1100 u): not held" );
	feet5[0][1] = 30.0f;
	Check( PickClearAimPoint( muzzle, pts, 1, 1.0f, feet5, h5, 1 ) == -1, "P15ct.4 aim point: 30 u to the side (16 + 19 = 35 u at that distance): inside the cone: held" );
	Check( PickClearAimPoint( muzzle, pts, 1, 0.0f, feet5, h5, 1 ) == 0, "P15ct.4 aim point: the same hostage with a zero cone (a perfect aim): not held" );
	// no hostage, null tables
	Check( PickClearAimPoint( muzzle, pts, 4, 1.0f, nullptr, nullptr, 0, &block ) == 0 && block == -1 && PickClearAimPoint( muzzle, pts, 0, 1.0f, feet5, h5, 1 ) == -1 && PickClearAimPoint( nullptr, pts, 4, 1.0f, feet5, h5, 1 ) == -1 && PickClearAimPoint( muzzle, nullptr, 4, 1.0f, feet5, h5, 1 ) == -1, "P15ct.4 aim point: no hostage: the first point; no point, no muzzle: -1" );
	// the margin
	Check( HostageAimMargin( 0.0f, 2.0f ) == 0.0f && HostageAimMargin( -5.0f, 2.0f ) == 0.0f && HostageAimMargin( 1000.0f, 0.0f ) == 0.0f && HostageAimMargin( 1000.0f, -1.0f ) == 0.0f, "P15ct.4 aim margin: no distance or no cone: 0" );
	Check( HostageAimMargin( 1000.0f, NAN ) == 0.0f && HostageAimMargin( NAN, 2.0f ) == 0.0f, "P15ct.4 aim margin: a NaN cone or distance counts as 0" );
	Check( HostageAimMargin( 2000.0f, 2.0f ) > HostageAimMargin( 1000.0f, 2.0f ) && HostageAimMargin( 1000.0f, 4.0f ) > HostageAimMargin( 1000.0f, 2.0f ), "P15ct.4 aim margin: grows with the distance and with the cone" );
	Check( fabsf( HostageAimMargin( 1000.0f, 2.0f ) - 1000.0f * tanf( 2.0f * 3.14159265f / 180.0f )) < 0.01f && HostageAimMargin( 100000.0f, 10.0f ) == kHostageAimMarginMax * 2.0f, "P15ct.4 aim margin: distance x tan( cone ), at most twice kHostageAimMarginMax" );
	Check( kHostageSidestepAfter == 0.3f && kHostageSidestepDist == 128.0f, "P15ct.4 R5: the side step comes after 0.3 s and goes up to 128 u" );
}

void TestLeaderWalk( void )
{
	Check( !LeaderShouldWalk( 0.0f ) && !LeaderShouldWalk( 236.1f ) && LeaderShouldWalk( 236.3f ) && LeaderShouldWalk( 1000.0f ), "leader walk: more than 6 m (236.22 u) of lag -> walk (236.1 run, 236.3 walk)" );
	Check( !LeaderShouldWalk( -5.0f ) && !LeaderShouldWalk( NAN ), "leader walk: a negative or NaN lag never walks" );
	Check( LeaderWalking( 236.3f, false ) && !LeaderWalking( 200.0f, false ), "leader walk: a runner starts walking above 6 m" );
	Check( LeaderWalking( 200.0f, true ) && !LeaderWalking( 236.22f - kLeadLagHysteresis - 1.0f, true ), "leader walk: a walker keeps walking until the lag is under 4.5 m" );
	Check( kLeadWaitLag > kLeadLag && kLeadLagHysteresis < kLeadLag, "leader walk: the constants are ordered (hysteresis < 6 m < 14 m)" );
}


// P15cm.7c (H50): the leader and a lagging follower
void TestLeaderLagAction( void )
{
	const float L = kLeadWaitLag;
	Check( LeaderLagAction( { 0.0f, false, true, 0, 0.0f } ) == LagAction::Continue && LeaderLagAction( { L, false, true, 0, 0.0f } ) == LagAction::Continue, "lead lag: followers within 14 m: continue" );
	Check( LeaderLagAction( { L + 1.0f, false, true, 0, 0.0f } ) == LagAction::Wait && LeaderLagAction( { L + 1.0f, false, true, 0, kLeadWaitMax - 0.1f } ) == LagAction::Wait, "lead lag: a follower beyond 14 m that has a route: wait in place first" );
	Check( LeaderLagAction( { L + 1.0f, false, true, 0, kLeadWaitMax } ) == LagAction::GoBack, "lead lag: still lagging after the wait: turn back" );
	Check( LeaderLagAction( { L + 1.0f, false, true, kMaxTurnBacks - 1, kLeadWaitMax } ) == LagAction::GoBack && LeaderLagAction( { L + 1.0f, false, true, kMaxTurnBacks, kLeadWaitMax } ) == LagAction::Continue,
		"lead lag: at most kMaxTurnBacks (2) turn-backs, then he goes on" );
	Check( LeaderLagAction( { kTurnBackMaxDist, false, true, 0, kLeadWaitMax } ) == LagAction::GoBack && LeaderLagAction( { kTurnBackMaxDist + 1.0f, false, true, 0, kLeadWaitMax } ) == LagAction::Continue,
		"lead lag: never back for a straggler farther than 30 m" );
	Check( LeaderLagAction( { L + 1.0f, false, false, 0, kLeadWaitMax } ) == LagAction::Continue, "lead lag: no hostage route back: he goes on instead of walking to a place he cannot reach" );
	Check( LeaderLagAction( { 300.0f, true, true, 0, 0.0f } ) == LagAction::GoBack, "lead lag: a stranded follower (no route to him for 5 s): back at once, waiting would not help" );
	Check( LeaderLagAction( { 300.0f, true, true, kMaxTurnBacks, 0.0f } ) == LagAction::Continue && LeaderLagAction( { 300.0f, true, false, 0, 0.0f } ) == LagAction::Continue && LeaderLagAction( { kTurnBackMaxDist + 5.0f, true, true, 0, 0.0f } ) == LagAction::Continue,
		"lead lag: a stranded follower obeys the same limits (trips, route, 30 m)" );
	Check( !strcmp( LagActionName( LagAction::Continue ), "continue" ) && !strcmp( LagActionName( LagAction::Wait ), "wait" ) && !strcmp( LagActionName( LagAction::GoBack ), "back" ), "lead lag: the action names" );
	Check( kMaxTurnBacks == 2 && kLeadWaitMax == 6.0f && kTurnBackMaxDist > kLeadWaitLag && kTurnBackMaxTime > kLeadWaitMax && kTurnBackReset > kTurnBackMaxTime, "lead lag: the constants (2 trips, 6 s wait, 30 m, 20 s trip, 30 s reset)" );
}

// ---- P15cm.7: the flank / distract plan (pure) ----
void TestFlankTail( void )
{
	namespace fl = tf_bot_flank;
	// a straight route of 30 m, a node every 5 m: the last 15 m are 3 links
	int nodes[7];
	float pts[7][3];
	for( int i = 0; i < 7; i++ )
	{
		nodes[i] = 10 + i;
		pts[i][0] = i * 5.0f * fl::kUnitsPerMeter;
		pts[i][1] = pts[i][2] = 0.0f;
	}
	fl::Link out[16];
	int n = fl::TailLinks( nodes, pts, 7, out, 16 );
	Check( n == 3 && out[0].from == 15 && out[0].to == 16 && out[2].from == 13 && out[2].to == 14, "flank tail: a 30 m route has the links of its last 15 m only" );
	// the link that crosses the 15 m mark is in: nodes every 7 m, the tail is 7 + 7 + 7 (the third crosses 14 -> 21 behind)
	for( int i = 0; i < 7; i++ )
		pts[i][0] = i * 7.0f * fl::kUnitsPerMeter;
	n = fl::TailLinks( nodes, pts, 7, out, 16 );
	Check( n == 3, "flank tail: the link across the 15 m mark is in (3 links of 7 m)" );
	// a route shorter than 15 m: all links
	n = fl::TailLinks( nodes, pts, 3, out, 16 );
	Check( n == 2, "flank tail: a route shorter than 15 m gives all its links" );
	Check( fl::TailLinks( nodes, pts, 1, out, 16 ) == 0 && fl::TailLinks( nodes, pts, 0, out, 16 ) == 0 && fl::TailLinks( nullptr, pts, 7, out, 16 ) == 0 && fl::TailLinks( nodes, pts, 7, out, 0 ) == 0, "flank tail: one node, none, null and cap 0 give no links" );
	n = fl::TailLinks( nodes, pts, 7, out, 2 );
	Check( n == 2, "flank tail: the cap limits the count" );
	const fl::Link a = { 3, 4 }, b = { 4, 3 }, c = { 3, 5 };
	Check( fl::SameLink( a, b ) && fl::SameLink( a, a ) && !fl::SameLink( a, c ), "flank tail: links are undirected" );
}

void TestFlankDistinct( void )
{
	namespace fl = tf_bot_flank;
	const fl::Link a[3] = { { 1, 2 }, { 2, 3 }, { 3, 4 } };
	const fl::Link shareLast[2] = { { 9, 8 }, { 4, 3 } };		// shares the last link (reversed)
	const fl::Link apart[2] = { { 9, 8 }, { 8, 4 } };
	Check( !fl::TailsDistinct( a, 3, shareLast, 2 ), "flank distinct: a shared last link (reversed) is not distinct" );
	Check( fl::TailsDistinct( a, 3, apart, 2 ), "flank distinct: tails that share only the end node are distinct (links only)" );
	Check( !fl::TailsDistinct( a, 0, apart, 2 ) && !fl::TailsDistinct( a, 3, apart, 0 ) && !fl::TailsDistinct( nullptr, 3, apart, 2 ), "flank distinct: an empty tail is false" );
	// shared links only before the tail: the tails (the last 15 m of each) hold different links
	const fl::Link t1[1] = { { 5, 6 } }, t2[1] = { { 7, 6 } };
	Check( fl::TailsDistinct( t1, 1, t2, 1 ), "flank distinct: links shared before the tail do not count (they are not in the tails)" );
}

// P15cq.10 (H68, D10.1): the keep rule of a candidate route (it replaces the P15cm.7 IsFlank: 2.5 x and distinct)
void TestIsFlank( void )
{
	namespace fl = tf_bot_flank;
	Check( !fl::KeepRoute( 1000.0f, 1500.0f, false ), "keep route: a route that is not distinct from a kept one is dropped" );
	Check( fl::KeepRoute( 1000.0f, 2500.0f, true ) && !fl::KeepRoute( 1000.0f, 2510.0f, true ), "keep route: 2.5 x the main length is the edge (2.51 x is not)" );
	Check( fl::KeepRoute( 1000.0f, 1000.0f, true ) && fl::KeepRoute( 1000.0f, 400.0f, true ), "keep route: a route as short as the main one (or shorter) is kept when distinct" );
	Check( fl::kMaxRoutes == 3 && fl::kMaxSharedShare == 0.25f && fl::kMaxDetour == 2.5f, "keep route: the constants (3 routes, 25 % shared, 2.5 x)" );
}

void TestRoutesDistinct( void )
{
	namespace fl = tf_bot_flank;
	// a tail of 4 links of 10 m (1 -> 5)
	const fl::Link a[4] = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 } };
	const float la[4] = { 10.0f, 10.0f, 10.0f, 10.0f };
	const fl::Link same[4] = { { 5, 4 }, { 4, 3 }, { 3, 2 }, { 2, 1 } };
	Check( !fl::RoutesDistinct( a, 4, la, same, 4, la ) && fl::SharedTailShare( a, 4, la, same, 4 ) == 1.0f, "routes distinct: identical tails (reversed): share 1, not distinct" );
	// shares one link of four (25 %): distinct (the edge); two of four (50 %): not
	const fl::Link s1[4] = { { 9, 8 }, { 8, 7 }, { 7, 6 }, { 4, 5 } };
	const fl::Link s2[4] = { { 9, 8 }, { 8, 7 }, { 3, 4 }, { 4, 5 } };
	Check( fl::SharedTailShare( a, 4, la, s1, 4 ) == 0.25f && fl::RoutesDistinct( a, 4, la, s1, 4, la ), "routes distinct: 25 % shared is distinct (the edge)" );
	Check( fl::SharedTailShare( a, 4, la, s2, 4 ) == 0.5f && !fl::RoutesDistinct( a, 4, la, s2, 4, la ), "routes distinct: 50 % shared is not" );
	// 30 %: lengths 10 / 10 / 10 / 10 in a, the shared link is 12 of 40 in a (30 %): not distinct
	const float lb[4] = { 10.0f, 10.0f, 10.0f, 10.0f }, la30[4] = { 12.0f, 14.0f, 14.0f, 0.0f + 0.01f };
	const fl::Link t30[1] = { { 1, 2 } };
	Check( fl::SharedTailShare( a, 4, la30, t30, 1 ) > 0.25f && !fl::RoutesDistinct( a, 4, la30, t30, 1, lb ), "routes distinct: 30 % of a's length shared: not distinct" );
	// the share is computed both ways: a short tail b entirely inside a long tail a is 100 % of b
	Check( fl::SharedTailShare( t30, 1, lb, a, 4 ) == 1.0f && !fl::RoutesDistinct( a, 4, la, t30, 1, lb ), "routes distinct: both directions count (b is all shared)" );
	// shared only before the tail: the tails hold different links: distinct (share 0)
	const fl::Link t1[1] = { { 5, 6 } }, t2[1] = { { 7, 6 } };
	const float l1[1] = { 10.0f };
	Check( fl::SharedTailShare( t1, 1, l1, t2, 1 ) == 0.0f && fl::RoutesDistinct( t1, 1, l1, t2, 1, l1 ), "routes distinct: links shared only before the tail do not count" );
	Check( !fl::RoutesDistinct( a, 0, la, s1, 4, la ) && !fl::RoutesDistinct( a, 4, la, s1, 0, la ) && !fl::RoutesDistinct( nullptr, 4, la, s1, 4, la ) && !fl::RoutesDistinct( a, 4, nullptr, s1, 4, la ), "routes distinct: an empty or missing tail is not distinct" );
	Check( fl::SharedTailShare( a, 0, la, s1, 4 ) == 1.0f && fl::SharedTailShare( a, 4, la, nullptr, 0 ) == 0.0f, "routes distinct: an empty a is share 1, no b is share 0" );
	// the lengths of a tail come from TailLinks
	int nodes[3] = { 1, 2, 3 };
	float pts[3][3] = { { 0, 0, 0 }, { 100, 0, 0 }, { 100, 50, 0 } };
	fl::Link out[4];
	float ln[4];
	const int n = fl::TailLinks( nodes, pts, 3, out, 4, ln );
	Check( n == 2 && ln[0] == 50.0f && ln[1] == 100.0f, "routes distinct: TailLinks gives each link's length (from the objective end)" );
}

void TestDecideSplit( void )
{
	namespace fl = tf_bot_flank;
	Check( fl::DecideSplit( 0, 3 ).kind == fl::PlanKind::None && fl::DecideSplit( 1, 3 ).kind == fl::PlanKind::None && fl::DecideSplit( 1, 1 ).kind == fl::PlanKind::None, "split: 0 or 1 bot: no plan" );
	fl::Split s = fl::DecideSplit( 5, 3 );
	Check( s.kind == fl::PlanKind::Routes && s.routes == 3 && s.wave1 == 0 && s.wave2 == 0, "split: 3 routes: a Routes plan with 3 routes" );
	s = fl::DecideSplit( 2, 2 );
	Check( s.kind == fl::PlanKind::Routes && s.routes == 2, "split: 2 bots, 2 routes: Routes" );
	s = fl::DecideSplit( 5, 9 );
	Check( s.routes == fl::kMaxRoutes, "split: more routes than kMaxRoutes is clamped" );
	s = fl::DecideSplit( 5, 1 );
	Check( s.kind == fl::PlanKind::Waves && s.wave1 == 3 && s.wave2 == 2 && s.routes == 0, "split: one route: two waves, ceil( n / 2 ) first (5: 3 + 2)" );
	s = fl::DecideSplit( 4, 0 );
	Check( s.kind == fl::PlanKind::Waves && s.wave1 == 2 && s.wave2 == 2, "split: 4 bots in two waves of 2" );
	s = fl::DecideSplit( 2, 1 );
	Check( s.wave1 == 1 && s.wave2 == 1, "split: 2 bots in two waves of 1" );
	Check( !strcmp( fl::PlanKindName( fl::PlanKind::None ), "none" ) && !strcmp( fl::PlanKindName( fl::PlanKind::Flank ), "flank" ) && !strcmp( fl::PlanKindName( fl::PlanKind::Waves ), "waves" ) && !strcmp( fl::PlanKindName( fl::PlanKind::Routes ), "routes" ), "split: the plan kind names" );
}

void TestDealRoutes( void )
{
	namespace fl = tf_bot_flank;
	int cnt[3];
	const float len[3] = { 1000.0f, 1500.0f, 2000.0f };
	fl::DealRoutes( 5, 3, len, cnt );
	Check( cnt[0] == 2 && cnt[1] == 2 && cnt[2] == 1, "deal: 5 bots on 3 routes: 2 / 2 / 1 (the extra bots to the shorter routes)" );
	const float longFirst[3] = { 2000.0f, 1000.0f, 1500.0f };
	fl::DealRoutes( 5, 3, longFirst, cnt );
	Check( cnt[0] == 1 && cnt[1] == 2 && cnt[2] == 2, "deal: the shorter routes get the extra bots whatever their index (2000 / 1000 / 1500: 1 / 2 / 2)" );
	fl::DealRoutes( 2, 3, len, cnt );
	Check( cnt[0] == 1 && cnt[1] == 1 && cnt[2] == 0, "deal: 2 bots on 3 routes: only 2 routes are used (the longest is dropped)" );
	fl::DealRoutes( 2, 3, longFirst, cnt );
	Check( cnt[0] == 0 && cnt[1] == 1 && cnt[2] == 1, "deal: 2 bots on 3 routes: the dropped one is the longest (index 0 here)" );
	fl::DealRoutes( 6, 2, len, cnt );
	Check( cnt[0] == 3 && cnt[1] == 3, "deal: 6 bots on 2 routes: 3 / 3" );
	fl::DealRoutes( 1, 2, len, cnt );
	Check( cnt[0] == 1 && cnt[1] == 0, "deal: 1 bot: route 1 (the shortest)" );
	fl::DealRoutes( 0, 3, len, cnt );
	Check( cnt[0] == 0 && cnt[1] == 0 && cnt[2] == 0, "deal: no bots: nothing dealt" );
	bool spread = true, sum = true;
	for( int bots = 1; bots <= 12; bots++ )
		for( int routes = 1; routes <= 3; routes++ )
		{
			fl::DealRoutes( bots, routes, len, cnt );
			int lo = 99, hi = 0, total = 0, used = 0;
			for( int r = 0; r < routes; r++ )
			{
				total += cnt[r];
				if( cnt[r] > 0 )
				{
					used++;
					lo = cnt[r] < lo ? cnt[r] : lo;
					hi = cnt[r] > hi ? cnt[r] : hi;
				}
			}
			spread = spread && hi - lo <= 1 && used == ( bots < routes ? bots : routes );
			sum = sum && total == bots;
		}
	Check( spread && sum, "deal: for 1 to 12 bots on 1 to 3 routes every used route has a bot, the counts differ by at most 1 and add up to the bots" );
	fl::DealRoutes( 3, 0, len, cnt );
	fl::DealRoutes( 3, 2, nullptr, cnt );
	Check( cnt[0] == 2 && cnt[1] == 1, "deal: no lengths: the routes in order (2 / 1)" );
}

void TestAssignToRoutes( void )
{
	namespace fl = tf_bot_flank;
	unsigned char out[6];
	// 3 bots, 3 routes, one each: every bot nearest a different start
	const float near3[3][3] = { { 10, 500, 500 }, { 500, 10, 500 }, { 500, 500, 10 } };
	const int one[3] = { 1, 1, 1 };
	fl::AssignToRoutes( near3, 3, 3, one, out );
	Check( out[0] == 0 && out[1] == 1 && out[2] == 2, "assign routes: bots nearer to a route's start go there" );
	// counts respected: 4 bots all nearest route 0, counts 2 / 1 / 1: two of them go elsewhere (the ones that lose least)
	const float crowd[4][3] = { { 10, 20, 900 }, { 12, 400, 30 }, { 14, 500, 600 }, { 16, 700, 800 } };
	const int c211[3] = { 2, 1, 1 };
	fl::AssignToRoutes( crowd, 4, 3, c211, out );
	int got[3] = {};
	for( int i = 0; i < 4; i++ )
		got[out[i]]++;
	Check( got[0] == 2 && got[1] == 1 && got[2] == 1, "assign routes: the counts of the deal are respected (2 / 1 / 1)" );
	Check( out[0] == 1 && out[1] == 2, "assign routes: the bots with the largest regret get their own route (bot 0 -> route 2, bot 1 -> route 3)" );
	// a tie goes to the lower index
	const float tie[2][3] = { { 100, 100, 100 }, { 100, 100, 100 } };
	const int c11[3] = { 1, 1, 0 };
	fl::AssignToRoutes( tie, 2, 3, c11, out );
	Check( out[0] == 0 && out[1] == 1, "assign routes: a tie goes to the lower bot and the lower route" );
	// one bot: route 1; negative distance = very far
	const float one1[1][3] = { { 50, 10, 10 } };
	const int c1[3] = { 1, 0, 0 };
	fl::AssignToRoutes( one1, 1, 3, c1, out );
	Check( out[0] == 0, "assign routes: one bot takes the one route that has a place" );
	const float neg[2][3] = { { -1, 50, 0 }, { 40, 30, 0 } };
	const int c20[3] = { 1, 1, 0 };
	fl::AssignToRoutes( neg, 2, 2, c20, out );
	Check( out[0] == 1 && out[1] == 0, "assign routes: an unknown (negative) distance counts as very far (bot 0 goes to route 2)" );
	fl::AssignToRoutes( near3, 0, 3, one, out );
	fl::AssignToRoutes( nullptr, 3, 3, one, out );
	Check( out[0] == 0 && out[1] == 1 && out[2] == 2, "assign routes: no distances: the places in order" );
}

void TestShouldPushRoutes( void )
{
	namespace fl = tf_bot_flank;
	using W = fl::PushWhy;
	const bool alive[3] = { true, true, true };
	const float none3[3] = { -1.0f, -1.0f, -1.0f };
	Check( fl::ShouldPushRoutes( none3, alive, 3, 5.0f ) == W::None, "push routes: nobody in place yet: none" );
	const float two[3] = { 8.0f, -1.0f, 2.0f };
	Check( fl::ShouldPushRoutes( two, alive, 3, 30.0f ) == W::None, "push routes: two of three in place, 8 s after the first: none" );
	const float t20[3] = { 20.0f, -1.0f, 2.0f };
	const float t199[3] = { 19.9f, -1.0f, 2.0f };
	Check( fl::ShouldPushRoutes( t20, alive, 3, 40.0f ) == W::Timeout && fl::ShouldPushRoutes( t199, alive, 3, 40.0f ) == W::None, "push routes: 20 s after the first group was in place is the timeout (19.9 s none)" );
	const float all[3] = { 0.0f, 3.0f, 1.0f };
	Check( fl::ShouldPushRoutes( all, alive, 3, 30.0f ) == W::AllInPlace, "push routes: every group in place: push" );
	const bool down[3] = { true, false, true };
	Check( fl::ShouldPushRoutes( none3, down, 3, 5.0f ) == W::GroupDown && fl::ShouldPushRoutes( all, down, 3, 5.0f ) == W::GroupDown, "push routes: a group that lost its last bot pushes at once (before all-in-place)" );
	Check( fl::ShouldPushRoutes( none3, alive, 3, 149.0f ) == W::None && fl::ShouldPushRoutes( none3, alive, 3, 150.0f ) == W::Timeout, "push routes: nobody in place: the hard cap of 150 s" );
	const float one[1] = { 0.0f };
	const bool alive1[1] = { true };
	Check( fl::ShouldPushRoutes( one, alive1, 1, 1.0f ) == W::AllInPlace, "push routes: one group in place is all in place" );
	Check( fl::ShouldPushRoutes( none3, alive, 0, 500.0f ) == W::None && fl::ShouldPushRoutes( nullptr, alive, 3, 500.0f ) == W::None && fl::ShouldPushRoutes( none3, nullptr, 3, 500.0f ) == W::None, "push routes: no routes or no data: none" );
	Check( !strcmp( fl::PushWhyName( W::AllInPlace ), "all-in-place" ) && !strcmp( fl::PushWhyName( W::GroupDown ), "group-down" ), "push routes: the reason names" );
}

void TestBotInPlace( void )
{
	namespace fl = tf_bot_flank;
	Check( fl::BotInPlace( 0.5f, 900.0f, 0.0f ) && fl::BotInPlace( 1.5f, 900.0f, 500.0f ), "in place: seen holding within 1.5 s is in place wherever the numbers say" );
	Check( !fl::BotInPlace( 1.6f, 900.0f, 0.0f ) && !fl::BotInPlace( 100.0f, -1.0f, 0.0f ), "in place: seen holding longer ago and far (or no distance) is not in place" );
	Check( fl::BotInPlace( 100.0f, 8.0f * 39.37f, 0.0f ) && !fl::BotInPlace( 100.0f, 8.0f * 39.37f + 1.0f, 0.0f ), "in place: within 8 m of the hold spot counts (a fight stopped the walk), 8 m + 1 u does not" );
	Check( fl::BotInPlace( 100.0f, 100.0f, -80.0f ) && !fl::BotInPlace( 100.0f, 100.0f, 81.0f ) && !fl::BotInPlace( 100.0f, 100.0f, -81.0f ), "in place: within 80 u of the hold height only (another floor is not in place)" );
	Check( fl::BotInPlace( -1.0f, 50.0f, 0.0f ) && !fl::BotInPlace( -1.0f, -1.0f, 0.0f ), "in place: never seen holding (negative time) uses the distance only" );
}

void TestAssignRoles( void )
{
	namespace fl = tf_bot_flank;
	// bots 0..3: toSecond - toMain = 50, -20, 10, -20: the two flankers are 1 and 3 (a tie goes to the lower index first)
	const float toSecond[4] = { 150.0f, 80.0f, 110.0f, 80.0f }, toMain[4] = { 100.0f, 100.0f, 100.0f, 100.0f };
	unsigned char fk[4];
	fl::AssignRoles( toSecond, toMain, 4, 2, fk );
	Check( !fk[0] && fk[1] && !fk[2] && fk[3], "assign roles: the ranked choice (the bots nearest the second route's start)" );
	fl::AssignRoles( toSecond, toMain, 4, 1, fk );
	Check( !fk[0] && fk[1] && !fk[2] && !fk[3], "assign roles: a tie goes to the lower index" );
	const float neg[3] = { -1.0f, 50.0f, 60.0f }, mn[3] = { 10.0f, 10.0f, 10.0f };
	fl::AssignRoles( neg, mn, 3, 1, fk );
	Check( !fk[0] && fk[1], "assign roles: an unknown (negative) distance counts as very far" );
	fl::AssignRoles( toSecond, toMain, 4, 9, fk );
	Check( fk[0] && fk[1] && fk[2] && fk[3], "assign roles: more flankers than bots marks everybody" );
}

void TestShouldPush( void )
{
	namespace fl = tf_bot_flank;
	using W = fl::PushWhy;
	Check( fl::ShouldPush( 5.0f, 5.0f, 2, 2, 5000.0f, false ) == W::None, "push: flankers far, hold 5 s: none" );
	Check( fl::ShouldPush( 19.9f, 40.0f, 2, 2, 5000.0f, false ) == W::None && fl::ShouldPush( 20.0f, 40.0f, 2, 2, 5000.0f, false ) == W::Timeout, "push: 20 s of holding is the timeout (19.9 s none)" );
	Check( fl::ShouldPush( -1.0f, 149.0f, 2, 2, 5000.0f, false ) == W::None && fl::ShouldPush( -1.0f, 150.0f, 2, 2, 5000.0f, false ) == W::Timeout, "push: nobody holds yet: the hard cap of the plan age ends it" );
	Check( fl::ShouldPush( 0.0f, 10.0f, 2, 2, 393.6f, false ) == W::Arrived && fl::ShouldPush( 0.0f, 10.0f, 2, 2, 393.8f, false ) == W::None, "push: a flanker within 10 m (393.7 u): arrived (393.6 yes, 393.8 no)" );
	Check( fl::ShouldPush( 0.0f, 10.0f, 2, 1, 5000.0f, false ) == W::FlankerDown, "push: a flanker down pushes at once" );
	Check( fl::ShouldPush( 0.0f, 10.0f, 2, 0, -1.0f, false ) == W::FlankerDown, "push: every flanker down pushes at once" );
	Check( fl::ShouldPush( 0.0f, 10.0f, 2, 2, 5000.0f, true ) == W::EnemyAtObjective, "push: a flanker fighting at the objective pushes" );
	Check( fl::ShouldPush( 30.0f, 200.0f, 2, 1, 100.0f, true ) == W::FlankerDown, "push: the order is flanker-down, enemy-at-objective, arrived, timeout" );
	Check( fl::ShouldPush( 30.0f, 200.0f, 2, 2, 100.0f, true ) == W::EnemyAtObjective && fl::ShouldPush( 30.0f, 200.0f, 2, 2, 100.0f, false ) == W::Arrived, "push: enemy-at-objective before arrived before timeout" );
	Check( fl::ShouldPush( 30.0f, 200.0f, 0, 0, -1.0f, false ) == W::None, "push: no flankers planned (waves): none" );
	Check( !strcmp( fl::PushWhyName( W::None ), "" ) && !strcmp( fl::PushWhyName( W::Arrived ), "arrived" ) && !strcmp( fl::PushWhyName( W::Timeout ), "timeout" ) && !strcmp( fl::PushWhyName( W::FlankerDown ), "flanker-down" ) && !strcmp( fl::PushWhyName( W::EnemyAtObjective ), "enemy-at-objective" ), "push: the reason names" );
}

void TestFlankFitsBomb( void )
{
	namespace fl = tf_bot_flank;
	// DefuseFeasible: bombLeft > travel + defuse + 1; the flank adds 5 s: bombLeft > travel + 5 + defuse + 1
	Check( fl::FlankFitsBomb( 40.0f, 20.0f, 10.0f ) && !fl::FlankFitsBomb( 36.0f, 20.0f, 10.0f ), "bomb flank: the margin of 5 s over DefuseFeasible (36 s no, 40 s yes)" );
	Check( fl::FlankFitsBomb( 36.01f, 20.0f, 10.0f ) && !fl::FlankFitsBomb( 36.0f, 20.0f, 10.0f ), "bomb flank: both sides of the edge" );
	Check( !fl::FlankFitsBomb( 8.0f, 5.0f, 10.0f ) && !fl::FlankFitsBomb( 0.0f, 0.0f, 10.0f ), "bomb flank: 8 s left is too short" );
}

// ---- P15ct.5: the Special Force escort of a hostage round (tf_bot_escort) ----
void TestEscortRoles( void )
{
	namespace es = tf_bot_escort;
	bool sums = true, none = true;
	for( int bots = 0; bots <= 10; bots++ )
		for( int groups = 0; groups <= 4; groups++ )
			for( int routes = 1; routes <= 3; routes++ )
			{
				const es::Split s = es::EscortRoles( bots, groups, routes );
				if( s.leaders + s.escorts + s.flankers != bots || s.leaders < 0 || s.escorts < 0 || s.flankers < 0 )
					sums = false;
				if( bots == 0 && ( s.leaders || s.escorts || s.flankers ))
					none = false;
			}
	Check( sums, "escort roles: the three numbers always sum to the bots" );
	Check( none, "escort roles: 0 bots -> 0 / 0 / 0" );
	es::Split s = es::EscortRoles( 1, 1, 1 );
	Check( s.leaders == 1 && s.escorts == 0 && s.flankers == 0, "escort roles: 1 bot leads alone" );
	s = es::EscortRoles( 5, 1, 3 );
	Check( s.leaders == 1 && s.escorts == 3 && s.flankers == 1, "escort roles: 5 bots and 1 group -> 1 / 3 / 1" );
	s = es::EscortRoles( 5, 3, 3 );
	Check( s.leaders == 3 && s.escorts == 2 && s.flankers == 0, "escort roles: 5 bots and 3 groups -> 3 / 2 / 0" );
	s = es::EscortRoles( 10, 1, 2 );
	Check( s.leaders == 1 && s.escorts == 6 && s.flankers == 3, "escort roles: 10 bots and 1 group -> 1 / 6 / 3" );
	s = es::EscortRoles( 2, 4, 1 );
	Check( s.leaders == 2 && s.escorts == 0 && s.flankers == 0, "escort roles: more groups than bots -> every bot a leader" );
	s = es::EscortRoles( 4, 0, 1 );
	Check( s.leaders == 1 && s.escorts + s.flankers == 3, "escort roles: groups 0 counts one group (the bots fight)" );
	s = es::EscortRoles( 2, 1, 1 );
	Check( s.leaders == 1 && s.escorts == 1 && s.flankers == 0, "escort roles: 2 bots -> 1 leader, 1 escort" );
	int per[4];
	const int hostages[3] = { 2, 1, 4 };
	Check( es::DealEscorts( hostages, 3, 3, per ) == 3 && per[0] == 1 && per[1] == 1 && per[2] == 1, "escort deal: every leader one escort first" );
	Check( es::DealEscorts( hostages, 3, 5, per ) == 5 && per[0] == 1 && per[1] == 1 && per[2] == 3, "escort deal: then the most hostages per escort (leader 3 with 4 hostages gets 2 more)" );
	Check( es::DealEscorts( hostages, 3, 2, per ) == 2 && per[0] == 1 && per[1] == 1 && per[2] == 0, "escort deal: fewer escorts than leaders: the first leaders" );
	Check( es::DealEscorts( nullptr, 3, 2, per ) == 0 && es::DealEscorts( hostages, 0, 2, per ) == 0 && es::DealEscorts( hostages, 3, 0, per ) == 0 && es::DealEscorts( hostages, 3, 2, nullptr ) == 0, "escort deal: a null table, 0 leaders, 0 escorts, no output: 0" );
}

void TestEscortAction( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	Check( es::EscortAction( 3.0f * m, false ) == es::EscortMove::Advance, "escort action: 3 m ahead -> advance" );
	Check( es::EscortAction( 9.0f * m, false ) == es::EscortMove::Advance, "escort action: 9 m ahead -> advance" );
	Check( es::EscortAction( 12.0f * m, false ) == es::EscortMove::Advance && es::EscortAction( 12.1f * m, false ) == es::EscortMove::Hold, "escort action: both sides of 12 m" );
	Check( es::EscortAction( -5.0f * m, false ) == es::EscortMove::Advance, "escort action: behind the leader -> advance" );
	Check( es::EscortAction( 6.0f * m, true ) == es::EscortMove::Hold && es::EscortAction( 4.0f * m, true ) == es::EscortMove::Advance, "escort action: the leader stopped: 6 m ahead holds, 4 m ahead advances" );
	Check( es::EscortAction( 5.9f * m, true ) == es::EscortMove::Advance && es::EscortAction( 0.0f, true ) == es::EscortMove::Advance, "escort action: a stopped leader and an escort under 6 m: advance" );
	Check( es::EscortAction( NAN, false ) == es::EscortMove::Advance, "escort action: a NaN distance advances" );
	Check( !strcmp( es::EscortMoveName( es::EscortMove::Advance ), "advance" ) && !strcmp( es::EscortMoveName( es::EscortMove::Hold ), "hold" ), "escort action: the names" );
}

void TestRescueFirst( void )
{
	namespace es = tf_bot_escort;
	using C = tf_hostage_control::Control;
	Check( es::NeedsRescue( C::Held ) && es::NeedsRescue( C::Lost ) && es::NeedsRescue( C::EscapingAlone ), "rescue first: Held, Lost, Escaping alone need rescue" );
	Check( !es::NeedsRescue( C::LedBySf ) && !es::NeedsRescue( C::Rescued ) && !es::NeedsRescue( C::Dead ), "rescue first: Led by Special Force, Rescued and Dead do not" );
	es::FetchCand c[4] = { { 500.0f, true, false, false, false }, { 900.0f, true, false, true, true }, { 100.0f, true, true, true, true }, { 50.0f, false, false, true, true } };
	Check( es::PickFetcher( c, 4 ) == 1, "fetcher: a same-group escort beats a nearer bot of another group; a bot with followers and a dead one are skipped" );
	c[1].alive = false;
	Check( es::PickFetcher( c, 4 ) == 0, "fetcher: with the escort dead, any bot without followers" );
	c[0].hasFollowers = true;
	Check( es::PickFetcher( c, 4 ) == -1, "fetcher: nobody free -> none" );
	es::FetchCand t[3] = { { 300.0f, true, false, true, true }, { 300.0f, true, false, true, true }, { 600.0f, true, false, true, true } };
	Check( es::PickFetcher( t, 3 ) == 0, "fetcher: a tie goes to the lower index" );
	t[0].routeLen = 700.0f;
	Check( es::PickFetcher( t, 3 ) == 1, "fetcher: the nearest by route among the preferred" );
	Check( es::PickFetcher( nullptr, 3 ) == -1 && es::PickFetcher( t, 0 ) == -1, "fetcher: an empty list gives none" );
	es::FetchCand o[2] = { { 900.0f, true, false, false, true }, { 100.0f, true, false, false, false } };
	Check( es::PickFetcher( o, 2 ) == 1, "fetcher: an escort of another group is no better than another bot: the nearest" );
}

// ===== P15cx.2 (H135 to H138, H149, H152 to H154, H158) =====
void TestRescueRoles( void )
{
	namespace es = tf_bot_escort;
	Check( es::RescuersWanted( 0 ) == 0 && es::RescuersWanted( -3 ) == 0 && es::RescuersWanted( 1 ) == 1 && es::RescuersWanted( 4 ) == 1 && es::RescuersWanted( 5 ) == 2 && es::RescuersWanted( 32 ) == 2, "rescue roles: 0 -> 0, 1 to 4 -> 1, 5 or more -> 2" );
	bool ok = true, nonRescuer = true, lone = true, noNeg = true;
	for( int players = 1; players <= 10; players++ )
		for( int lead = 0; lead <= 2; lead++ )
			for( int bots = 0; bots <= players; bots++ )
			{
				const es::RescueSplit r = es::RescueRoles( players, lead, bots );
				if( r.botRescuers < 0 || r.attackers < 0 || r.botRescuers > bots || r.botRescuers + r.attackers != bots )
					ok = false;
				if( r.botRescuers + ( lead > players ? players : lead ) >= players && players >= 2 && bots + lead >= players && lead == 0 )
					nonRescuer = false;
				if( players == 1 && bots == 1 && lead == 0 && ( r.botRescuers != 1 || r.attackers != 0 ))
					lone = false;
				if( lead > 0 && r.botRescuers > es::RescuersWanted( players ) - lead && es::RescuersWanted( players ) - lead >= 0 )
					noNeg = false;
			}
	Check( ok, "rescue roles: the counts are never negative, never above the bots, rescuers + attackers = bots" );
	Check( nonRescuer, "rescue roles: with 2 or more players at least one is never a rescuer" );
	Check( lone, "rescue roles: a lone bot is the rescuer" );
	Check( noNeg, "rescue roles: a human who leads lowers the bot rescuers" );
	es::RescueSplit r = es::RescueRoles( 4, 0, 4 );
	Check( r.botRescuers == 1 && r.attackers == 3, "rescue roles: 4 bots -> 1 rescuer, 3 attackers" );
	r = es::RescueRoles( 5, 0, 5 );
	Check( r.botRescuers == 2 && r.attackers == 3, "rescue roles: 5 bots -> 2 rescuers, 3 attackers" );
	r = es::RescueRoles( 5, 1, 4 );
	Check( r.botRescuers == 1 && r.attackers == 3, "rescue roles: 5 players, a human leads -> 1 bot rescuer, 3 attackers" );
	r = es::RescueRoles( 3, 1, 2 );
	Check( r.botRescuers == 0 && r.attackers == 2, "rescue roles: only a human leads -> every bot attacks" );
	r = es::RescueRoles( 2, 0, 1 );
	Check( r.botRescuers == 1 && r.attackers == 0, "rescue roles: 1 bot and 1 human who does not lead -> the bot rescues, the human is free" );
	r = es::RescueRoles( 6, 3, 5 );
	Check( r.botRescuers == 0 && r.attackers == 5, "rescue roles: more leading humans than wanted -> no bot rescuer, never negative" );
	r = es::RescueRoles( 0, 0, 0 );
	Check( r.botRescuers == 0 && r.attackers == 0, "rescue roles: nobody -> 0 / 0" );
}

void TestDealRescuers( void )
{
	namespace es = tf_bot_escort;
	int out[8];
	const int living[3] = { 2, 5, 3 };
	Check( es::DealRescuers( living, 3, 2, out ) == 2 && out[1] == 1 && out[2] == 1 && out[0] == 0, "deal rescuers: one per group, the largest group first" );
	Check( es::DealRescuers( living, 3, 5, out ) == 5 && out[1] == 3 && out[0] == 1 && out[2] == 1, "deal rescuers: one per group, then every extra to the largest group" );
	Check( es::DealRescuers( living, 3, 1, out ) == 1 && out[1] == 1 && out[0] == 0 && out[2] == 0, "deal rescuers: fewer rescuers than groups -> the largest group only" );
	const int tie[3] = { 4, 4, 4 };
	Check( es::DealRescuers( tie, 3, 1, out ) == 1 && out[0] == 1, "deal rescuers: a tie goes to the lower index" );
	const int gone[2] = { 0, 3 };
	Check( es::DealRescuers( gone, 2, 2, out ) == 2 && out[1] == 2 && out[0] == 0, "deal rescuers: a group with no living hostage gets none" );
	const int none[2] = { 0, 0 };
	Check( es::DealRescuers( none, 2, 1, out ) == 1 && out[0] == 1, "deal rescuers: no group has a living hostage -> the first takes the rescuer" );
	Check( es::DealRescuers( living, 3, 0, out ) == 0 && out[0] == 0 && out[1] == 0 && out[2] == 0, "deal rescuers: 0 rescuers -> 0" );
	Check( es::DealRescuers( nullptr, 3, 2, out ) == 0 && es::DealRescuers( living, 0, 2, out ) == 0 && es::DealRescuers( living, 3, 2, nullptr ) == 0, "deal rescuers: a null table, 0 groups, no output -> 0" );
}

void TestAttackerPhase( void )
{
	namespace es = tf_bot_escort;
	es::AttackIn in = { true, false, false, -1.0f, -1.0f };
	Check( es::AttackerPhase( in, es::AttackPhase::Sweep ) == es::AttackPhase::Sweep, "attacker: sweeps until its end" );
	in.reachedEnd = true;
	Check( es::AttackerPhase( in, es::AttackPhase::Sweep ) == es::AttackPhase::SweepBack, "attacker: the hostage end reached -> sweep back toward the zone" );
	in.routeEndIsZone = true;
	Check( es::AttackerPhase( in, es::AttackPhase::Sweep ) == es::AttackPhase::HoldZone, "attacker: the zone end reached while sweeping -> hold the zone" );
	Check( es::AttackerPhase( in, es::AttackPhase::SweepBack ) == es::AttackPhase::HoldZone, "attacker: the zone end reached on the way back -> hold the zone" );
	in.reachedEnd = false;
	Check( es::AttackerPhase( in, es::AttackPhase::SweepBack ) == es::AttackPhase::SweepBack, "attacker: sweep back until the zone end" );
	in.reachedEnd = true;
	in.rescuerToZoneU = 11.0f * es::kUnitsPerMeter;
	Check( es::AttackerPhase( in, es::AttackPhase::HoldZone ) == es::AttackPhase::HoldZone, "attacker: holds while the rescuer is farther than 10 m from the zone" );
	in.rescuerToZoneU = 10.0f * es::kUnitsPerMeter;
	Check( es::AttackerPhase( in, es::AttackPhase::HoldZone ) == es::AttackPhase::Hunt, "attacker: the rescuer within 10 m of the zone (edge) -> hunt" );
	in.rescuerToZoneU = -1.0f;
	Check( es::AttackerPhase( in, es::AttackPhase::HoldZone ) == es::AttackPhase::HoldZone, "attacker: no rescuer with followers -> keeps holding" );
	in.hostagesNeedRescue = false;
	bool all = true;
	for( int p = 0; p < 4; p++ )
		if( es::AttackerPhase( in, (es::AttackPhase)p ) != es::AttackPhase::Hunt )
			all = false;
	Check( all, "attacker: no hostage left to rescue -> hunt from every phase" );
	in.hostagesNeedRescue = true;
	Check( es::AttackerPhase( in, es::AttackPhase::Hunt ) == es::AttackPhase::Hunt, "attacker: hunt stays hunt" );
	Check( es::ChaseAllowed( 15.0f * es::kUnitsPerMeter, es::AttackPhase::Sweep ) && !es::ChaseAllowed( 15.0f * es::kUnitsPerMeter + 1.0f, es::AttackPhase::Sweep ), "attacker: a chase is allowed up to 15 m off the route (edge)" );
	Check( !es::ChaseAllowed( 50.0f * es::kUnitsPerMeter, es::AttackPhase::HoldZone ) && es::ChaseAllowed( 500.0f * es::kUnitsPerMeter, es::AttackPhase::Hunt ), "attacker: hunt chases without a limit, hold-zone keeps the limit" );
	Check( !es::SweepBackHolds( -1.0f ) && !es::SweepBackHolds( 30.0f * es::kUnitsPerMeter ) && es::SweepBackHolds( 30.0f * es::kUnitsPerMeter + 1.0f ), "attacker: the walk back waits only beyond 30 m ahead of the rescuer (edge), never when unknown" );
	Check( !strcmp( es::AttackPhaseName( es::AttackPhase::Sweep ), "sweep" ) && !strcmp( es::AttackPhaseName( es::AttackPhase::SweepBack ), "sweep-back" ) && !strcmp( es::AttackPhaseName( es::AttackPhase::HoldZone ), "hold-zone" )
		&& !strcmp( es::AttackPhaseName( es::AttackPhase::Hunt ), "hunt" ) && !strcmp( es::AttackPhaseName( (es::AttackPhase)9 ), "" ), "attacker: phase names" );
}

void TestRouteState( void )
{
	namespace es = tf_bot_escort;
	es::RouteFacts f = { true, true, 1e9f };
	Check( es::RouteStateFor( f ) == es::RouteState::Clear, "route board: swept, no Rebel -> clear" );
	f.sinceRebelNearS = 9.99f;
	Check( es::RouteStateFor( f ) == es::RouteState::Unsafe, "route board: a Rebel 9.99 s ago -> unsafe (edge)" );
	f.sinceRebelNearS = 10.0f;
	Check( es::RouteStateFor( f ) == es::RouteState::Clear, "route board: a Rebel 10 s ago -> clear again (edge)" );
	f.reachedZoneEnd = false;
	Check( es::RouteStateFor( f ) == es::RouteState::HalfClear, "route board: the middle only -> half-clear" );
	f.reachedMiddle = false;
	Check( es::RouteStateFor( f ) == es::RouteState::Unknown, "route board: nothing reached -> unknown" );
	f.sinceRebelNearS = 0.0f;
	Check( es::RouteStateFor( f ) == es::RouteState::Unsafe, "route board: unsafe wins over unknown" );
	es::RouteFacts all = { true, true, 1.0f };
	Check( es::RouteStateFor( all ) == es::RouteState::Unsafe, "route board: unsafe wins over clear" );
	Check( !strcmp( es::RouteStateName( es::RouteState::Unknown ), "unknown" ) && !strcmp( es::RouteStateName( es::RouteState::HalfClear ), "half-clear" ) && !strcmp( es::RouteStateName( es::RouteState::Clear ), "clear" )
		&& !strcmp( es::RouteStateName( es::RouteState::Unsafe ), "unsafe" ), "route board: state names" );
}

void TestPickRescueRoute( void )
{
	namespace es = tf_bot_escort;
	using S = es::RouteState;
	const S st1[3] = { S::Clear, S::Clear, S::HalfClear };
	const float len1[3] = { 3000.0f, 2000.0f, 1000.0f }, val1[3] = { 0.9f, 0.6f, 0.9f };
	const int att[3] = { 1, 3, 2 };
	es::RouteChoiceIn in = { 3, st1, len1, val1, att, 0.0f };
	Check( es::PickRescueRoute( in ) == 0, "rescue route: the best-valued clear route wins over a shorter one with a worse value" );
	const float val2[3] = { 0.62f, 0.60f, 0.9f };
	in.value = val2;
	Check( es::PickRescueRoute( in ) == 1, "rescue route: values within 0.05 -> the shorter clear route" );
	const S st2[3] = { S::Unsafe, S::HalfClear, S::HalfClear };
	in.state = st2;
	Check( es::PickRescueRoute( in ) == 2, "rescue route: no clear route -> the best half-clear one (the shorter on a tie of value)" );
	const S st3[3] = { S::Unsafe, S::Unknown, S::Unsafe };
	in.state = st3;
	in.waitedS = 19.9f;
	Check( es::PickRescueRoute( in ) == -1, "rescue route: nothing clear, waited 19.9 s -> wait in cover" );
	in.waitedS = 20.0f;
	Check( es::PickRescueRoute( in ) == 1, "rescue route: waited 20 s -> the route with the most living attackers" );
	const int att2[3] = { 2, 2, 0 };
	in.attackersAlive = att2;
	Check( es::PickRescueRoute( in ) == 1, "rescue route: a tie of attackers goes to the shorter route" );
	in.n = 0;
	Check( es::PickRescueRoute( in ) == -1, "rescue route: no route -> -1" );
	es::RouteChoiceIn bare = { 2, st1, nullptr, nullptr, nullptr, 0.0f };
	Check( es::PickRescueRoute( bare ) == 0, "rescue route: no values and no lengths -> the first clear route" );
	Check( es::RescuerSwitches( S::Unsafe, S::Clear, true ) && es::RescuerSwitches( S::Unsafe, S::HalfClear, true ) && !es::RescuerSwitches( S::Unsafe, S::Clear, false ) && !es::RescuerSwitches( S::Clear, S::Clear, true )
		&& !es::RescuerSwitches( S::Unsafe, S::Unsafe, true ) && !es::RescuerSwitches( S::Unsafe, S::Unknown, true ), "rescue route: switches only at a junction, from unsafe, to a clear or half-clear route" );
	Check( es::RescuerMayPassMiddle( S::Clear, 0.0f ) && !es::RescuerMayPassMiddle( S::HalfClear, 19.9f ) && es::RescuerMayPassMiddle( S::HalfClear, 20.0f ) && !es::RescuerMayPassMiddle( S::Unsafe, 0.0f ), "rescue route: the middle is passed on a clear route or after 20 s of waiting" );
	const float pts[3][3] = { { 0, 0, 0 }, { 100, 0, 0 }, { 100, 100, 0 } };
	const float on[3] = { 50, 10, 0 }, corner[3] = { 130, -40, 0 };
	Check( fabsf( es::DistToPolyline( pts, 3, on ) - 10.0f ) < 0.01f, "polyline distance: next to a segment" );
	Check( fabsf( es::DistToPolyline( pts, 3, corner ) - 50.0f ) < 0.01f, "polyline distance: beyond a corner (30, 40 -> 50)" );
	Check( es::DistToPolyline( nullptr, 0, on ) > 1e29f && es::DistToPolyline( pts, 0, on ) > 1e29f && fabsf( es::DistToPolyline( pts, 1, on ) - sqrtf( 50.0f * 50.0f + 100.0f ) ) < 0.01f, "polyline distance: n < 1 -> far, one point -> its distance" );
}

void TestLongHall( void )
{
	namespace es = tf_bot_escort;
	float straight[5][3], bent[5][3];
	for( int i = 0; i < 5; i++ )
	{
		straight[i][0] = (float)i * 100.0f; straight[i][1] = 0.0f; straight[i][2] = 0.0f;
		bent[i][0] = (float)i * 100.0f; bent[i][1] = 0.0f; bent[i][2] = 0.0f;
	}
	bent[2][1] = es::kHallStraightU - 1.0f;
	Check( es::StraightStretch( straight, 0, 4, es::kHallStraightU ), "long hall: a straight stretch" );
	Check( es::StraightStretch( bent, 0, 4, es::kHallStraightU ), "long hall: a bend 1 u inside the tolerance is still straight" );
	bent[2][1] = es::kHallStraightU + 1.0f;
	Check( !es::StraightStretch( bent, 0, 4, es::kHallStraightU ), "long hall: a bend 1 u beyond the tolerance is not" );
	Check( !es::StraightStretch( nullptr, 0, 1, 60.0f ) && !es::StraightStretch( straight, 3, 1, 60.0f ) && es::StraightStretch( straight, 2, 2, 60.0f ), "long hall: null, reversed and single-point stretches" );
	Check( !es::IsLongHall( 40.0f * es::kUnitsPerMeter - 0.01f ) && es::IsLongHall( 40.0f * es::kUnitsPerMeter ), "long hall: 40 m at least (edge)" );
	Check( es::LongRifleAttackers( 0 ) == 0 && es::LongRifleAttackers( 1 ) == 0 && es::LongRifleAttackers( 2 ) == 1 && es::LongRifleAttackers( 3 ) == 1 && es::LongRifleAttackers( 5 ) == 1 && es::LongRifleAttackers( 6 ) == 2 && es::LongRifleAttackers( 9 ) == 3, "long rifles: one in three, at least one with 2 or more attackers" );
	Check( es::LongRifleHallMove( true, 0.0f, false ) == es::HallMove::Hold && es::LongRifleHallMove( true, 7.9f, false ) == es::HallMove::Hold, "long rifle: holds the near end" );
	Check( es::LongRifleHallMove( true, 8.0f, false ) == es::HallMove::Leave, "long rifle: leaves after 8 s" );
	Check( es::LongRifleHallMove( true, 1.0f, true ) == es::HallMove::Leave, "long rifle: leaves when another attacker reached the far end" );
	Check( es::LongRifleHallMove( false, 0.0f, false ) == es::HallMove::Walk, "long rifle: walks when not at a near end" );
	Check( es::RoleWeaponsApply( false, true, false ) && !es::RoleWeaponsApply( true, true, false ) && !es::RoleWeaponsApply( false, false, false ) && !es::RoleWeaponsApply( false, true, true ), "role weapons: Default only, with a long hall, not the old mode (Ghost: false)" );
	Check( !strcmp( es::HallMoveName( es::HallMove::Walk ), "walk" ) && !strcmp( es::HallMoveName( es::HallMove::Hold ), "hold" ) && !strcmp( es::HallMoveName( es::HallMove::Leave ), "leave" ), "long rifle: move names" );
}

void TestRouteSide( void )
{
	namespace es = tf_bot_escort;
	const float g[3] = { 0, 0, 0 }, z[3] = { 4000, 0, 0 };
	const float left[3] = { 2000, 200, 0 }, mid[3] = { 2000, 150, 0 }, right[3] = { 2000, -300, 0 };
	Check( !strcmp( es::RouteSide( g, z, left, 1 ), "main" ), "route side: one route is the main way" );
	Check( !strcmp( es::RouteSide( g, z, left, 3 ), "left" ), "route side: a middle point left of the line (seen from the group toward the zone)" );
	Check( !strcmp( es::RouteSide( g, z, mid, 3 ), "middle" ), "route side: within 4 m of the line is the middle" );
	Check( !strcmp( es::RouteSide( g, z, right, 3 ), "right" ), "route side: right of the line" );
	Check( !strcmp( es::RouteSide( g, g, left, 3 ), "middle" ), "route side: group on the zone -> middle" );
}

void TestHostageDetour( void )
{
	namespace fl = tf_bot_flank;
	Check( fl::KeepRoute( 1000.0f, 2500.0f, true ) && !fl::KeepRoute( 1000.0f, 2500.1f, true ), "detour: the bomb retake keeps 2.5 x (the default argument)" );
	Check( fl::KeepRoute( 1000.0f, 2500.0f, true, fl::kMaxDetour ) && !fl::KeepRoute( 1000.0f, 2500.1f, true, fl::kMaxDetour ), "detour: the bomb retake, explicit 2.5" );
	Check( fl::KeepRoute( 1000.0f, 4000.0f, true, fl::kHostageMaxDetour ) && !fl::KeepRoute( 1000.0f, 4000.1f, true, fl::kHostageMaxDetour ), "detour: a hostage round keeps 4 x route 1 (edge)" );
	Check( !fl::KeepRoute( 1000.0f, 1500.0f, false, fl::kHostageMaxDetour ), "detour: not distinct -> dropped" );
	// the middle links: a route of 8 links of 100 u is 800 u: shorter than 2 x 15 m (1181 u) -> none; 20 links of 100 u = 2000 u -> the links between 590 and 1410
	int nodes[21];
	float pts[21][3];
	for( int i = 0; i < 21; i++ )
	{
		nodes[i] = i;
		pts[i][0] = (float)i * 100.0f; pts[i][1] = 0.0f; pts[i][2] = 0.0f;
	}
	fl::Link links[32];
	float ls[32];
	Check( fl::MiddleLinks( nodes, pts, 9, links, 32, ls ) == 0, "detour: a route shorter than 30 m has no middle" );
	const int n = fl::MiddleLinks( nodes, pts, 21, links, 32, ls );
	bool inside = n > 0;
	for( int i = 0; i < n; i++ )
		if( links[i].from < 6 || links[i].to > 14 )
			inside = false;
	Check( inside && n == 8 && links[0].from == 6 && links[n - 1].to == 14, "detour: the middle links skip the first and last 15 m (links 6-7 to 13-14)" );
	// two routes that share the first and last 15 m but not the middle are distinct by the middle rule and not by the tail rule
	int nodesB[21];
	for( int i = 0; i < 21; i++ )
		nodesB[i] = ( i >= 6 && i <= 14 ) ? 100 + i : i;
	fl::Link lb[32], ta[32], tb[32];
	float lbl[32], tal[32], tbl[32];
	const int nb = fl::MiddleLinks( nodesB, pts, 21, lb, 32, lbl );
	Check( fl::RoutesDistinctMiddle( links, n, ls, lb, nb, lbl ), "detour: routes sharing only the way out and in are distinct by the middle" );
	const int na2 = fl::TailLinks( nodes, pts, 21, ta, 32, tal ), nb2 = fl::TailLinks( nodesB, pts, 21, tb, 32, tbl );
	Check( !fl::RoutesDistinct( ta, na2, tal, tb, nb2, tbl ), "detour: the same two routes are not distinct by the tail rule (the last 15 m shared)" );
	Check( !fl::RoutesDistinctMiddle( links, n, ls, links, n, ls ) && !fl::RoutesDistinctMiddle( links, 0, ls, lb, nb, lbl ), "detour: the same middle, or an empty one, is not distinct" );
	// a shared middle of more than 25 % is refused
	int nodesC[21];
	for( int i = 0; i < 21; i++ )
		nodesC[i] = ( i >= 6 && i <= 8 ) ? 200 + i : i;		// 2 of 8 links differ: 75 % shared
	fl::Link lc[32];
	float lcl[32];
	const int nc = fl::MiddleLinks( nodesC, pts, 21, lc, 32, lcl );
	Check( !fl::RoutesDistinctMiddle( links, n, ls, lc, nc, lcl ), "detour: a shared middle over 25 % is refused" );
}

void TestRouteLearn( void )
{
	namespace rl = tf_bot_route_learn;
	rl::Record r;
	Check( fabsf( rl::Value( r ) - 0.5f ) < 1e-4f, "route learn: no data -> value 0.5" );
	r.rescued = 4;
	Check( fabsf( rl::Value( r ) - 5.0f / 6.0f ) < 1e-4f, "route learn: 4 rescued, 0 lost -> 5/6" );
	rl::Record b;
	b.lost = 4;
	Check( fabsf( rl::Value( b ) - 1.0f / 6.0f ) < 1e-4f, "route learn: 0 rescued, 4 lost -> 1/6" );
	rl::Record d;
	d.used = 2;
	d.sfDeaths = 2;
	Check( fabsf( rl::Value( d ) - ( 0.5f - 0.05f * 2.0f / 2.0f )) < 1e-4f, "route learn: a death costs 0.05 per round used" );
	d.sfDeaths = 100;
	Check( fabsf( rl::Value( d ) - ( 0.5f - 0.3f )) < 1e-4f, "route learn: the death penalty is capped at 0.3" );
	rl::Record fresh, old;
	old.used = 10;
	Check( rl::Score( fresh, 10.0f ) > rl::Score( old, 10.0f ), "route learn: an unused route gets the largest exploration bonus" );
	Check( fabsf( rl::Score( fresh, 0.0f ) - rl::Value( fresh )) < 1e-4f, "route learn: no rounds yet -> no bonus" );
	const float sc[4] = { 0.5f, 0.9f, 0.8f, 0.2f }, len[4] = { 10, 20, 30, 40 };
	int idx[3];
	Check( rl::PickActive( sc, len, 4, 3, idx ) == 2 && idx[0] == 1 && idx[1] == 2, "route learn: the best plus those within 0.15 of it" );
	const float sc2[3] = { 0.50f, 0.50f, 0.50f }, len2[3] = { 30, 10, 20 };
	Check( rl::PickActive( sc2, len2, 3, 3, idx ) == 3 && idx[0] == 1 && idx[1] == 2 && idx[2] == 0, "route learn: ties go to the shorter route" );
	const float sc3[5] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f }, len3[5] = { 1, 2, 3, 4, 5 };
	int idx5[5];
	Check( rl::PickActive( sc3, len3, 5, 3, idx5 ) == 3, "route learn: at most 3 are used" );
	Check( rl::PickActive( sc3, len3, 1, 3, idx5 ) == 1 && idx5[0] == 0, "route learn: always at least 1 when a route exists" );
	Check( rl::PickActive( sc3, len3, 0, 3, idx5 ) == 0 && rl::PickActive( sc3, len3, 5, 0, idx5 ) == 1, "route learn: no route -> 0; maxUse 0 still gives 1" );
	const int a[4] = { 1, 2, 3, 4 }, same[4] = { 1, 2, 3, 4 }, none[1] = { 9 }, seven[10] = { 1, 2, 3, 4, 5, 6, 7, 99, 98, 97 };
	Check( rl::CellOverlap( a, 4, same, 4 ) == 1.0f && rl::CellOverlap( a, 4, none, 1 ) == 0.0f && rl::CellOverlap( nullptr, 0, a, 4 ) == 0.0f, "route learn: cell overlap 1, 0 and empty" );
	const int ten[10] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
	Check( fabsf( rl::CellOverlap( ten, 10, seven, 10 ) - 0.7f ) < 1e-4f && rl::CellOverlap( ten, 10, seven, 10 ) >= rl::kMatchOverlap - 1e-4f, "route learn: 7 of 10 cells -> 0.7, the match edge" );
	rl::Record fade;
	fade.used = 10; fade.rescued = 8; fade.lost = 4;
	rl::Fade( fade, 3600.0f );
	Check( fabsf( fade.used - 5.0f ) < 1e-3f && fabsf( fade.rescued - 4.0f ) < 1e-3f && fabsf( fade.lost - 2.0f ) < 1e-3f, "route learn: one hour of play halves the counts" );
	rl::Record big;
	big.used = 40; big.rescued = 20; big.led = 40;
	rl::Fade( big, 0.0f );
	Check( fabsf( big.used - 20.0f ) < 1e-3f && fabsf( big.rescued - 10.0f ) < 1e-3f && fabsf( big.led - 20.0f ) < 1e-3f, "route learn: the weight is capped at 20 rounds, the others scale with it" );
	Check( rl::CellKey( 0, 0, 0 ) == rl::CellKey( 100, 100, 100 ) && rl::CellKey( 0, 0, 0 ) != rl::CellKey( 130, 0, 0 ) && rl::CellKey( -1, 0, 0 ) != rl::CellKey( 0, 0, 0 ), "route learn: the 128 u cell key" );
	// the file
	rl::Store st;
	const int cells[3] = { 11, 12, 13 };
	const int ia = st.Add( 5, 1, cells, 3 );
	st.At( ia ).rec.used = 3;
	st.At( ia ).rec.rescued = 2;
	Check( st.Find( 5, 1, cells, 3 ) == ia && st.Find( 6, 1, cells, 3 ) < 0 && st.Find( 5, 2, cells, 3 ) < 0, "route learn store: found by group cell, zone and cells" );
	const int cells2[3] = { 11, 99, 98 };
	Check( st.Find( 5, 1, cells2, 3 ) < 0, "route learn store: 1 of 3 cells is not a match" );
	rl::Key key;
	memset( &key, 0, sizeof( key ));
	strcpy( key.mapName, "cs_test" );
	key.bspSize = 1234;
	key.bspHash = 0xABCDEFull;
	key.navSource = 1;
	key.navHash = 0x1122334455ull;
	std::vector<uint8_t> bytes;
	st.Serialize( key, bytes );
	rl::Store back;
	rl::Why why = rl::Why::None;
	Check( back.Parse( bytes.data(), bytes.size(), key, &why ) == rl::Check::Valid && back.Count() == 1 && back.At( 0 ).rec.rescued == 2.0f && back.At( 0 ).nCells == 3, "route learn file: a round trip" );
	std::vector<uint8_t> bad = bytes;
	bad[bad.size() / 2] ^= 0x55;
	rl::Store t1;
	Check( t1.Parse( bad.data(), bad.size(), key, &why ) == rl::Check::Corrupt && why == rl::Why::Checksum && t1.Count() == 0, "route learn file: a flipped byte -> corrupt (checksum), the store untouched" );
	bad = bytes;
	bad[0] ^= 0xFF;
	Check( t1.Parse( bad.data(), bad.size(), key, &why ) == rl::Check::Corrupt && why == rl::Why::Magic, "route learn file: a bad header -> corrupt (magic)" );
	Check( t1.Parse( bytes.data(), 10, key, &why ) == rl::Check::Corrupt && why == rl::Why::Truncated, "route learn file: truncated" );
	std::vector<uint8_t> shortened( bytes.begin(), bytes.end() - 9 );
	Check( t1.Parse( shortened.data(), shortened.size(), key, &why ) == rl::Check::Corrupt && why == rl::Why::Counts, "route learn file: a wrong size -> corrupt (counts)" );
	rl::Key other = key;
	other.bspHash ^= 1;
	Check( t1.Parse( bytes.data(), bytes.size(), other, &why ) == rl::Check::Stale && why == rl::Why::BspHash, "route learn file: another build of the map -> stale" );
	other = key;
	other.navSource = 2;
	Check( t1.Parse( bytes.data(), bytes.size(), other, &why ) == rl::Check::Stale && why == rl::Why::NavSource, "route learn file: another navigation source -> stale" );
	other = key;
	other.navHash ^= 1;
	Check( t1.Parse( bytes.data(), bytes.size(), other, &why ) == rl::Check::Stale && why == rl::Why::NavHash, "route learn file: other navigation data -> stale" );
	other = key;
	strcpy( other.mapName, "cs_other" );
	Check( t1.Parse( bytes.data(), bytes.size(), other, &why ) == rl::Check::Stale && why == rl::Why::MapName, "route learn file: another map name -> stale" );
	other = key;
	other.bspSize = 1;
	Check( t1.Parse( bytes.data(), bytes.size(), other, &why ) == rl::Check::Stale && why == rl::Why::BspSize, "route learn file: another BSP size -> stale" );
	std::vector<uint8_t> huge( rl::Store::kMaxFileBytes + 1, 0 );
	Check( t1.Parse( huge.data(), huge.size(), key, &why ) == rl::Check::Corrupt && why == rl::Why::TooBig, "route learn file: over 256 KiB -> corrupt (too big)" );
	std::vector<uint8_t> ver = bytes;
	ver[4] = 9;
	Check( t1.Parse( ver.data(), ver.size(), key, &why ) == rl::Check::Stale && why == rl::Why::FileVersion, "route learn file: another version -> stale" );
	rl::Store many;
	for( int i = 0; i < rl::kMaxEntries + 5; i++ )
	{
		const int c1[1] = { i };
		many.Add( i, 0, c1, 1 );
	}
	Check( many.Count() == rl::kMaxEntries, "route learn store: at most 256 entries" );
	Check( !strcmp( rl::WhyName( rl::Why::Checksum ), "checksum" ) && !strcmp( rl::WhyName( rl::Why::None ), "none" ) && !strcmp( rl::WhyName( (rl::Why)99 ), "?" ), "route learn file: reason names" );
}

void TestAmbushSpotScore( void )
{
	namespace ra = tf_bot_route_ambush;
	const float M = 39.37f, BIG = 1e30f;
	auto cand = [&]( float dist, float sight, float host, bool zone, bool cover, float mate ) { ra::SpotCand c = { dist * M, sight * M, host * M, zone, cover, mate >= 1e29f ? BIG : mate * M }; return c; };
	Check( ra::SpotScore( cand( 3.0f, 10, 20, false, false, 1e30f )) >= 0.0f && ra::SpotScore( cand( 2.99f, 10, 20, false, false, 1e30f )) < 0.0f, "P15cx.3 spot: 3 m from the route is the near edge (2.99 m refused)" );
	Check( ra::SpotScore( cand( 12.0f, 10, 20, false, false, 1e30f )) >= 0.0f && ra::SpotScore( cand( 12.01f, 10, 20, false, false, 1e30f )) < 0.0f, "P15cx.3 spot: 12 m from the route is the far edge (12.01 m refused)" );
	Check( ra::SpotScore( cand( 6, 39.99f, 20, false, false, 1e30f )) >= 0.0f && ra::SpotScore( cand( 6, 40.0f, 20, false, false, 1e30f )) < 0.0f, "P15cx.3 spot: a sight of 39.99 m is kept, 40 m is refused (H155)" );
	Check( ra::SpotScore( cand( 6, 10, 15.0f, false, false, 1e30f )) >= 0.0f && ra::SpotScore( cand( 6, 10, 14.99f, false, false, 1e30f )) < 0.0f, "P15cx.3 spot: 15 m from every hostage start is the keep-away edge (14.99 m refused)" );
	Check( ra::SpotScore( cand( 6, 10, 20, true, false, 1e30f )) < 0.0f, "P15cx.3 spot: a spot inside a zone is refused" );
	Check( ra::SpotScore( cand( 6, 10, 20, false, false, 8.0f )) >= 0.0f && ra::SpotScore( cand( 6, 10, 20, false, false, 7.99f )) < 0.0f, "P15cx.3 spot: a mate within 8 m refuses it (8 m kept)" );
	const float nan = std::numeric_limits<float>::quiet_NaN();
	ra::SpotCand bad = cand( 6, 10, 20, false, false, 1e30f );
	bad.distToRouteU = nan;
	ra::SpotCand bad2 = cand( 6, 10, 20, false, false, 1e30f );
	bad2.sightDownRouteU = nan;
	ra::SpotCand bad3 = cand( 6, 10, 20, false, false, 1e30f );
	bad3.toHostageStartU = nan;
	Check( ra::SpotScore( bad ) < 0.0f && ra::SpotScore( bad2 ) < 0.0f && ra::SpotScore( bad3 ) < 0.0f, "P15cx.3 spot: a NaN input is refused" );
	// every short-sight spot outscores every 15-40 m spot, over a grid of the other inputs
	float minShort = 1e9f, maxLong = -1e9f;
	for( int dist = 3; dist <= 12; dist += 1 )
		for( int cover = 0; cover < 2; cover++ )
			for( int sight = 0; sight < 40; sight += 1 )
			{
				const float s = ra::SpotScore( cand( (float)dist, (float)sight + ( sight == 15 ? 0.0f : 0.5f ), 20, false, cover != 0, 1e30f ));
				if( s < 0.0f )
					continue;
				if( sight <= 14 || sight == 15 )
					minShort = fminf( minShort, s );
				else
					maxLong = fmaxf( maxLong, s );
			}
	Check( minShort > maxLong, "P15cx.3 spot: every spot that sees at most 15 m outscores every spot that sees 15-40 m (H155)" );
	Check( ra::SpotScore( cand( 6, 10, 20, false, true, 1e30f )) > ra::SpotScore( cand( 6, 10, 20, false, false, 1e30f )), "P15cx.3 spot: a cover node scores more" );
	Check( ra::SpotScore( cand( 6, 5, 20, false, false, 1e30f )) > ra::SpotScore( cand( 6, 14, 20, false, false, 1e30f )), "P15cx.3 spot: a shorter sight scores more inside the short class" );
	Check( ra::SpotPreferred( cand( 6, 15.0f, 20, false, false, 1e30f )) && !ra::SpotPreferred( cand( 6, 15.01f, 20, false, false, 1e30f )) && !ra::SpotPreferred( cand( 6, 10, 14, false, false, 1e30f )), "P15cx.3 spot: preferred = usable and a sight of at most 15 m" );
}

void TestDealAmbushers( void )
{
	namespace ra = tf_bot_route_ambush;
	int per[8];
	{
		const float w[3] = { 0.1f, 5.0f, 0.1f };
		const bool has[3] = { true, true, true };
		Check( ra::DealAmbushers( w, has, 3, 1, per ) == 1 && per[1] == 1 && per[0] == 0 && per[2] == 0, "P15cx.3 deal: one bot goes to the route Special Force used most" );
		Check( ra::DealAmbushers( w, has, 3, 3, per ) == 3 && per[0] == 1 && per[1] == 1 && per[2] == 1, "P15cx.3 deal: every route one first when there are bots for all (H158)" );
		Check( ra::DealAmbushers( w, has, 3, 2, per ) == 2 && per[1] == 1 && per[0] == 1 && per[2] == 0, "P15cx.3 deal: two bots: the used route first, then the lower index of the tie" );
		Check( ra::DealAmbushers( w, has, 3, 6, per ) == 6 && per[1] >= per[0] && per[1] >= per[2] && per[0] >= 1 && per[2] >= 1, "P15cx.3 deal: the extra bots go to the used route (more ambushers on it)" );
	}
	{
		const float w[4] = { 0, 0, 0, 0 };
		const bool has[4] = { true, true, true, true };
		Check( ra::DealAmbushers( w, has, 4, 8, per ) == 8 && per[0] == 2 && per[1] == 2 && per[2] == 2 && per[3] == 2, "P15cx.3 deal: no record (weights 0 count 0.1 each): an even spread" );
		Check( ra::DealAmbushers( w, has, 4, 5, per ) == 5 && per[0] == 2 && per[1] == 1 && per[2] == 1 && per[3] == 1, "P15cx.3 deal: 5 bots on 4 equal routes: 2,1,1,1 (lower index first)" );
	}
	{
		const float w[3] = { 3.0f, 3.0f, 3.0f };
		const bool has[3] = { true, false, true };
		Check( ra::DealAmbushers( w, has, 3, 4, per ) == 4 && per[1] == 0 && per[0] == 2 && per[2] == 2, "P15cx.3 deal: a route with no spot passes its bots on" );
		const bool none[3] = { false, false, false };
		Check( ra::DealAmbushers( w, none, 3, 4, per ) == 0 && per[0] == 0, "P15cx.3 deal: no route with a spot: nobody dealt (the bots hunt)" );
		Check( ra::DealAmbushers( w, has, 3, 0, per ) == 0 && ra::DealAmbushers( w, has, 0, 3, per ) == 0 && ra::DealAmbushers( nullptr, has, 3, 3, per ) == 0, "P15cx.3 deal: no bots, no routes, no weights: 0" );
	}
	{
		const float w[2] = { 10.0f, 1.0f };
		const bool has[2] = { true, true };
		Check( ra::DealAmbushers( w, has, 2, 11, per ) == 11 && per[0] > per[1] && per[1] >= 1 && per[0] + per[1] == 11, "P15cx.3 deal: 11 bots on weights 10 : 1 favour the used route" );
		Check( ra::DealAmbushers( w, has, 2, 1, per ) == 1 && per[0] == 1, "P15cx.3 deal: fewer bots than routes: the most used route is watched first" );
	}
}

void TestAmbushFireGate( void )
{
	namespace ra = tf_bot_route_ambush;
	using tf_bot::WeaponKind;
	const float M = 39.37f;
	Check( !ra::AmbushHoldsFire( WeaponKind::Shotgun, 15.0f * M, false, false, false ) && ra::AmbushHoldsFire( WeaponKind::Shotgun, 15.01f * M, false, false, false ), "P15cx.3 fire gate: a shotgun fires inside 15 m (the edge), holds beyond" );
	Check( !ra::AmbushHoldsFire( WeaponKind::Smg, 30.0f * M, false, false, false ) && ra::AmbushHoldsFire( WeaponKind::Smg, 30.01f * M, false, false, false ), "P15cx.3 fire gate: an SMG fires inside 30 m (the edge), holds beyond" );
	Check( !ra::AmbushHoldsFire( WeaponKind::Pistol, 20.0f * M, false, false, false ) && ra::AmbushHoldsFire( WeaponKind::Pistol, 20.01f * M, false, false, false ), "P15cx.3 fire gate: a pistol fires inside 20 m (the edge), holds beyond" );
	Check( !ra::AmbushHoldsFire( WeaponKind::Smg, 100.0f * M, true, false, false ) && !ra::AmbushHoldsFire( WeaponKind::Shotgun, 100.0f * M, true, false, false ), "P15cx.3 fire gate: self-defence fires at any range" );
	Check( !ra::AmbushHoldsFire( WeaponKind::Smg, 100.0f * M, false, true, false ), "P15cx.3 fire gate: a fight that has started is fought on" );
	Check( !ra::AmbushHoldsFire( WeaponKind::Smg, 100.0f * M, false, false, true ), "P15cx.3 fire gate: a hostage target is never gated (H127)" );
	Check( !ra::AmbushHoldsFire( WeaponKind::Rifle, 100.0f * M, false, false, false ) && !ra::AmbushHoldsFire( WeaponKind::Sniper, 100.0f * M, false, false, false ) && !ra::AmbushHoldsFire( WeaponKind::Other, 100.0f * M, false, false, false ), "P15cx.3 fire gate: every other kind is never gated" );
	Check( !ra::AmbushHoldsFire( WeaponKind::Smg, std::numeric_limits<float>::quiet_NaN(), false, false, false ), "P15cx.3 fire gate: a NaN distance does not hold" );
	Check( fabsf( ra::UsefulRangeU( WeaponKind::Shotgun ) - 15.0f * M ) < 0.01f && fabsf( ra::UsefulRangeU( WeaponKind::Smg ) - 30.0f * M ) < 0.01f && fabsf( ra::UsefulRangeU( WeaponKind::Pistol ) - 20.0f * M ) < 0.01f && ra::UsefulRangeU( WeaponKind::Rifle ) > 1e29f, "P15cx.3 fire gate: the useful ranges" );
	Check( !strcmp( tf_bot::HoldWhyName( tf_bot::HoldWhy::Ambush ), "ambush" ), "P15cx.3 fire gate: the hold reason is named ambush" );
}

void TestZoneAlarm( void )
{
	namespace ra = tf_bot_route_ambush;
	const float M = 39.37f;
	Check( ra::AlarmRaised( true, true, 30.0f * M, 15.0f ), "P15cx.3 alarm: own sight, a leader, 30 m, 15 s: raised (every edge)" );
	Check( !ra::AlarmRaised( false, true, 10.0f * M, 99.0f ), "P15cx.3 alarm: not seen by the bot's own sight (through a wall): no alarm" );
	Check( !ra::AlarmRaised( true, false, 10.0f * M, 99.0f ), "P15cx.3 alarm: a Special Force player without a hostage: no alarm" );
	Check( !ra::AlarmRaised( true, true, 30.01f * M, 99.0f ), "P15cx.3 alarm: 30.01 m from the zone: no alarm" );
	Check( !ra::AlarmRaised( true, true, 10.0f * M, 14.99f ), "P15cx.3 alarm: 14.99 s after the last alarm of the zone: none" );
	Check( !ra::AlarmRaised( true, true, std::numeric_limits<float>::quiet_NaN(), 99.0f ) && !ra::AlarmRaised( true, true, 10.0f * M, std::numeric_limits<float>::quiet_NaN()), "P15cx.3 alarm: a NaN input raises none" );
	Check( ra::AlarmAnswerers( 0 ) == 0 && ra::AlarmAnswerers( -2 ) == 0 && ra::AlarmAnswerers( 1 ) == 1 && ra::AlarmAnswerers( 3 ) == 1 && ra::AlarmAnswerers( 4 ) == 2 && ra::AlarmAnswerers( 9 ) == 2, "P15cx.3 alarm: answerers 0, 1 for 1-3 Rebel bots, 2 from 4 (H143)" );
	ra::AnswerCand c[5] = { { 50.0f * M, false, false, true }, { 10.0f * M, false, false, true }, { 5.0f * M, true, false, true }, { 20.0f * M, false, true, true }, { 3.0f * M, false, false, false } };
	int out[4];
	int n = ra::PickAnswerers( c, 5, 2, out );
	Check( n == 2 && out[0] == 1 && out[1] == 0, "P15cx.3 alarm: the nearest by route that is not in a fight, not answering and alive (the fighter, the answerer and the dead are skipped)" );
	n = ra::PickAnswerers( c, 5, 1, out );
	Check( n == 1 && out[0] == 1, "P15cx.3 alarm: one answerer wanted: the nearest free one" );
	n = ra::PickAnswerers( c, 5, 4, out );
	Check( n == 2, "P15cx.3 alarm: fewer free candidates than wanted: only those" );
	Check( ra::PickAnswerers( c, 0, 2, out ) == 0 && ra::PickAnswerers( c, 5, 0, out ) == 0 && ra::PickAnswerers( nullptr, 5, 2, out ) == 0, "P15cx.3 alarm: no candidates or none wanted: 0" );
	ra::AnswerCand farC[2] = { { std::numeric_limits<float>::quiet_NaN(), false, false, true }, { 400.0f * M, false, false, true } };
	n = ra::PickAnswerers( farC, 2, 1, out );
	Check( n == 1 && out[0] == 1, "P15cx.3 alarm: an unknown (NaN) route length counts as very far" );
	Check( ra::AlarmStillOn( 9.99f ) && !ra::AlarmStillOn( 10.0f ) && ra::AlarmStillOn( 0.0f ) && !ra::AlarmStillOn( std::numeric_limits<float>::quiet_NaN()), "P15cx.3 alarm: the answerers stay while the escort is there plus 10 s (9.99 s on, 10 s off)" );
}

void TestRebelAmbusherGoal( void )
{
	using namespace tf_bot;
	Check( RebelHunterGoal( { false, false, false, 2, true, true } ) == RebelGoal::None && RebelHunterGoal( { false, false, false, 0, false, true } ) == RebelGoal::None, "P15cx.3 goal: an ambusher never walks to a known group and never hunts (none)" );
	Check( RebelHunterGoal( { true, false, false, 2, true, true } ) == RebelGoal::ShootHostage, "P15cx.3 goal: an ambusher shoots a hostage in sight (H127 kept)" );
	Check( RebelHunterGoal( { false, true, false, 2, true, true } ) == RebelGoal::ShootLeader, "P15cx.3 goal: an ambusher sees a leader: the normal fight" );
	Check( RebelHunterGoal( { true, true, true, 2, true, true } ) == RebelGoal::None, "P15cx.3 goal: self-defence first for an ambusher" );
	Check( RebelHunterGoal( { false, false, false, 1, true, false } ) == RebelGoal::KnownGroup, "P15cx.3 goal: a hunter (not an ambusher) still walks to a known group (the old mode)" );
	Check( IsHostageRole( Role::Ambush ) && !strcmp( RoleName( Role::Ambush ), "ambush" ), "P15cx.3: the Ambush role is a hostage role named ambush" );
	// the old split rules stay for tf_dev_rebel_split 1 and a Ghost match; a Default round uses DealAmbushers, not holders
	Check( ZoneHolderCount( 6, 2 ) == 3 && ZoneHolderCount( 1, 4 ) == 1, "P15cx.3: ZoneHolderCount and DealZones keep their rules (the P15cv.5 split of a Ghost match and tf_dev_rebel_split 1)" );
}

void TestRelaxedShare( void )
{
	namespace fl = tf_bot_flank;
	// the relaxed share of a hostage map that found one route: routes sharing 40 % of the middle are distinct at 50 % and not at 25 %
	int nodesA[21], nodesB[21];
	float pts[21][3];
	for( int i = 0; i < 21; i++ )
	{
		nodesA[i] = i;
		pts[i][0] = (float)i * 100.0f; pts[i][1] = 0.0f; pts[i][2] = 0.0f;
		nodesB[i] = ( i >= 6 && i <= 10 ) ? 100 + i : i;		// 5 of the 8 middle links differ... the first and last differing nodes make 5 links not shared
	}
	fl::Link la[32], lb[32];
	float lla[32], llb[32];
	const int na = fl::MiddleLinks( nodesA, pts, 21, la, 32, lla ), nb = fl::MiddleLinks( nodesB, pts, 21, lb, 32, llb );
	const float share = fl::SharedTailShare( la, na, lla, lb, nb );
	Check( share > 0.25f && share <= 0.5f, "P15cx.3 relaxed: the test routes share between 25 % and 50 % of the middle" );
	Check( !fl::RoutesDistinctMiddle( la, na, lla, lb, nb, llb ) && fl::RoutesDistinctMiddle( la, na, lla, lb, nb, llb, fl::kHostageRelaxedShare ), "P15cx.3 relaxed: not distinct at 25 %, distinct at the relaxed 50 % (a hostage map with one route only)" );
	Check( fl::kHostageRelaxedShare == 0.5f && fl::kMaxSharedShare == 0.25f, "P15cx.3 relaxed: the strict share stays 25 % (the bomb retake never relaxes), the relaxed one is 50 %" );
}

void TestFlankerPace( void )
{
	namespace es = tf_bot_escort;
	const float m = es::kUnitsPerMeter;
	es::PushWhy why;
	Check( es::FlankerPace( 0.1f, 0.5f, 100.0f * m, 1, 0.0f, &why ) == es::FlankMove::Push && why == es::PushWhy::OneRoute, "flanker pace: one route -> push at once" );
	Check( es::FlankerPace( 0.1f, 0.5f, 29.9f * m, 3, 0.0f, &why ) == es::FlankMove::Push && why == es::PushWhy::LeaderNear, "flanker pace: the leader 29.9 m from the zone -> push" );
	Check( es::FlankerPace( 0.1f, 0.5f, 30.1f * m, 3, 0.0f ) != es::FlankMove::Push, "flanker pace: the leader 30.1 m from the zone -> not yet" );
	Check( es::FlankerPace( 0.5f, 0.2f, 100.0f * m, 3, 0.0f ) == es::FlankMove::Wait, "flanker pace: mine 0.5, leader 0.2 -> wait" );
	Check( es::FlankerPace( 0.35f, 0.2f, 100.0f * m, 3, 0.0f ) == es::FlankMove::Advance, "flanker pace: mine 0.35, leader 0.2 -> advance (within 0.20)" );
	Check( es::FlankerPace( 0.5f, 0.2f, 100.0f * m, 3, 20.0f, &why ) == es::FlankMove::Push && why == es::PushWhy::Waited, "flanker pace: waited 20 s -> push" );
	Check( es::FlankerPace( 0.1f, 0.1f, 100.0f * m, 3, 19.9f ) == es::FlankMove::Advance, "flanker pace: waited 19.9 s -> still not" );
	Check( es::FlankerPace( 0.1f, 0.0f, -1.0f, 3, 0.0f ) != es::FlankMove::Push, "flanker pace: an unknown leader distance is not near" );
	Check( es::FlankerPace( NAN, 0.0f, 100.0f * m, 3, 0.0f ) == es::FlankMove::Advance && es::FlankerPace( 0.5f, NAN, 100.0f * m, 3, 0.0f ) == es::FlankMove::Wait, "flanker pace: a NaN progress counts 0" );
	Check( !strcmp( es::FlankMoveName( es::FlankMove::Wait ), "wait" ) && !strcmp( es::FlankMoveName( es::FlankMove::Push ), "push" ) && !strcmp( es::PushWhyName( es::PushWhy::LeaderNear ), "leader-near" ), "flanker pace: the names" );
}

void TestAlongPolyline( void )
{
	namespace es = tf_bot_escort;
	const float line[3][3] = { { 0, 0, 0 }, { 100, 0, 0 }, { 100, 200, 0 } };
	const float on2[3] = { 100, 50, 0 }, before[3] = { -50, 0, 0 }, past[3] = { 100, 500, 0 }, off[3] = { 40, 30, 10 };
	Check( fabsf( es::AlongPolyline( line, 3, on2 ) - 150.0f ) < 0.01f, "along polyline: a point on the second segment" );
	Check( es::AlongPolyline( line, 3, before ) == 0.0f, "along polyline: before the start -> 0" );
	Check( fabsf( es::AlongPolyline( line, 3, past ) - 300.0f ) < 0.01f, "along polyline: past the end -> the length" );
	Check( fabsf( es::AlongPolyline( line, 3, off ) - 40.0f ) < 0.01f, "along polyline: off the line -> its projection" );
	Check( es::AlongPolyline( line, 1, on2 ) == 0.0f && es::AlongPolyline( nullptr, 3, on2 ) == 0.0f, "along polyline: n < 2 -> 0" );
	Check( fabsf( es::PolylineLength( line, 3 ) - 300.0f ) < 0.01f && es::PolylineLength( line, 1 ) == 0.0f, "polyline length" );
	float out[3];
	Check( es::PointAlongPolyline( line, 3, 150.0f, out ) && fabsf( out[0] - 100.0f ) < 0.01f && fabsf( out[1] - 50.0f ) < 0.01f, "point along polyline: the middle of the second segment" );
	Check( es::PointAlongPolyline( line, 3, 9999.0f, out ) && out[1] == 200.0f && es::PointAlongPolyline( line, 3, -5.0f, out ) && out[0] == 0.0f, "point along polyline: clamped to both ends" );
	Check( !es::PointAlongPolyline( line, 0, 1.0f, out ), "point along polyline: an empty line -> false" );
}

// P15ct.5: a skipped hostage is never a candidate (a caller takes his group's, a fetcher one hostage, an escort none)
void TestHostageSkip( void )
{
	using namespace tf_bot;
	HostageView v[2] = {};
	for( int i = 0; i < 2; i++ )
	{
		v[i].ent = 10 + i;
		v[i].alive = true;
		v[i].pathToMe = 100.0f + i * 100.0f;
		v[i].pos[0] = 100.0f + i * 200.0f;
	}
	HostageSelfIn s = {};
	s.sf = true;
	s.me = 3;
	HostageOut o = DecideHostageTask( s, v, 2, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 10, "hostage skip: nothing skipped: the nearest" );
	v[0].skip = true;
	o = DecideHostageTask( s, v, 2, kCallStand );
	Check( o.task == HostageTask::GoTo && o.targetEnt == 11, "hostage skip: the nearest skipped: the other" );
	v[1].skip = true;
	o = DecideHostageTask( s, v, 2, kCallStand );
	Check( o.task == HostageTask::Hunt, "hostage skip: every hostage skipped: nothing to do (an escort)" );
	v[0].pos[0] = 20.0f;
	o = DecideHostageTask( s, v, 2, kCallStand );
	Check( o.task == HostageTask::Hunt, "hostage skip: a skipped hostage in call range is not called" );
	v[0].skip = false;
	o = DecideHostageTask( s, v, 2, kCallStand );
	Check( o.task == HostageTask::Call && o.targetEnt == 10, "hostage skip: the same hostage not skipped is called" );
}

void TestFlankHops( void )
{
	namespace fl = tf_bot_flank;
	float pts[10][3];
	for( int i = 0; i < 10; i++ )
	{
		pts[i][0] = i * 5.0f * fl::kUnitsPerMeter;
		pts[i][1] = pts[i][2] = 0.0f;
	}
	int hops[16];
	const int n = fl::HopIndices( pts, 10, hops, 16 );
	Check( n >= 2 && hops[n - 1] == 9 && hops[0] == 3, "flank hops: a hop about every 12 m (3 nodes of 5 m), the last node always" );
	Check( fl::HopIndices( pts, 1, hops, 16 ) == 1 && hops[0] == 0 && fl::HopIndices( pts, 0, hops, 16 ) == 0 && fl::HopIndices( pts, 10, hops, 1 ) == 1, "flank hops: one node, none, cap 1" );
	// hold: the last node at least 12 m from the route end (nodes 5 m apart: node 6 is 15 m from node 9, node 7 is 10 m)
	Check( fl::HoldIndex( pts, nullptr, 10 ) == 6 && fl::HoldIndex( pts, nullptr, 0 ) == -1, "flank hold: the last node at least 12 m before the objective" );
	unsigned char cover[10] = {};
	cover[5] = 1;
	Check( fl::HoldIndex( pts, cover, 10 ) == 5, "flank hold: a cover node within 6 m of the hold node is preferred" );
	cover[5] = 0;
	cover[8] = 1;		// 5 m from the end: too near the objective
	Check( fl::HoldIndex( pts, cover, 10 ) == 6, "flank hold: a cover node nearer than 12 m to the objective is not used" );
	Check( fl::HoldIndex( pts, nullptr, 2 ) == 0, "flank hold: a route shorter than 12 m holds at its start" );
}

// P15cm.7b (H47): the bomb flank only when the flankers arrive in time
void TestFlankArrivesInTime( void )
{
	namespace fl = tf_bot_flank;
	// bombLeft > flank x 1.3 + hold walk + 5 + defuse + 1: flank 10 s, hold 4.5 s, defuse 10 s: 13 + 4.5 + 5 + 10 + 1 = 33.5
	Check( fl::FlankArrivesInTime( 33.51f, 10.0f, 4.5f, 10.0f ) && !fl::FlankArrivesInTime( 33.5f, 10.0f, 4.5f, 10.0f ), "bomb flank in time: both sides of the edge (33.5 s)" );
	Check( fl::kFlankTravelSlack == 1.3f && fl::FlankArrivesInTime( 44.0f, 10.0f, 4.5f, 10.0f ) && !fl::FlankArrivesInTime( 44.0f, 20.0f, 4.5f, 10.0f ), "bomb flank in time: a 45 s bomb, a 10 s flank fits, a 20 s flank does not (the flank walk counts x 1.3)" );
	Check( !fl::FlankArrivesInTime( 44.0f, 26.0f, 4.5f, 10.0f ) && !fl::FlankArrivesInTime( 0.0f, 0.0f, 0.0f, 10.0f ) && !fl::FlankArrivesInTime( 8.0f, 1.0f, 1.0f, 10.0f ), "bomb flank in time: a 26 s flank (3800 u), 0 s and 8 s left: no" );
	// it never admits what FlankFitsBomb (the old rule) refuses
	bool stricter = true;
	for( float left = 5.0f; left < 60.0f; left += 0.5f )
		for( float t = 0.0f; t < 40.0f; t += 1.0f )
			if( fl::FlankArrivesInTime( left, t, 4.5f, 10.0f ) && !fl::FlankFitsBomb( left, t, 10.0f ))
				stricter = false;
	Check( stricter, "bomb flank in time: stricter than FlankFitsBomb everywhere" );
	// the hold walk counts: a longer walk to the bomb from the hold spot shrinks the room
	Check( fl::FlankArrivesInTime( 34.0f, 10.0f, 4.5f, 10.0f ) && !fl::FlankArrivesInTime( 34.0f, 10.0f, 5.5f, 10.0f ), "bomb flank in time: the hold bot's walk counts" );
}

void TestHostageExperience( void )
{
	TargetExperience e;
	ResetExperience( e, 2, TargetKind::Hostages );
	Check( e.kind == TargetKind::Hostages && e.targets == 2, "hostage exp: the kind" );
	// Rebels at group 0: 3 x 2 rescues + 0.5 x 4 deaths - 0.25 x 2 enemy deaths = 7.5
	AddEvent( e, 1, 0, ExpEvent::Rescue, 2.0f );
	AddEvent( e, 0, 0, ExpEvent::Death, 4.0f );
	AddEvent( e, 1, 0, ExpEvent::Death, 2.0f );		// Special Force deaths there: enemy deaths of the Rebels
	Check( fabsf( LossScore( e, 0, 0 ) - ( 6.0f + 2.0f - 0.5f )) < 1e-4f, "hostage exp: Rebel loss at a group = 3 rescues + 0.5 deaths - 0.25 enemy deaths" );
	Check( LossScore( e, 1, 0 ) == 0.0f && LossScore( e, 0, 1 ) == 0.0f && LossScore( e, 0, 5 ) == 0.0f && LossScore( e, 2, 0 ) == 0.0f, "hostage exp: Special Force at a group 0, an empty group 0, out of range 0" );
	DecayExperience( e );
	Check( fabsf( e.team[1][0].rescues - 1.6f ) < 1e-4f && e.rounds == 1, "hostage exp: rescues decay x 0.8 per round" );
	Check( !strcmp( ExpEventName( ExpEvent::Rescue ), "rescue" ), "hostage exp: the event name" );
	// the allocation: a group the Rebels keep losing gets the guards (top share stacks)
	ResetExperience( e, 2, TargetKind::Hostages );
	AddEvent( e, 1, 1, ExpEvent::Rescue, 3.0f );
	const bool both[kMaxSites] = { true, true, true, true };
	DefenceIn in = { &e, 0, 2, both, 4 };
	DefenceOut d = DecideDefence( in );
	Check( d.mode == SplitMode::Stack && d.top == 1 && d.count[1] == 3 && d.count[0] == 1, "hostage exp: three rescues at group 1: stack 3 / 1 (a watcher at group 0)" );
	ResetExperience( e, 2, TargetKind::Hostages );
	d = DecideDefence( in );
	Check( d.mode == SplitMode::Split && d.count[0] == 2 && d.count[1] == 2, "hostage exp: no experience: an even split over the groups" );
	const bool onlyOne[kMaxSites] = { false, true, false, false };
	DefenceIn in2 = { &e, 0, 2, onlyOne, 3 };
	d = DecideDefence( in2 );
	Check( d.count[0] == 0 && d.count[1] == 3, "hostage exp: an unreachable group gets no guards" );
	// the existing rows are unchanged
	TargetExperience s;
	ResetExperience( s, 2, TargetKind::Site );
	AddEvent( s, 0, 0, ExpEvent::Explode, 1.0f );
	AddEvent( s, 1, 0, ExpEvent::Rescue, 5.0f );
	Check( fabsf( LossScore( s, 1, 0 ) - 3.0f ) < 1e-4f, "hostage exp: a site's Special Force loss ignores rescues (3 x 1 explosion)" );
	Check( fabsf( kGuardRadius - 15.0f * 39.37f ) < 0.01f && fabsf( kGuardLeash - 8.0f * 39.37f ) < 0.01f, "P15cq.9 D9.3: the guard area is 15 m, the leash 8 m beyond it" );
	{
		const float lim = kGuardRadius + kGuardLeash;
		Check( LeashAllowsChase( 22.9f * 39.37f, 10.0f ) && !LeashAllowsChase( 23.1f * 39.37f, 10.0f ), "P15cq.9 D9.3: a seen enemy 22.9 m from the group is chased, 23.1 m is not" );
		Check( LeashAllowsChase( 10.0f, 22.9f * 39.37f ) && !LeashAllowsChase( 10.0f, 23.1f * 39.37f ) && LeashAllowsChase( lim, lim ), "P15cq.9 D9.3: the guard itself may be at most 23 m from the group" );
		int out[4], per0[] = { 3, 1 };
		Check( DealGuards( per0, 2, 5, out ) == 5 && out[0] + out[1] == 5 && out[0] >= 3 && out[1] >= 1, "P15cq.9 D9.1: five bots over groups of 3 and 1 hostages: every group at least one, the bigger group more" );
		const int per1[] = { 2, 0, 2 };
		Check( DealGuards( per1, 3, 4, out ) == 4 && out[0] == 2 && out[1] == 0 && out[2] == 2, "P15cq.9 D9.1: a group with no living hostage gets no guard; the others share" );
		const int per2[] = { 1, 1, 1, 1 };
		Check( DealGuards( per2, 4, 2, out ) == 2 && out[0] + out[1] + out[2] + out[3] == 2, "P15cq.9 D9.1: fewer bots than groups: one each while they last" );
		Check( DealGuards( per2, 4, 0, out ) == 0 && DealGuards( nullptr, 4, 3, out ) == 0 && DealGuards( per2, 0, 3, out ) == 0, "P15cq.9 D9.1: no bots, no table, no groups: nobody dealt" );
		const int none[] = { 0, 0 };
		Check( DealGuards( none, 2, 3, out ) == 0, "P15cq.9 D9.4: no living hostage in any group: nobody dealt (the bots hunt as before)" );
	}
	{
		// D9.2 TestEntrancesPick: two routes into a centre give two entrances, one route gives one (a route is a polyline from far to the centre)
		float r1[5][3] = { { -2000, 0, 0 }, { -1000, 0, 0 }, { -500, 0, 0 }, { -200, 0, 0 }, { 0, 0, 0 } };		// from the west
		float r2[5][3] = { { 0, 2000, 0 }, { 0, 1000, 0 }, { 0, 500, 0 }, { 0, 200, 0 }, { 0, 0, 0 } };		// from the north
		float list[kMaxEntrances][3];
		int n = 0;
		float e[3];
		Check( EntranceOfRoute( r1, 5, kEntranceAhead, e ) && fabsf( e[0] + 1000.0f ) < 0.01f, "P15cq.9 D9.2: the entrance is the route point 15 m (590 u) of path from the centre" );
		n = AddEntrance( list, n, kMaxEntrances, e, kEntranceMerge );
		Check( n == 1, "P15cq.9 D9.2: one route gives one entrance" );
		EntranceOfRoute( r2, 5, kEntranceAhead, e );
		n = AddEntrance( list, n, kMaxEntrances, e, kEntranceMerge );
		Check( n == 2 && fabsf( list[1][1] - 1000.0f ) < 0.01f, "P15cq.9 D9.2: a second route from another side gives a second entrance" );
		EntranceOfRoute( r1, 5, kEntranceAhead, e );
		Check( AddEntrance( list, n, kMaxEntrances, e, kEntranceMerge ) == 2, "P15cq.9 D9.2: a route that enters the same way adds nothing" );
		Check( EntranceOfRoute( r1, 1, kEntranceAhead, e ) && e[0] == -2000.0f && !EntranceOfRoute( nullptr, 5, 1.0f, e ) && !EntranceOfRoute( r1, 0, 1.0f, e ), "P15cq.9 D9.2: a one-point route is its own entrance; an empty route has none" );
		float full[2][3] = {};
		Check( AddEntrance( full, 2, 2, e, 1.0f ) == 2, "P15cq.9 D9.2: a full list takes no more" );
	}
	Check( !strcmp( RoleName( Role::Rescue ), "rescue" ) && !strcmp( RoleName( Role::LeadOut ), "lead" ) && !strcmp( RoleName( Role::GuardHostages ), "guard-hostages" ) && !strcmp( RoleName( Role::DropGuard ), "drop-guard" ), "hostage roles: the names (the old ones keep theirs)" );
	Check( IsHostageRole( Role::HuntRescue ) && !strcmp( RoleName( Role::HuntRescue ), "hunt-rescue" ), "P15cq.9: the hunter role is a hostage role, named hunt-rescue" );
	Check( IsHostageRole( Role::Rescue ) && IsHostageRole( Role::LeadOut ) && IsHostageRole( Role::GuardHostages ) && !IsHostageRole( Role::Guard ) && !IsHostageRole( Role::None ) && !IsHostageRole( Role::DropGuard ), "hostage roles: IsHostageRole" );
	MissionFacts mf = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
	Check( !mf.hostageRound && mf.hostagesAlive == 0 && mf.hostagesRescued == 0 && !mf.vipRound, "mission facts: the old initialiser leaves the hostage fields at their defaults" );
}

// ---- P15ct.1 ----
void TestModeSwitchNoHold( void )
{
	using namespace tf_trigger;
	ModeSwitchState st;
	ModeSwitchIn in = { 7, kFullAuto, kSemi, kSemi | kFullAuto, SwitchBlock::None, 10.0f, true, 0.0f };
	bool never = true;
	for( int i = 0; i < 20; i++ )
	{
		in.now = 10.0f + 0.1f * i;
		const ModeSwitchOut o = StepModeSwitch( st, in );
		never = never && !o.holdFire && !o.press && !st.active;
	}
	Check( never, "mode switch: with the target in sight the bot never holds fire and never presses" );
	in.targetInSight = false; in.sinceSeen = 0.5f; in.now = 20.0f;
	Check( !StepModeSwitch( st, in ).press && !st.active, "mode switch: no enemy for 0.5 s: no press yet" );
	in.sinceSeen = 1.0f;
	ModeSwitchOut o = StepModeSwitch( st, in );
	Check( o.press && !o.holdFire && o.event == ModeEvent::Started && st.active && st.presses == 1, "mode switch: no enemy for 1.0 s: the first press, the fire is never held" );
	in.now = 20.3f;
	Check( !StepModeSwitch( st, in ).press, "mode switch: the next press waits kModeSwitchRetry" );
	in.now = 20.6f;
	Check( StepModeSwitch( st, in ).press && st.presses == 2, "mode switch: pressed again after 0.6 s" );
	in.targetInSight = true; in.now = 20.7f;
	o = StepModeSwitch( st, in );
	Check( o.event == ModeEvent::Abandoned && !o.press && !st.active && !o.holdFire, "mode switch: a target in sight abandons the switch, no press" );
	in.targetInSight = false; in.now = 21.0f; in.sinceSeen = 1.0f;
	StepModeSwitch( st, in );
	in.current = kSemi; in.now = 21.1f;
	o = StepModeSwitch( st, in );
	Check( o.event == ModeEvent::Ok && !st.active, "mode switch: the wanted mode reached ends it with Ok" );
	in.current = kSemi; in.now = 21.2f;
	Check( StepModeSwitch( st, in ).event == ModeEvent::None, "mode switch: already in the wanted mode with no switch active: nothing" );
	// give up and cooldown
	ModeSwitchState g;
	ModeSwitchIn gi = { 7, kFullAuto, kSemi, kSemi | kFullAuto, SwitchBlock::Animation, 30.0f, false, 5.0f };
	StepModeSwitch( g, gi );
	gi.now = 31.4f;
	Check( StepModeSwitch( g, gi ).event == ModeEvent::None && g.active, "mode switch: under 1.5 s no give-up" );
	gi.now = 31.5f;
	o = StepModeSwitch( g, gi );
	Check( o.event == ModeEvent::GaveUp && !g.active && !o.press, "mode switch: 1.5 s without success gives up" );
	gi.block = SwitchBlock::None; gi.now = 33.0f;
	Check( !StepModeSwitch( g, gi ).press, "mode switch: no press during the 3 s cooldown" );
	gi.now = 34.6f;
	Check( StepModeSwitch( g, gi ).press, "mode switch: pressing is allowed again after the cooldown" );
	// a deploy or a reload keeps the give-up clock back
	ModeSwitchState d;
	ModeSwitchIn di = { 7, kFullAuto, kSemi, kSemi | kFullAuto, SwitchBlock::Deploy, 50.0f, false, 5.0f };
	StepModeSwitch( d, di );
	bool noGive = true;
	for( int i = 1; i <= 30; i++ )
	{
		di.now = 50.0f + 0.2f * i;
		di.block = i % 2 ? SwitchBlock::Deploy : SwitchBlock::Reload;
		const ModeSwitchOut dout = StepModeSwitch( d, di );
		noGive = noGive && dout.event != ModeEvent::GaveUp && !dout.press;
	}
	Check( noGive && d.active, "mode switch: a deploy or reload block restarts the give-up clock" );
	// unsupported, wanted 0, weapon change
	ModeSwitchState u;
	ModeSwitchIn ui = { 7, kFullAuto, kBurst, kSemi | kFullAuto, SwitchBlock::None, 60.0f, false, 5.0f };
	Check( !StepModeSwitch( u, ui ).press && !u.active, "mode switch: an unsupported wanted mode does nothing" );
	ui.wanted = 0;
	Check( !StepModeSwitch( u, ui ).press && !u.active, "mode switch: wanted 0 does nothing" );
	ui.wanted = kSemi;
	StepModeSwitch( u, ui );
	ui.weaponId = 8; ui.now = 60.05f; ui.current = kSemi;		// the new weapon is already in the wanted mode
	StepModeSwitch( u, ui );
	Check( !u.active, "mode switch: a weapon change ends the switch" );
	ModeSwitchState w;
	ModeSwitchIn wi = { 7, kFullAuto, kSemi, kSemi | kFullAuto, SwitchBlock::None, 70.0f, false, 5.0f };
	StepModeSwitch( w, wi );
	wi.weaponId = 9; wi.now = 70.1f;
	const ModeSwitchOut wo = StepModeSwitch( w, wi );
	Check( wo.event == ModeEvent::Started && w.weaponId == 9 && w.presses == 1, "mode switch: after a weapon change a fresh switch starts for the new weapon" );
}

void TestBurstPauseMoving( void )
{
	Check( Near( BurstMaxPause( Difficulty::Easy, true ), 1.0f ) && Near( BurstMaxPause( Difficulty::Normal, true ), 0.6f ) && Near( BurstMaxPause( Difficulty::Hard, true ), 0.35f ) && Near( BurstMaxPause( Difficulty::Expert, true ), 0.2f ), "burst pause: moving 1.0 / 0.6 / 0.35 / 0.2 s by difficulty" );
	Check( Near( BurstMaxPause( Difficulty::Easy, false ), 1.0f ) && Near( BurstMaxPause( Difficulty::Normal, false ), 1.0f ) && Near( BurstMaxPause( Difficulty::Hard, false ), 1.0f ) && Near( BurstMaxPause( Difficulty::Expert, false ), 1.0f ), "burst pause: standing still 1.0 s for every difficulty" );
	Check( Near( BurstMaxPause( (Difficulty)9, true ), 0.6f ), "burst pause: an invalid difficulty gives normal" );
	FireInput f = {};
	f.canAim = f.inCone = true; f.dist = 500.0f; f.weaponAccuracy = 80.0f; f.tapAccuracy = 50.0f;
	f.burstLimit = 3; f.resumeAccuracy = 98.0f; f.waiting = true; f.maxPause = 0.2f;
	f.waited = 0.19f;
	Check( DecideFire( f ).wait && !DecideFire( f ).attack, "burst pause: waited 0.19 of 0.2: still waiting" );
	f.waited = 0.2f;
	Check( DecideFire( f ).attack && !DecideFire( f ).wait, "burst pause: waited 0.2: fires" );
	f.maxPause = kBurstMaxPause; f.waited = 0.5f;
	Check( DecideFire( f ).wait, "burst pause: the default max pause keeps the 1 s rule" );
	f.waited = 1.0f;
	Check( DecideFire( f ).attack, "burst pause: the default max pause ends at 1 s" );
}

void TestTraceBudgetShare( void )
{
	TraceBudget b;
	b.SetBudget( 2000 );
	b.BeginFrame( 0.0f, 20 );
	Check( b.Share() == 100, "trace budget: 2000 for 20 bots is 100 each" );
	b.BeginFrame( 0.0f, 0 );
	Check( b.Share() == 2000, "trace budget: 0 bots counts as 1" );
	b.BeginFrame( 0.0f, 2000 );
	Check( b.Share() == kMinTraceShare, "trace budget: the share is at least 3" );
	TraceBudget c;
	c.SetBudget( 2000 );
	c.BeginFrame( 0.0f, 20 );
	int a = 0;
	for( int i = 0; i < 150; i++ )
		a += c.Take( 1, false ) ? 1 : 0;
	Check( a == 100 && c.Denied() == 50, "trace budget: a bot over its share is refused (100 granted, 50 denied)" );
	Check( c.Take( 2, false ) && c.Take( 2, false ), "trace budget: another bot still gets its traces" );
	Check( c.Take( 1, true ) && c.Take( 1, true ) && c.Take( 1, true ), "trace budget: a priority trace is granted over the share" );
	Check( c.Denied() == 50 && c.Used() == 105, "trace budget: denials and use counted (priority is used, not denied)" );
	int u, d, n;
	c.BeginFrame( 0.5f, 20 );
	Check( c.Used() == 105, "trace budget: the window holds inside 1 s" );
	Check( !c.WindowClosed( 0.5f, u, d, n ), "trace budget: no closed window inside 1 s" );
	c.BeginFrame( 1.0f, 20 );
	Check( c.Used() == 0 && c.Denied() == 0 && c.Take( 1, false ), "trace budget: a new window after 1 s resets the counts and the shares" );
	Check( c.WindowClosed( 1.0f, u, d, n ) && d == 50 && u == 105 && n == 20, "trace budget: the closed window with denials is reported with its numbers" );
	Check( !c.WindowClosed( 1.0f, u, d, n ), "trace budget: reported once" );
	c.BeginFrame( 2.0f, 20 );
	Check( !c.WindowClosed( 2.0f, u, d, n ), "trace budget: a closed window without a denial is not reported" );
	c.Take( 1, false );
	c.BeginFrame( 1.5f, 20 );
	Check( c.Used() == 0, "trace budget: a time that went backwards starts a new window" );
	TraceBudget f;
	f.SetBudget( 10 ); f.SetFirstCome( true ); f.BeginFrame( 0.0f, 5 );
	int g = 0;
	for( int i = 0; i < 15; i++ )
		g += f.Take( 1, false ) ? 1 : 0;
	Check( g == 10, "trace budget: the old first-come rule grants the whole budget to one bot" );
}

void TestSeenKeep( void )
{
	Memory m;
	m.Reset();
	const Vec3 p = { 1, 2, 3 }, p2 = { 9, 9, 9 };
	m.Note( 5, KnowSource::Seen, p, 1.0f );
	Check( m.KeepSeen( 5, 1.1f ), "keep: a fresh Seen entry is kept once" );
	const Entry *e = m.LastKnown( 5 );
	Check( e && Near( e->time, 1.1f ) && Near( e->pos.x, 1.0f ) && Near( e->firstSeen, 1.0f ), "keep: the time is refreshed, the position and firstSeen are not" );
	Check( !m.KeepSeen( 5, 1.2f ), "keep: a second keep in a row is refused" );
	m.Note( 5, KnowSource::Seen, p2, 1.3f );
	Check( m.KeepSeen( 5, 1.35f ), "keep: a Note resets it" );
	Check( m.LastKnown( 5 ) && Near( m.LastKnown( 5 )->firstSeen, 1.0f ), "keep: the firstSeen survives (the reaction delay does not run again)" );
	Check( !m.KeepSeen( 5, 2.0f ), "keep: a stale entry is not kept" );
	m.Note( 6, KnowSource::LastSeen, p, 1.0f );
	Check( !m.KeepSeen( 6, 1.0f ) && !m.KeepSeen( 77, 1.0f ), "keep: a non-Seen or unknown entry is not kept" );
	m.Reset();
	m.Note( 8, KnowSource::Seen, p, 10.0f );
	m.KeepSeen( 8, 10.1f );
	Check( m.CanAimAt( 8, 10.2f, 0.12f ), "keep: CanAimAt after a keep uses the original firstSeen" );
	Check( !m.CanAimAt( 8, 10.2f, 0.5f ), "keep: the reaction delay still counts from the first sighting" );
}

void TestFirstSightTurn( void )
{
	Check( Near( FirstSightTurnScale( Difficulty::Hard, 20.0f, 0.2f, false ), 2.0f ) && Near( FirstSightTurnScale( Difficulty::Expert, 20.0f, 0.2f, false ), 900.0f / 540.0f, 0.001f ), "first sight turn: hard 2.0, expert 1.67 inside 30 degrees and 1 s" );
	Check( Near( FirstSightTurnScale( Difficulty::Hard, 30.0f, 0.2f, false ), 2.0f ) && Near( FirstSightTurnScale( Difficulty::Hard, 30.1f, 0.2f, false ), 1.0f ), "first sight turn: 30 degrees counts, 30.1 does not" );
	Check( Near( FirstSightTurnScale( Difficulty::Expert, 20.0f, 1.0f, false ), 1.0f ) && Near( FirstSightTurnScale( Difficulty::Expert, 20.0f, 0.99f, false ), 900.0f / 540.0f, 0.001f ), "first sight turn: after 1 s the scale is 1" );
	Check( Near( FirstSightTurnScale( Difficulty::Expert, 20.0f, 0.2f, true ), 1.0f ), "first sight turn: after the first shot the scale is 1" );
	Check( Near( FirstSightTurnScale( Difficulty::Easy, 5.0f, 0.1f, false ), 1.0f ) && Near( FirstSightTurnScale( Difficulty::Normal, 5.0f, 0.1f, false ), 1.0f ), "first sight turn: easy and normal turn as today" );
	Check( Near( FirstSightTurnScale( Difficulty::Hard, NAN, 0.1f, false ), 1.0f ) && Near( FirstSightTurnScale( Difficulty::Hard, 5.0f, NAN, false ), 1.0f ), "first sight turn: NaN input gives 1" );
}

void TestFireHoldLog( void )
{
	ContactLog c;
	c.Begin( 4, 2.0f );
	Check( c.Dominant() == HoldWhy::None, "hold log: nothing held gives none" );
	c.Note( HoldWhy::Reaction, 0.3f );
	c.Note( HoldWhy::Turn, 0.4f );
	Check( c.Dominant() == HoldWhy::None, "hold log: reaction and turn are never dominant" );
	c.Note( HoldWhy::Teammate, 0.1f );
	c.Note( HoldWhy::Burst, 0.5f );
	c.Note( HoldWhy::Mode, 0.2f );
	Check( c.Dominant() == HoldWhy::Burst, "hold log: the reason held longest wins" );
	c.Note( HoldWhy::None, 5.0f );
	Check( c.Dominant() == HoldWhy::Burst, "hold log: a None note changes nothing" );
	Check( c.Fire( 3.0f ) && Near( c.firstShot, 3.0f ) && !c.Fire( 4.0f ) && Near( c.firstShot, 3.0f ), "hold log: the first shot is recorded once" );
	c.Begin( 9, 5.0f );
	Check( c.target == 9 && c.firstShot < 0.0f && c.Dominant() == HoldWhy::None, "hold log: Begin clears the contact" );
	Check( !strcmp( HoldWhyName( HoldWhy::None ), "none" ) && !strcmp( HoldWhyName( HoldWhy::Reaction ), "reaction" ) && !strcmp( HoldWhyName( HoldWhy::Turn ), "turn" ) && !strcmp( HoldWhyName( HoldWhy::Mode ), "mode" ) && !strcmp( HoldWhyName( HoldWhy::Burst ), "burst" ), "hold log: names none reaction turn mode burst" );
	Check( !strcmp( HoldWhyName( HoldWhy::Budget ), "budget" ) && !strcmp( HoldWhyName( HoldWhy::Hostage ), "hostage" ) && !strcmp( HoldWhyName( HoldWhy::Teammate ), "teammate" ) && !strcmp( HoldWhyName( HoldWhy::Leash ), "leash" ) && !strcmp( HoldWhyName( HoldWhy::Other ), "other" ), "hold log: names budget hostage teammate leash other" );
	Check( !strcmp( HoldWhyName( HoldWhy::Zoom ), "zoom" ) && !strcmp( HoldWhyName( HoldWhy::Tap ), "tap" ) && !strcmp( HoldWhyName( HoldWhy::Release ), "release" ) && !strcmp( HoldWhyName( HoldWhy::Frozen ), "frozen" ), "hold log: names zoom tap release frozen" );
	Check( !strcmp( HoldWhyName( HoldWhy::NoGun ), "nogun" ) && !strcmp( HoldWhyName( (HoldWhy)99 ), "other" ), "hold log: names nogun and an unknown value is other" );
}

void BotSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestBotProfile();
	TestBotNames();
	TestBotQuota();
	TestBotQuotaAutoKick();
	TestPendingHumans();
	TestBotSteer();
	TestBotGoalsRoam();
	TestBotRoamModes();
	TestBotRoamNews();
	TestBotRoamSpread();
	TestBotRoamStuck();
	TestBotKnowledge();
	TestBotNearestK();	// P15y
	TestBotTasks();
	TestBotCombat();
	TestBotMelee();
	TestStabStrikeDistance();
	TestJudgeStab();
	TestDecideMeleeButtons();
	TestPickRushTarget();
	TestRushStrafe();
	TestBotSites();
	TestBotGoalsMission();
	TestBotMissionRebel();
	TestBotMissionSf();
	TestBotLoadout();
	TestBotSecondaryRoll();
	TestBotArmorRoll();
	TestBotAmmo();
	TestBotLastSeen();
	TestBotPickupSetting();
	TestPickBestItem();
	TestBotVipDecide();
	TestBotVipTarget();
	TestBotShieldNeverUsable();
	TestBotBlindLevel();
	TestBotBlindFire();
	TestBotRetreatPick();
	TestBotFacedLook();
	TestBotGrenadeDecide();
	TestBotFragSafe();
	TestBotFlashLanding();
	TestFlashLandingImmune();	// P15cj.1
	TestFlashUseful();		// P15cj.1
	TestGhostTraitName();		// P15cj.1, P15cu.3
	TestGhostApproach();		// P15cj.1
	TestGuessBlindLeft();		// P15cl.4
	TestFlashChargeWorth();		// P15cl.4
	TestGhostGroups();		// P15cl.5
	TestPickGroupTarget();		// P15cl.5
	TestGroupChargeSafe();		// P15cl.5
	TestGroupFlashStartAsk();		// P15cl.5
	TestGhostApproachGuessBlind();	// P15cl.4
	TestBotGrenadePitch();
	TestBotThrowWill();
	TestBotSpotTaken();
	TestBotGrenadeGive();
	TestBotGrenadeCountsGhost();
	TestBotGrenadeCountsHostage();
	TestGrenadeHostageBlast();
	TestBotGrenadeCarry();
	TestBotShieldParts();
	TestBotShieldThroughWeapons();
	TestBulletForWeaponCoversGuns();
	TestBotShieldTactic();
	TestBotTargetShieldPreference();
	TestBotGrenadeOverGun();
	TestBotShieldTacticGunElsewhere();
	TestBotHitReactRows();
	TestBotAccuracyTable();
	TestBotAimShare();
	TestNpcAimUnchanged();
	TestBotHitAttribution();
	TestBotPickHitAttacker();
	TestBotStepHitReact();
	TestBotAnswerTaskDesire();
	TestBotShieldPosture();
	TestBotShieldFlank();
	TestBotShieldLanding();
	TestBotExpUpdate();
	TestBotSplitDefence();
	TestBotSplitAttack();
	TestBotZoneGuard();
	TestBotSpacingActive();
	TestBotSpacingRadius();
	TestBotSpacingWalk();
	TestBotSpacingSlide();
	TestBotSpacingExempt();
	TestBotFollowPick();
	TestBotFollowActive();
	TestBotFollowSlot();
	TestBotFollowCheck();
	TestBotFollowFlip();

	TestBotShieldAllowed();
	TestBotShieldCapRows();
	TestBotShieldCount();
	TestBotShieldRedraw();
	TestBotShieldPick();
	TestBotShieldSpawnRule();
	TestBotShieldPickup();
	TestBotShieldRoles();
	TestBotNavStatus();	// P15cb.4
	TestBotCrouchJump();	// P15cb.6
	TestUnstuckLadder();	// bot-stuck-crouch-jump
	TestReplanRule();	// bot-roam-loop-fix
	TestClimbRule();	// P15cj
	TestTakeoffDistance();
	TestShotNewsMemory();	// P15by.1
	TestFreshShotNews();
	TestDropGuardCount();	// P15cf.1
	TestFetchGiveUp();
	TestPickNearest();
	TestGuardSpotScore();
	TestMissionDropEscort();
	TestRangeBands();	// P15cf.4
	TestWeaponKinds();
	TestWantedMode();
	TestModeSwitchNoHold();	// P15ct.1
	TestBurstPauseMoving();
	TestTraceBudgetShare();
	TestSeenKeep();
	TestFirstSightTurn();
	TestFireHoldLog();
	TestZoomWant();
	TestCloseIn();
	TestFireWhileClosing();
	TestThrowChance();
	TestCrouchToFire();
	TestOutmatched();
	TestNoticesGhost();	// P15cf.9
	TestGhostAim();
	TestGhostSfHitCut();
	TestCheckShots();
	TestCheckMode();
	TestPickCue();
	TestCheckState();
	TestGhostFocus();	// P15cl.3
	TestProbeGap();
	TestScoreProbePoint();
	TestPickProbePoint();
	TestProbeShots();
	TestProbeAllowed();
	TestGuessPoint();
	TestGuessBurst();
	TestSafeToRun();	// P15cf.10
	TestInSfView();
	TestGhostAttackSafe();
	TestShouldFlee();
	TestChooseLowHealth();		// P15cl.6
	TestAwareFleeStays();		// P15cl.6
	TestFleeSpotAndResume();
	TestCarrierMustRush();
	TestGhostStepRuns();
	TestNoProgressWatch();		// P15cg.1
	TestFailedStretch();
	TestLadder();
	TestWalkKindNames();
	TestZombieHuntQuiet();		// P15ci.5 / P15ci.5c
	TestHuntOver();
	TestOverlookAndRoom();
	TestHighGroundScore();
	TestHighSpotAssignment();
	TestLateWalk();
	TestZombieDrift();
	TestCampSpotScore();
	TestIsGrouped();
	TestBackAway();
	TestZombieModeWant();
	TestZombieGroups();
	TestGrenadeHumanGuard();
	TestZombieThrow();		// P15ci.5b
	TestSpotAssignment();
	TestMeetingCentre();
	TestZombiePhase();		// P15ci.6
	TestPickIsolatedHuman();
	TestPickSwarmTarget();
	TestZombiePlanFor();		// P15cp.2
	TestZombieLinkAvoid();		// P15cp.3
	TestZombieMayFlee();
	TestKitFromVisible();		// P15cp.5
	TestHumanAlone();
	TestPickHighValue();
	TestZombiePlanForHighValue();
	TestNemesisPickNearest();
	TestNemesisPlan();
	TestNemesisSkillUse();
	TestZombieResumeCap();
	TestDecideMeleeApproachUnaimed();
	TestZombieFleeResume();
	TestLastStand();
	TestSkillUseFor();
	TestFragExpectedDamage();		// P15cp.1
	TestZombieFragLethal();
	TestGroupHostages();
	TestLeaderLagAction();
	TestDecideHostageTask();
	TestHostageLineOfFire();
	TestZoneHolderCount();
	TestDealZones();
	TestHostageLineAimPoint();
	TestRebelHunterGoal();		// P15cv.5
	TestRebelShootsHostage();
	TestKnownGroups();
	TestLeaderWalk();
	TestHostageExperience();
	TestFlankTail();
	TestFlankDistinct();
	TestIsFlank();
	TestRoutesDistinct();
	TestDecideSplit();
	TestDealRoutes();
	TestAssignToRoutes();
	TestAssignRoles();
	TestShouldPush();
	TestShouldPushRoutes();
	TestBotInPlace();
	TestFlankFitsBomb();
	TestFlankHops();
	TestFlankArrivesInTime();
	TestEscortRoles();		// P15ct.5
	TestEscortAction();
	TestRescueFirst();
	TestFlankerPace();
	TestRescueRoles();		// P15cx.2
	TestDealRescuers();
	TestAttackerPhase();
	TestRouteState();
	TestPickRescueRoute();
	TestCollectRing();		// P15cx.6
	TestDecideHostageTaskCollect();
	TestCallFromStall();
	TestFileThroughZone();
	TestGuardRoles();
	TestRescuerLeash();
	TestPickRescueRouteNow();
	TestGuardsWantedH177();		// P15cx.7
	TestPickCoveredRescuer();
	TestLeaderNoStop();
	TestNextGroup();
	TestRescuerAt30();
	TestFrontAlong();		// P15cx.8
	TestRescuerFollow();
	TestClearerHolds();
	TestDealClearers();
	TestFrontStalledAt30();
	TestKeeperCount();
	TestGroupEscortP15cx11();
	TestLongHall();
	TestRouteSide();
	TestHostageDetour();
	TestRouteLearn();
	TestAmbushSpotScore();		// P15cx.3
	TestDealAmbushers();
	TestAmbushFireGate();
	TestZoneAlarm();
	TestRebelAmbusherGoal();
	TestRelaxedShare();
	TestAlongPolyline();
	TestHostageSkip();
	TestGhostTargetPick();		// P15cu.6
	TestGhostAttackSide();
	TestGhostMayStartApproach();
	TestGhostPace();
	TestGhostHeldAndFlank();
	TestGhostAmbushScore();
	TestHostageIsNear();
	TestGhostFirstTarget();
	TestNearHostageMayGo();
	TestHostageDash();
	TestGhostRouteSpotScore();
	TestGhostFrozen();
	TestGhostHostageHunt();		// P15cu.6b
	{
		int cp = 0, cf = 0;
		TF_Climb_SelfTest( cp, cf );		// P15ci.5d: the learning store and the high-ground decisions (client/tf_climb_selftest.cpp)
		g_passed += cp;
		g_failed += cf;
	}
	gEngfuncs.Con_Printf( "tf_bot_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Bot_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_bot_selftest", BotSelfTest_f );
}

#endif // TF_DEV_TESTS
