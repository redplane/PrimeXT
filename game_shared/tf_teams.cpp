/*
tf_teams.cpp - Tactical Force P15c: the player teams of bomb defuse (see tf_teams.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_teams.h"
#include <string.h>
#include <ctype.h>

namespace tf_teams
{
const char *DisplayName( Team t )
{
	switch( t )
	{
	case Team::Rebel: return "Rebel";
	case Team::SpecialForce: return "Special Force";
	default: return "";
	}
}

const char *ModelKey( Team t )
{
	switch( t )
	{
	case Team::Rebel: return "terror";
	case Team::SpecialForce: return "sas";
	default: return nullptr;
	}
}

const char *ModelPath( Team t )
{
	switch( t )
	{
	case Team::Rebel: return "models/player/terror/terror.mdl";
	case Team::SpecialForce: return "models/player/sas/sas.mdl";
	default: return nullptr;
	}
}

const char *SpawnClass( Team t )
{
	switch( t )
	{
	case Team::Rebel: return "info_player_deathmatch";
	case Team::SpecialForce: return "info_player_start";
	default: return nullptr;
	}
}

Team FromInt( int value )
{
	if( value == (int)Team::Rebel ) return Team::Rebel;
	if( value == (int)Team::SpecialForce ) return Team::SpecialForce;
	return Team::Unassigned;
}

static bool EqualsNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
		if( tolower( (unsigned char)*a ) != tolower( (unsigned char)*b ))
			return false;
	return *a == *b;
}

Team FromDisplayName( const char *name )
{
	if( !name )
		return Team::Unassigned;
	if( EqualsNoCase( name, "Rebel" )) return Team::Rebel;
	if( EqualsNoCase( name, "Special Force" )) return Team::SpecialForce;
	// P15ci.1: the two sides of a Zombie match ride on the same two team numbers (Zombie = Rebel slot, Human = Special Force slot), so every reader keyed on the name keeps working
	if( EqualsNoCase( name, "Zombie" )) return Team::Rebel;
	if( EqualsNoCase( name, "Human" )) return Team::SpecialForce;
	return Team::Unassigned;
}

Team AutoAssign( int rebels, int specialForce )
{
	if( rebels < 0 ) rebels = 0;
	if( specialForce < 0 ) specialForce = 0;
	return specialForce < rebels ? Team::SpecialForce : Team::Rebel;
}

bool FromJoinArg( const char *arg, Team &out, bool &autoPick )
{
	if( !arg )
		return false;
	while( *arg == ' ' || *arg == '\t' ) arg++;
	if( arg[0] < '0' || arg[0] > '2' )
		return false;
	for( const char *p = arg + 1; *p; p++ )
		if( *p != ' ' && *p != '\t' )
			return false;
	autoPick = arg[0] == '0';
	if( !autoPick )
		out = arg[0] == '1' ? Team::Rebel : Team::SpecialForce;
	return true;
}

bool SameTeam( Team a, Team b )
{
	return a != Team::Unassigned && a == b;
}

bool CanDamage( Team attacker, Team victim, bool friendlyFire, bool selfOrWorld )
{
	if( selfOrWorld || friendlyFire )
		return true;
	return !SameTeam( attacker, victim );
}

bool ShowTeamRow( bool bombDefuse, const char *teamName, int players )
{
	if( bombDefuse && FromDisplayName( teamName ) != Team::Unassigned )
		return true;
	return players > 0;
}

bool CanCarryC4( Team t )
{
	return t == Team::Rebel;
}

}
