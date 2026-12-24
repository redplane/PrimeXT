/*
tf_zombie_server.cpp - Tactical Force P15ci.1: the server side of the Zombie game play (see tf_zombie_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "tf_zombie_server.h"
#include "tf_zombie_rules.h"
#include <string.h>
#include <stdio.h>

namespace tf_zombie_server
{
namespace
{
bool g_matchOn = false;
}

void BeginMap( const tf_game_mode::Resolution &res )
{
	g_matchOn = res.mode == tf_game_mode::Mode::Zombie;
	const char *map = STRING( gpGlobals->mapname );
	ALERT( at_console, "TFZOMBIE match=%s map=%s\n", g_matchOn ? "on" : "off", map );
}

bool MatchOn( void )
{
	return g_matchOn;
}

bool IsHuman( const CBasePlayer *pl )
{
	return g_matchOn && pl && (int)pl->m_tfTeam == tf_zombie_rules::kHumanTeam;
}

bool IsZombie( const CBasePlayer *pl )
{
	return g_matchOn && pl && (int)pl->m_tfTeam == tf_zombie_rules::kZombieTeam;
}

tf_teams::Team LookTeam( const CBasePlayer *pl )
{
	return ( g_matchOn && pl ) ? pl->m_tfLookTeam : tf_teams::Team::Unassigned;
}

const char *GameDescription( void )
{
	return "Tactical Force - Zombie";
}

bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l )
{
	if( !pl || !g_matchOn )
		return false;
	const tf_loadout_choice::Choice *shield = l.slot[(int)tf_loadout_choice::Slot::Primary];
	if( tf_zombie_rules::FilterHumanLoadout( l ) == 0 )
		return false;
	ALERT( at_console, "TFZOMBIE equip player=%d removed=%s\n", pl->entindex(), shield ? shield->classname : "" );
	return true;
}
}
