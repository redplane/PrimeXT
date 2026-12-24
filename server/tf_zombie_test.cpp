/*
tf_zombie_test.cpp - Tactical Force P15ci.1: tf_test_zombie (test build only)
  tf_test_zombie match: MatchOn, the resolution, the description and the published key agree with the map and tf_mode
  tf_test_zombie look:  every player is on the Human side (team 2) and wears the model and spawns on the spawn class of his look
Prints "TFZOMBIETEST ok|FAIL <what>" lines and a summary.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "tf_mode.h"
#include "tf_zombie_server.h"
#include "tf_zombie_rules.h"
#include "tf_teams.h"
#include "tf_handshake.h"
#include <string.h>

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "TFZOMBIETEST ok %s\n", name ); }
	else { g_failed++; ALERT( at_console, "TFZOMBIETEST FAIL %s\n", name ); }
}

void TestMatch( void )
{
	const bool mp = gpGlobals->deathmatch ? true : false;
	const char *map = STRING( gpGlobals->mapname );
	const char *setting = tf_mode::Setting();
	const tf_game_mode::Resolution res = tf_game_mode::Resolve( setting, map, mp );
	const bool wantOn = mp && tf_game_mode::IsZombieSetting( setting ) && tf_zombie_rules::MapAllowsZombie( map );
	ALERT( at_console, "TFZOMBIETEST state mp=%d setting=\"%s\" map=%s matchOn=%d mode=%s refused=%d spDowngraded=%d description=\"%s\"\n", mp ? 1 : 0, setting, map,
		tf_zombie_server::MatchOn() ? 1 : 0, tf_game_mode::Name( res.mode ), res.zombieRefused ? 1 : 0, res.spDowngraded ? 1 : 0, g_pGameRules->GetGameDescription());
	Check( tf_zombie_server::MatchOn() == wantOn, "MatchOn follows multiplayer, tf_mode zombie and the map prefix" );
	Check(( res.mode == tf_game_mode::Mode::Zombie ) == wantOn, "Resolve agrees with MatchOn" );
	Check( tf_mode::Active() && tf_mode::Active()->Kind() == res.mode, "the active mode is the resolved one" );
	Check( !strcmp( g_pGameRules->GetGameDescription(), wantOn ? "Tactical Force - Zombie" : tf_mode::Active()->GetGameDescription()), "GetGameDescription says Zombie only in a Zombie match" );
	Check( !strcmp( CVAR_GET_STRING( "sv_tf_zombie" ), wantOn ? "1" : "0" ), "sv_tf_zombie follows MatchOn" );
	Check( !strcmp( CVAR_GET_STRING( "sv_tf_gameplay" ), tf_handshake::GameplayName( tf_handshake::GameplayFor( tf_mode::Active()->Kind()))) && ( !wantOn || !strcmp( CVAR_GET_STRING( "sv_tf_gameplay" ), "Team rounds" )), "sv_tf_gameplay stays Team rounds in a Zombie match (an older menu still lists the server)" );
}

void TestLook( void )
{
	if( !tf_zombie_server::MatchOn())
	{
		Check( false, "look: not a Zombie match" );
		return;
	}
	int humans = 0, rebelLook = 0, sfLook = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->m_tfTeam == tf_teams::Team::Unassigned )
			continue;
		humans++;
		const tf_teams::Team look = tf_zombie_server::LookTeam( p );
		( look == tf_teams::Team::Rebel ? rebelLook : sfLook )++;
		const char *model = g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( p->edict()), "model" );
		const char *wantModel = look == tf_teams::Team::SpecialForce && tf_mode::SpecialForceModelInstalled() ? "sas" : "terror";
		CBaseEntity *spot = nullptr;
		const bool spotted = tf_mode::Active()->GetPlayerSpawnSpot( p, spot ) && spot;
		const char *wantClass = tf_teams::SpawnClass( look );
		ALERT( at_console, "TFZOMBIETEST player=%d name=%s team=%d side=%s look=%s model=%s spawn=%s\n", i, STRING( p->pev->netname ), (int)p->m_tfTeam, tf_zombie_rules::SideName( (int)p->m_tfTeam ),
			look == tf_teams::Team::Rebel ? "rebel" : "sf", model ? model : "", spotted ? STRING( spot->pev->classname ) : "none" );
		Check( tf_zombie_server::IsHuman( p ) && (int)p->m_tfTeam == tf_zombie_rules::kHumanTeam, "the player is on the Human side (team 2)" );
		Check( look != tf_teams::Team::Unassigned, "the player has a look" );
		Check( model && !strcmp( model, wantModel ), "the player wears the model of his look" );
		Check( spotted && !strcmp( STRING( spot->pev->classname ), wantClass ), "the spawn spot is of his look's class" );
		Check( !strcmp( p->m_szTeamName, "Human" ), "the team name is Human" );
	}
	ALERT( at_console, "TFZOMBIETEST looks humans=%d rebel-look=%d sf-look=%d\n", humans, rebelLook, sfLook );
}

void Cmd_TestZombie_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFZOMBIETEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "match";
	if( !strcmp( stage, "match" ))
		TestMatch();
	else if( !strcmp( stage, "look" ))
		TestLook();
	else
	{
		ALERT( at_console, "usage: tf_test_zombie <match|look>\n" );
		return;
	}
	ALERT( at_console, "tf_test_zombie: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Zombie_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_zombie", Cmd_TestZombie_f );
}
#endif // TF_DEV_TESTS
