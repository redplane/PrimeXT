/*
tf_survivor_rules.cpp - Tactical Force P15cr.4: the pure rules of the Survivor round (see tf_survivor_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_survivor_rules.h"
#include "tf_nemesis_rules.h"
#include <stdio.h>
#include <string.h>

namespace tf_survivor_rules
{
using tf_zombie_type::RoundKind;

int SurvivorCount( int living )
{
	return tf_zombie_rules::FirstZombieCount( living );
}

int PickSurvivors( const int *candidates, int n, int count, const int *previous, int nPrevious, const float *rolls, int *out )
{
	return tf_zombie_rules::PickFirstZombies( candidates, n, count, previous, nPrevious, rolls, out );
}

bool InfectsOnHit( RoundKind k, bool phaseLive, bool attackerZombie, bool targetLivingHuman )
{
	if( k == RoundKind::Survivor )
		return false;
	if( k == RoundKind::Nemesis )	// P15cs.1
		return tf_nemesis_rules::InfectsOnHit();
	return tf_zombie_rules::InfectsOnHit( phaseLive, attackerZombie, targetLivingHuman );
}

bool SidesMayHurt( RoundKind k, int attackerTeam, int victimTeam, bool self )
{
	if( k == RoundKind::Nemesis )	// P15cs.1
		return tf_nemesis_rules::SidesMayHurt( attackerTeam, victimTeam, self );
	if( k == RoundKind::Survivor && !self && attackerTeam == tf_zombie_rules::kZombieTeam && victimTeam == tf_zombie_rules::kHumanTeam )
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
		return Decision{ Winner::Rebel, Why::SurvivorsKilled };	// the Zombie side
	if( c.zombiesAlive <= 0 )
		return Decision{ Winner::SpecialForce, Why::ZombiesEliminated };	// the Human side
	if( clockExpired )
		return Decision{ Winner::SpecialForce, Why::TimeUp };	// a survivor is alive
	return Decision{ Winner::None, Why::None };
}

bool UnlimitedReserve( const char *physValue )
{
	return physValue && physValue[0] == '1' && physValue[1] == 0;
}

int KeptReserve( int current, int wanted, bool unlimited )
{
	return ( unlimited && wanted < current ) ? current : wanted;
}

int ReserveFloor( int fullLoad )
{
	return fullLoad > 1 ? fullLoad : 1;
}

int CentreText( int wirePhase, int left, RoundKind k, char *buf, int size )
{
	if( k == RoundKind::Survivor && wirePhase == 1 && left >= 1 && buf && size > 0 )
	{
		snprintf( buf, size, "Survivors are chosen in %d", left );
		buf[size - 1] = 0;
		return (int)strlen( buf );
	}
	if( k == RoundKind::Nemesis )	// P15cs.1
		return tf_nemesis_rules::CentreText( wirePhase, left, buf, size );
	return tf_zombie_rules::CentreText( wirePhase, left, buf, size );
}

const char *MixLine( bool mixMatch, int wirePhase, RoundKind k )
{
	return ( mixMatch && ( wirePhase == 1 || wirePhase == 2 )) ? tf_zombie_type::RoundAnnounce( k ) : nullptr;
}

const char *PickText( RoundKind k, bool isZombie, bool alive )
{
	if( k == RoundKind::Nemesis )	// P15cs.1
		return tf_nemesis_rules::PickText( isZombie, alive );
	if( k != RoundKind::Survivor || !alive )
		return nullptr;
	return isZombie ? "You are a ZOMBIE" : "You are a SURVIVOR";
}

const char *SideLabel( int team, RoundKind k )
{
	if( k == RoundKind::Nemesis )	// P15cs.1
		return tf_nemesis_rules::SideLabel( team );
	if( team == tf_zombie_rules::kZombieTeam )
		return "Zombie";
	if( team == tf_zombie_rules::kHumanTeam )
		return k == RoundKind::Survivor ? "Survivor" : "Human";
	return "";
}

const char *KillIcon( bool killerLivingZombie )
{
	return killerLivingZombie ? "zombie_infect" : nullptr;
}
}
