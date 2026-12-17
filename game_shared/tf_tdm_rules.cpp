/*
tf_tdm_rules.cpp - Tactical Force P15s: the pure rules of the team deathmatch (see tf_tdm_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_tdm_rules.h"

namespace tf_tdm_rules
{
namespace
{
bool IsNan( float v ) { return v != v; }
}

float ClampTimeLimit( float minutes )
{
	if( IsNan( minutes ))
		return kDefaultTimeLimitMin;
	if( minutes < kMinTimeLimitMin )
		return kMinTimeLimitMin;
	if( minutes > kMaxTimeLimitMin )
		return kMaxTimeLimitMin;
	return minutes;
}

int ClampKillLimit( float value )
{
	if( IsNan( value ))
		return kDefaultKillLimit;
	if( value < (float)kMinKillLimit )
		return kMinKillLimit;
	if( value > (float)kMaxKillLimit )
		return kMaxKillLimit;
	return (int)value;
}

Team ScoreFor( Team killer, Team victim, bool selfOrWorld )
{
	if( selfOrWorld || killer == Team::Unassigned || victim == Team::Unassigned || killer == victim )
		return Team::Unassigned;
	return killer;
}

void AddKill( MatchScore &s, Team scorer )
{
	if( scorer == Team::Rebel )
		s.rebel++;
	else if( scorer == Team::SpecialForce )
		s.sf++;
	else
		return;
	if( s.firstKill == Team::Unassigned )
		s.firstKill = scorer;
}

namespace
{
Winner WinnerOf( Team t ) { return t == Team::Rebel ? Winner::Rebel : ( t == Team::SpecialForce ? Winner::SpecialForce : Winner::Draw ); }

// the higher score; equal: the first kill; neither: a draw. `byScore` / `byFirst` / `byNone` are the reasons
Decision Compare( const MatchScore &s, Why byScore, Why byFirst, Why byNone )
{
	if( s.rebel != s.sf )
		return Decision{ s.rebel > s.sf ? Winner::Rebel : Winner::SpecialForce, byScore };
	if( s.firstKill != Team::Unassigned )
		return Decision{ WinnerOf( s.firstKill ), byFirst };
	return Decision{ Winner::Draw, byNone };
}
}

Decision Decide( const MatchScore &s, int killLimit, bool clockExpired )
{
	if( s.rebel >= killLimit || s.sf >= killLimit )
		return Compare( s, Why::KillLimit, Why::KillLimit, Why::TimeDraw );
	if( clockExpired )
		return Compare( s, Why::TimeScore, Why::TimeFirstKill, Why::TimeDraw );
	return Decision{ Winner::None, Why::None };
}

const char *WhyName( Why w )
{
	switch( w )
	{
	case Why::KillLimit: return "kill-limit";
	case Why::TimeScore: return "time-score";
	case Why::TimeFirstKill: return "time-first-kill";
	case Why::TimeDraw: return "time-draw";
	case Why::None: break;
	}
	return "";
}

bool RespawnDue( float secondsDead )
{
	return !IsNan( secondsDead ) && secondsDead >= kRespawnDelay;
}

int RespawnCountdown( float secondsDead )
{
	if( IsNan( secondsDead ) || secondsDead < 0.0f )
		return (int)kRespawnDelay;
	const float left = kRespawnDelay - secondsDead;
	if( left <= 0.0f )
		return 0;
	int n = (int)left;
	if( (float)n < left )
		n++;
	return n > (int)kRespawnDelay ? (int)kRespawnDelay : n;
}

bool Protected( float secondsSinceSpawn, float protectSeconds )
{
	return !IsNan( secondsSinceSpawn ) && secondsSinceSpawn >= 0.0f && secondsSinceSpawn < protectSeconds;
}

Block DamageBlock( bool attackerIsPlayer, bool victimProtected, bool matchEnded )
{
	if( !attackerIsPlayer )
		return Block::None;
	if( matchEnded )
		return Block::MatchEnded;
	if( victimProtected )
		return Block::VictimProtected;
	return Block::None;
}

const char *BlockName( Block b )
{
	switch( b )
	{
	case Block::VictimProtected: return "victim-protected";
	case Block::MatchEnded: return "match-ended";
	case Block::None: break;
	}
	return "";
}

bool GlowColour( Team t, Rgb &out )
{
	if( t == Team::SpecialForce ) { out = Rgb{ 0, 70, 255 }; return true; }
	if( t == Team::Rebel ) { out = Rgb{ 220, 20, 20 }; return true; }
	return false;
}

bool HudColour( Team t, Rgb &out )
{
	if( t == Team::SpecialForce ) { out = Rgb{ 110, 165, 255 }; return true; }
	if( t == Team::Rebel ) { out = Rgb{ 255, 110, 90 }; return true; }
	return false;
}

bool HudColourForTeamName( const char *teamName, Rgb &out )
{
	return HudColour( tf_teams::FromDisplayName( teamName ), out );
}
}
