/*
tf_team_vote.cpp - Tactical Force P15cn.1: see tf_team_vote.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_team_vote.h"

namespace tf_team_vote
{
bool StageApplies( const tf_game_mode::Resolution &next )
{
	using tf_game_mode::Mode;
	switch( next.mode )
	{
	case Mode::BombDefuse:
	case Mode::Elimination:
	case Mode::VipAssassination:
	case Mode::TeamDeathmatch:
		return true;
	default:
		return false;	// Classic, Free For All, Zombie
	}
}

const char *OptionLabel( Pick p, bool ghost )
{
	switch( p )
	{
	case Pick::Rebel: return ghost ? "Ghosts (Rebel)" : "Rebel";
	case Pick::SpecialForce: return "Special Force";
	case Pick::Random: return "Random";
	default: return "";
	}
}

const char *TeamLabel( tf_teams::Team t, bool ghost )
{
	switch( t )
	{
	case tf_teams::Team::Rebel: return ghost ? "Ghosts (Rebel)" : "Rebel";
	case tf_teams::Team::SpecialForce: return "Special Force";
	default: return "";
	}
}

bool IsTeamLabel( const std::string &s )
{
	return s == "Rebel" || s == "Ghosts (Rebel)" || s == "Special Force";
}

Pick PickFromOption( int option )
{
	return ( option >= 1 && option <= kOptions ) ? (Pick)option : Pick::None;
}

const char *PickLogName( Pick p )
{
	switch( p )
	{
	case Pick::Rebel: return "rebel";
	case Pick::SpecialForce: return "sf";
	case Pick::Random: return "random";
	default: return "none";
	}
}

bool IsVote( Pick p )
{
	return p == Pick::Rebel || p == Pick::SpecialForce;
}
}
