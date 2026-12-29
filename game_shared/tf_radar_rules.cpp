/*
tf_radar_rules.cpp - Tactical Force P15by.1: the minimap radar rules (pure, no engine calls)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_radar_rules.h"

namespace tf_radar_rules
{
Policy PolicyFor( bool multiplayer, bool hasTeams, bool coop )
{
	Policy p = { false, false, false, false };
	if( !multiplayer )
	{
		p.monsters = true;
		return p;
	}
	p.teammates = hasTeams;
	p.heardEnemies = hasTeams;
	p.monsters = coop;
	if( !hasTeams && !coop )
	{
		p.heardEnemies = true;	// P15cd.4: Free For All and classic reveal a heard shooter too
		p.everyoneEnemy = true;
	}
	return p;
}

bool TracksLivingHumans( bool zombieMatch, bool receiverLivingNemesis, bool targetLivingHuman, bool targetIsReceiver )
{
	return zombieMatch && receiverLivingNemesis && targetLivingHuman && !targetIsReceiver;
}

bool MayHoldNemesisPosition( bool targetLivingNemesis, bool receiverLivingNemesis )
{
	return !targetLivingNemesis || receiverLivingNemesis;
}

bool IsHostageEntry( int flags )
{
	return ( flags & kFlagHostage ) != 0 && ( flags & kHostageEntryOtherBits ) == 0;
}

bool HostageShownTo( int radarTeam, int clientTeam, bool clientAlive, bool hostageRound )
{
	if( !hostageRound || !clientAlive )
		return false;
	if( radarTeam < 1 || radarTeam > 2 || clientTeam < 1 || clientTeam > 2 )
		return false;
	return radarTeam == clientTeam;
}

Relation RelationOf( int teamA, int teamB )
{
	if( teamA < 1 || teamA > 2 || teamB < 1 || teamB > 2 )
		return Relation::None;
	return teamA == teamB ? Relation::Teammate : Relation::Enemy;
}

Relation RelationIn( const Policy &p, int indexA, int teamA, int indexB, int teamB )
{
	if( p.everyoneEnemy )
	{
		if( indexA < 1 || indexA > kMaxPlayers || indexB < 1 || indexB > kMaxPlayers || indexA == indexB )
			return Relation::None;
		return Relation::Enemy;
	}
	return RelationOf( teamA, teamB );
}

float HearRangeUnits( float metres )
{
	return metres > 0.0f ? metres * kInchesPerMeter : 0.0f;
}

bool ShotIsHeard( bool suppressed ) { return !suppressed; }

bool FlashBlocksHearing( bool blind, bool deaf ) { return blind || deaf; }

const char *HearResultName( HearResult r )
{
	switch( r )
	{
	case HearResult::Heard: return "heard";
	case HearResult::Far: return "far";
	case HearResult::Flashed: return "flashed";
	case HearResult::Dead: return "dead";
	case HearResult::Teammate: return "teammate";
	case HearResult::Unassigned: return "unassigned";
	case HearResult::Suppressed: return "suppressed";
	case HearResult::Self: return "self";
	}
	return "?";
}

HearResult Hears( const Member &h, int shooter, int shooterTeam, const float shotPos[3], float rangeU, bool suppressed, bool everyoneEnemy )
{
	if( h.index == shooter )
		return HearResult::Self;
	if( !everyoneEnemy && RelationOf( h.team, shooterTeam ) == Relation::None )
		return HearResult::Unassigned;
	if( !h.alive )
		return HearResult::Dead;
	if( !everyoneEnemy && RelationOf( h.team, shooterTeam ) == Relation::Teammate )
		return HearResult::Teammate;
	if( !ShotIsHeard( suppressed ))
		return HearResult::Suppressed;
	const float dx = h.pos[0] - shotPos[0], dy = h.pos[1] - shotPos[1], dz = h.pos[2] - shotPos[2];
	if( !( rangeU > 0.0f ) || dx * dx + dy * dy + dz * dz > rangeU * rangeU )
		return HearResult::Far;
	if( h.flashed )
		return HearResult::Flashed;
	return HearResult::Heard;
}

const char *StateName( EnemyState s ) { return s == EnemyState::Heard ? "heard" : "hidden"; }

static bool ValidIndex( int i ) { return i >= 1 && i <= kMaxPlayers; }

void RevealBook::Reset()
{
	for( int h = 0; h <= kMaxPlayers; h++ )
		for( int s = 0; s <= kMaxPlayers; s++ )
		{
			Rec &r = m_heard[h][s];
			r.valid = false;
			r.time = 0.0f;
			r.pos[0] = r.pos[1] = r.pos[2] = 0.0f;
		}
}

void RevealBook::Forget( int player )
{
	if( !ValidIndex( player ))
		return;
	for( int i = 0; i <= kMaxPlayers; i++ )
	{
		m_heard[player][i].valid = false;
		m_heard[i][player].valid = false;
	}
}

int RevealBook::NoteShot( int shooter, int shooterTeam, const float pos[3], float now, const Member *members, int n, float rangeU, bool suppressed, HearResult *results, bool everyoneEnemy )
{
	int heard = 0;
	for( int i = 0; i < n; i++ )
	{
		const HearResult r = Hears( members[i], shooter, shooterTeam, pos, rangeU, suppressed, everyoneEnemy );
		if( results )
			results[i] = r;
		if( r != HearResult::Heard )
			continue;
		heard++;
		if( !ValidIndex( members[i].index ) || !ValidIndex( shooter ))
			continue;
		Rec &rec = m_heard[members[i].index][shooter];
		rec.valid = true;
		rec.time = now;
		rec.pos[0] = pos[0];
		rec.pos[1] = pos[1];
		rec.pos[2] = pos[2];
	}
	return heard;
}

EnemyState RevealBook::Classify( int hearer, int shooter, float now, float hold, float outPos[3] ) const
{
	if( !ValidIndex( hearer ) || !ValidIndex( shooter ) || !( hold > 0.0f ))
		return EnemyState::Hidden;
	const Rec &r = m_heard[hearer][shooter];
	if( !r.valid )
		return EnemyState::Hidden;
	const float age = now - r.time;
	if( age < 0.0f || age > hold )
		return EnemyState::Hidden;
	if( outPos )
	{
		outPos[0] = r.pos[0];
		outPos[1] = r.pos[1];
		outPos[2] = r.pos[2];
	}
	return EnemyState::Heard;
}

bool BotGetsShotNews( const Policy &policy, HearResult r )
{
	return policy.heardEnemies && r == HearResult::Heard;
}

int ShareShotNews( const Member *members, int n, const HearResult *results, const bool *isBot, bool *outTold )
{
	int told = 0;
	for( int i = 0; i < n; i++ )
	{
		outTold[i] = false;
		if( !isBot[i] || !members[i].alive )
			continue;
		if( results[i] == HearResult::Heard )
		{
			outTold[i] = true;
			told++;
			continue;
		}
		if( members[i].flashed )	// a flashed bot teammate is not told (A-FLASHEDMATE)
			continue;
		for( int j = 0; j < n; j++ )
		{
			if( j != i && isBot[j] && results[j] == HearResult::Heard && RelationOf( members[i].team, members[j].team ) == Relation::Teammate )
			{
				outTold[i] = true;
				told++;
				break;
			}
		}
	}
	return told;
}
}
