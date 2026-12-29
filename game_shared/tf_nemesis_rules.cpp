/*
tf_nemesis_rules.cpp - Tactical Force P15cs.1: the pure rules of the Nemesis round (see tf_nemesis_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nemesis_rules.h"
#include <stdio.h>
#include <string.h>

namespace tf_nemesis_rules
{
int NemesisCount( int living )
{
	return tf_zombie_rules::FirstZombieCount( living );
}

int PickNemeses( const int *candidates, int n, int count, const int *previous, int nPrevious, const float *rolls, int *out )
{
	return tf_zombie_rules::PickFirstZombies( candidates, n, count, previous, nPrevious, rolls, out );
}

bool InfectsOnHit( void )
{
	return false;
}

bool SidesMayHurt( int attackerTeam, int victimTeam, bool self )
{
	if( !self && attackerTeam == tf_zombie_rules::kZombieTeam && victimTeam == tf_zombie_rules::kHumanTeam )
		return true;
	return tf_zombie_rules::SidesMayHurt( attackerTeam, victimTeam, self );
}

tf_round_rules::Decision Decide( const tf_zombie_rules::ZombieCounts &c, bool clockExpired )
{
	using tf_round_rules::Decision;
	using tf_round_rules::Winner;
	using tf_round_rules::Why;
	if( !c.selected )
		return tf_zombie_rules::DecideZombie( c, clockExpired );	// before the pick: the Classic rows
	if( c.humansAlive <= 0 )
		return Decision{ Winner::Rebel, Why::HumansKilled };	// the Zombie side
	if( c.zombiesAlive <= 0 )
		return Decision{ Winner::SpecialForce, Why::ZombiesEliminated };	// the Human side
	if( clockExpired )
		return Decision{ Winner::SpecialForce, Why::TimeUp };	// a human is alive
	return Decision{ Winner::None, Why::None };
}

int CentreText( int wirePhase, int left, char *buf, int size )
{
	if( wirePhase == 1 && left >= 1 && buf && size > 0 )
	{
		snprintf( buf, size, "Nemesis appears in %d", left );
		buf[size - 1] = 0;
		return (int)strlen( buf );
	}
	return tf_zombie_rules::CentreText( wirePhase, left, buf, size );
}

const char *PickText( bool isZombie, bool alive )
{
	if( !alive )
		return nullptr;
	return isZombie ? "You are the NEMESIS" : "The Nemesis has appeared";
}

const char *SideLabel( int team )
{
	if( team == tf_zombie_rules::kZombieTeam )
		return "Nemesis";
	if( team == tf_zombie_rules::kHumanTeam )
		return "Human";
	return "";
}

int TagName( const char *name, bool nemesis, char *out, int size )
{
	if( !out || size < 1 )
		return 0;
	out[0] = 0;
	if( !name )
		name = "";
	if( nemesis )
		snprintf( out, size, "Nemesis %s", name );
	else
		snprintf( out, size, "%s", name );
	out[size - 1] = 0;
	return (int)strlen( out );
}
}
