/*
tf_team_choice_selftest.cpp - tf_team_choice_selftest console command (Tactical Force P15ca.16)
Compiled only when TF_DEV_TESTS is defined. Exercises game_shared/tf_team_choice.h and the team-aware bot quota removal.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_team_choice.h"
#include "bot/tf_bot_quota.h"
#include <string.h>

using namespace tf_team_choice;

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestNames( void )
{
	Check( !strcmp( Name( Choice::Auto ), "Auto" ) && !strcmp( Name( Choice::Rebel ), "Rebel" ) && !strcmp( Name( Choice::SpecialForce ), "Special Force" ), "Name: the three choices" );
	Check( !strcmp( LogName( Choice::Auto ), "auto" ) && !strcmp( LogName( Choice::Rebel ), "rebel" ) && !strcmp( LogName( Choice::SpecialForce ), "sf" ), "LogName: the three choices" );
	Check( !strcmp( UserInfoValue( Choice::Auto ), "0" ) && !strcmp( UserInfoValue( Choice::Rebel ), "1" ) && !strcmp( UserInfoValue( Choice::SpecialForce ), "2" ), "UserInfoValue: 0, 1, 2" );
	Check( !Name( Choice::Count )[0] && !LogName( Choice::Count )[0] && !UserInfoValue( Choice::Count )[0] && !Name( (Choice)200 )[0], "Name / LogName / UserInfoValue: out of range -> empty" );
}

void TestFromSaved( void )
{
	Choice c = Choice::Rebel;
	Check( FromSaved( "0", c ) && c == Choice::Auto, "FromSaved: 0 -> Auto" );
	Check( FromSaved( "1", c ) && c == Choice::Rebel, "FromSaved: 1 -> Rebel" );
	Check( FromSaved( "2", c ) && c == Choice::SpecialForce, "FromSaved: 2 -> Special Force" );
	Check( FromSaved( "auto", c ) && c == Choice::Auto, "FromSaved: auto" );
	Check( FromSaved( "REBEL", c ) && c == Choice::Rebel, "FromSaved: REBEL (any case)" );
	Check( FromSaved( "special force", c ) && c == Choice::SpecialForce, "FromSaved: special force (any case)" );
	c = Choice::Rebel;
	Check( !FromSaved( "3", c ) && c == Choice::Auto, "FromSaved: 3 -> false and Auto" );
	c = Choice::Rebel;
	Check( !FromSaved( "", c ) && c == Choice::Auto, "FromSaved: empty -> false and Auto" );
	c = Choice::Rebel;
	Check( !FromSaved( "junk", c ) && c == Choice::Auto, "FromSaved: junk -> false and Auto" );
	c = Choice::Rebel;
	Check( !FromSaved( "Rebel ", c ) && c == Choice::Auto, "FromSaved: trailing space -> false and Auto" );
	c = Choice::Rebel;
	Check( !FromSaved( nullptr, c ) && c == Choice::Auto, "FromSaved: null -> false and Auto" );
}

void TestFromUserInfo( void )
{
	Check( FromUserInfo( "1" ) == Choice::Rebel, "FromUserInfo: 1 -> Rebel" );
	Check( FromUserInfo( "2" ) == Choice::SpecialForce, "FromUserInfo: 2 -> Special Force" );
	bool autos = true;
	for( const char *s : { "0", "", "3", " 1", "1x", "12", "rebel", "-1" } )
		autos = autos && FromUserInfo( s ) == Choice::Auto;
	Check( autos && FromUserInfo( nullptr ) == Choice::Auto, "FromUserInfo: 0, empty, 3, ' 1', 1x, 12, rebel, -1, null -> Auto" );
}

void TestRows( void )
{
	using GP = tf_create_server::GamePlay;
	Check( RowActiveForCreate( GP::Default ) && RowActiveForCreate( GP::TeamDeathmatch ) && !RowActiveForCreate( GP::FreeForAll ), "RowActiveForCreate: Default and TDM active, FFA greyed" );
	using G = tf_handshake::Gameplay;
	bool ok = true;
	const G all[] = { G::Deathmatch, G::BombDefuse, G::TeamDeathmatch, G::FreeForAll, G::TeamRounds };
	for( G g : all )
	{
		const bool team = g == G::BombDefuse || g == G::TeamDeathmatch || g == G::TeamRounds;
		ok = ok && RowActiveForJoin( true, g ) == team && !RowActiveForJoin( false, g );
	}
	Check( ok, "RowActiveForJoin: answered team games active, Deathmatch / FFA / not answered greyed" );
}

void TestJoinAllowed( void )
{
	bool ok = true;
	for( int i = 0; i < 8; i++ )
	{
		const bool bot = ( i & 1 ) != 0, has = ( i & 2 ) != 0, dev = ( i & 4 ) != 0;
		ok = ok && JoinTeamAllowed( bot, has, dev ) == ( bot || !has || dev );
	}
	Check( ok, "JoinTeamAllowed: truth table" );
	Check( !JoinTeamAllowed( false, true, false ), "JoinTeamAllowed: a human on a team is refused" );
	Check( JoinTeamAllowed( false, false, false ) && JoinTeamAllowed( true, true, false ) && JoinTeamAllowed( false, true, true ), "JoinTeamAllowed: unassigned human, bot, dev override allowed" );
}

tf_bot::QuotaInput Q( int bots, int botsReb, int botsSf, int pReb, int pSf )
{
	tf_bot::QuotaInput in = {};
	in.quota = 0;
	in.mode = tf_bot::QuotaMode::Normal;
	in.humans = 1;
	in.bots = bots;
	in.maxPlayers = 16;
	in.botsRebel = botsReb;
	in.botsSf = botsSf;
	in.teams = true;
	in.multiplayerRules = true;
	in.playersRebel = pReb;
	in.playersSf = pSf;
	return in;
}

void TestQuotaTeams( void )
{
	Check( tf_bot::Decide( Q( 4, 2, 2, 3, 2 )).removeTeam == 1, "Quota: more Rebels (humans counted) -> removeTeam 1" );
	Check( tf_bot::Decide( Q( 4, 2, 2, 2, 3 )).removeTeam == 2, "Quota: more Special Force -> removeTeam 2" );
	Check( tf_bot::Decide( Q( 4, 3, 1, 2, 2 )).removeTeam == 1, "Quota: tie in players -> the bot-count rule (more Rebel bots)" );
	Check( tf_bot::Decide( Q( 4, 1, 3, 2, 2 )).removeTeam == 2, "Quota: tie in players -> the bot-count rule (more SF bots)" );
	Check( tf_bot::Decide( Q( 4, 2, 2, 2, 2 )).removeTeam == 0, "Quota: tie everywhere -> 0" );
	Check( tf_bot::Decide( Q( 4, 1, 3, 0, 0 )).removeTeam == 2 && tf_bot::Decide( Q( 4, 3, 1, 0, 0 )).removeTeam == 1, "Quota: both player counts 0 -> the old bot-count rule" );
	tf_bot::QuotaInput noTeams = Q( 4, 1, 3, 5, 0 );
	noTeams.teams = false;
	Check( tf_bot::Decide( noTeams ).removeTeam == 0, "Quota: no teams -> removeTeam 0" );
}

void TeamChoiceSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNames();
	TestFromSaved();
	TestFromUserInfo();
	TestRows();
	TestJoinAllowed();
	TestQuotaTeams();
	gEngfuncs.Con_Printf( "tf_team_choice_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_TeamChoice_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_team_choice_selftest", TeamChoiceSelfTest_f );
}

#endif // TF_DEV_TESTS
