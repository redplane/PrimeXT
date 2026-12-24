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

int ClampHealth( int h )
{
	return h < 1 ? 1 : ( h > kMaxWireHealth ? kMaxWireHealth : h );
}

int StockHealthByte( int h )
{
	return h < 0 ? 0 : ( h > 255 ? 255 : h );
}

int HealStep( HealClock &c, float now, float lastHurt, bool still, int health, int maxHealth, const tf_zombie_class::HealRow &row )
{
	if( !( now == now ))	// NaN
		return 0;
	if( !still || health < 1 )
	{
		c.quietSince = -1.0f;
		c.lastTick = -1.0f;
		return 0;
	}
	if( c.quietSince < 0.0f )
		c.quietSince = now;
	if( lastHurt >= 0.0f && lastHurt > c.quietSince )	// hurt while still: the stretch starts again
	{
		c.quietSince = lastHurt;
		c.lastTick = -1.0f;
	}
	if( now - c.quietSince < row.delay )
		return 0;
	if( health >= maxHealth )
		return 0;
	if( c.lastTick >= 0.0f && now - c.lastTick < row.period )
		return 0;
	c.lastTick = now;
	const int room = maxHealth - health;
	return row.amount < room ? row.amount : room;
}

float MaxSpeedCvarRaise( bool matchOn, float current )
{
	if( !matchOn )
		return 0.0f;
	int n = 0;
	const tf_zombie_class::Def *t = tf_zombie_class::Table( n );
	float top = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		top = t[i].runSpeed > top ? t[i].runSpeed : top;
		top = t[i].skill.speed > top ? t[i].skill.speed : top;
	}
	return current >= top ? 0.0f : top;	// NaN compares false: too low
}
}
