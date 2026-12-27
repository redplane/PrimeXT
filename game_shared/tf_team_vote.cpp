/*
tf_team_vote.cpp - Tactical Force P15cn.1: see tf_team_vote.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_team_vote.h"
#include <utility>

namespace tf_team_vote
{
bool StageApplies( const tf_game_mode::Resolution &next )
{
	// every mode with Rebel / Special Force teams (bomb defuse, team rounds, hostage rescue, VIP, team deathmatch; Ghost is an overlay on them), except Zombie
	// (Human / Zombie on the same team numbers); not Classic and Free For All
	return tf_game_mode::HasTeams( next.mode ) && next.mode != tf_game_mode::Mode::Zombie;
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

bool Balanced( int rebels, int specialForce )
{
	const int d = rebels - specialForce;
	return d >= -1 && d <= 1;
}

bool Reserving( float sinceLevelStart )
{
	return sinceLevelStart < kReserveSeconds;
}

BotForce FromBotTeamArg( int teamArg )
{
	return teamArg == 1 ? BotForce::Rebel : ( teamArg == 2 ? BotForce::SpecialForce : BotForce::Any );
}

const char *WhyLogName( Why w )
{
	return w == Why::Voted ? "voted" : ( w == Why::Random ? "random" : "moved" );
}

const char *AssignWhy( Why w )
{
	return w == Why::Voted ? "vote" : ( w == Why::Random ? "vote-random" : "vote-moved" );
}

Decision Decide( const std::vector<Voter> &humans, int bots, BotForce force, unsigned seed )
{
	using tf_teams::Team;
	Decision d;
	int count[3] = { 0, 0, 0 };	// by Team value
	// 1 the voters on their pick
	for( const Voter &v : humans )
	{
		Placement p = { v.slot, v.userId, v.pick, Team::Unassigned, Why::Random, v.id };
		if( v.pick == Pick::Rebel || v.pick == Pick::SpecialForce )
		{
			p.team = v.pick == Pick::Rebel ? Team::Rebel : Team::SpecialForce;
			p.why = Why::Voted;
			count[(int)p.team]++;
		}
		d.humans.push_back( p );
	}
	// 2 the bots: the forced team, else one by one on the smaller team (what the bot quota does on the new map)
	for( int i = 0; i < bots; i++ )
	{
		const Team t = force == BotForce::Rebel ? Team::Rebel : ( force == BotForce::SpecialForce ? Team::SpecialForce : ( count[2] < count[1] ? Team::SpecialForce : Team::Rebel ));	// exactly tf_teams::AutoAssign (not linked into the menu DLL; the self-test compares them)
		count[(int)t]++;
		( t == Team::Rebel ? d.botsRebel : d.botsSf )++;
	}
	// 3 the humans with no vote: a seeded shuffle, each on the smaller team (a seeded coin on a tie)
	unsigned state = seed ? seed : 0x9e3779b9u;
	auto next = [&state]() { state = state * 1664525u + 1013904223u; return state >> 8; };
	std::vector<size_t> free;
	for( size_t i = 0; i < d.humans.size(); i++ )
		if( d.humans[i].team == Team::Unassigned )
			free.push_back( i );
	for( size_t i = 0; i + 1 < free.size(); i++ )
	{
		const size_t j = i + next() % ( free.size() - i );
		std::swap( free[i], free[j] );
	}
	for( size_t i : free )
	{
		Team t = count[1] < count[2] ? Team::Rebel : ( count[2] < count[1] ? Team::SpecialForce : ( ( next() & 1u ) ? Team::SpecialForce : Team::Rebel ));
		d.humans[i].team = t;
		d.humans[i].why = Why::Random;
		count[(int)t]++;
	}
	// 4 uneven: the latest voters of the bigger team move to the other team, one at a time
	while( !Balanced( count[1], count[2] ))
	{
		const Team big = count[1] > count[2] ? Team::Rebel : Team::SpecialForce;
		const Team small = big == Team::Rebel ? Team::SpecialForce : Team::Rebel;
		int best = -1;
		for( size_t i = 0; i < d.humans.size(); i++ )
		{
			const Placement &p = d.humans[i];
			if( p.team != big || p.why != Why::Voted )
				continue;
			if( best < 0 )
			{
				best = (int)i;
				continue;
			}
			const Voter &a = humans[best], &b = humans[i];
			if( b.order > a.order || ( b.order == a.order && b.slot > a.slot ))
				best = (int)i;
		}
		if( best < 0 )
		{
			d.unbalanced = true;
			break;
		}
		d.humans[best].team = small;
		d.humans[best].why = Why::Moved;
		count[(int)big]--;
		count[(int)small]++;
		d.moved++;
	}
	d.rebels = count[1];
	d.specialForce = count[2];
	return d;
}
bool ShouldNotify( const NotifyState &s, float now )
{
	return s.moved && !s.notified && s.human && s.hudReady && s.alive && s.aliveSince >= 0.0f && now - s.aliveSince >= kNotifyDelay;
}

std::string MovedText( tf_teams::Team to, bool ghost )
{
	const std::string label = TeamLabel( to, ghost );
	return label.empty() ? std::string() : "Teams were uneven: you were moved to " + label;
}
}
