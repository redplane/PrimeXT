/*
tf_zombie_rules.cpp - Tactical Force P15ci.1: the pure rules of the Zombie game play (see tf_zombie_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_zombie_rules.h"
#include "tf_game_mode.h"
#include "tf_ghost_rules.h"

namespace tf_zombie_rules
{
bool MapAllowsZombie( const char *map )
{
	return tf_game_mode::MapAllowsZombie( map );
}

const char *SideName( int team )
{
	if( team == kZombieTeam )
		return "Zombie";
	if( team == kHumanTeam )
		return "Human";
	return "";
}

tf_round_rules::Decision DecideZombie( const ZombieCounts &c, bool clockExpired )
{
	using tf_round_rules::Decision;
	using tf_round_rules::Winner;
	using tf_round_rules::Why;
	if( c.humans <= 0 && !c.selected )
		return Decision{ Winner::None, Why::None };	// nobody on the Human side and nobody picked: no round to decide
	if( c.selected && c.humansAlive <= 0 )
		return Decision{ Winner::Rebel, Why::HumansInfected };	// the Zombie side
	if( c.selected && c.zombiesAlive <= 0 )
		return Decision{ Winner::SpecialForce, Why::ZombiesEliminated };	// the Human side
	if( clockExpired && c.humansAlive > 0 )
		return Decision{ Winner::SpecialForce, Why::TimeUp };
	if( clockExpired )
		return Decision{ Winner::Draw, Why::TimeUp };	// nobody was picked and no human is left alive (a fall, the world): the clock still ends the round, as a draw, so it never hangs
	return Decision{ Winner::None, Why::None };
}

int FilterHumanLoadout( tf_loadout_choice::Loadout &l )
{
	return tf_ghost_rules::FilterSpecialForceLoadout( l );	// the same rule: a shield Primary goes, every other slot stays (P15cg.4)
}
}
