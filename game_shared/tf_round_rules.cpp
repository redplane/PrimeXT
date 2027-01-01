/*
tf_round_rules.cpp - Tactical Force P15f: the pure rules of the bomb-defuse rounds (see tf_round_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_round_rules.h"
#include <stdlib.h>
#include <math.h>

namespace tf_round_rules
{
Decision Eliminated( const Counts &c, bool bombPlanted )
{
	// row 4: every Special Force dead, a Rebel alive or no Rebel at all (also with the bomb planted)
	if( c.sf > 0 && c.sfAlive <= 0 && c.sfDead > 0 && ( c.rebelsAlive > 0 || c.rebels == 0 ) )
		return { Winner::Rebel, Why::SfEliminated };
	if( !bombPlanted && c.rebels > 0 )
	{
		// row 5: every Rebel dead, a Special Force alive or no Special Force at all
		if( c.rebelsAlive <= 0 && c.rebelsDead > 0 && ( c.sfAlive > 0 || c.sf == 0 ) )
			return { Winner::SpecialForce, Why::RebelsEliminated };
		// row 6: both teams have players and everybody is dead
		if( c.sf > 0 && c.rebelsAlive <= 0 && c.sfAlive <= 0 && c.rebelsDead > 0 && c.sfDead > 0 )
			return { Winner::Draw, Why::AllDead };
	}
	return { Winner::None, Why::None };
}

Decision Decide( const Counts &c, const BombState &b, bool clockExpired, bool roundsWithOneTeam )
{
	const Decision none = { Winner::None, Why::None };
	const bool both = c.rebels > 0 && c.sf > 0;

	if( c.rebels + c.sf <= 0 )
		return none;	// nobody on a team: no round
	if( !roundsWithOneTeam && !both )
		return none;	// row 1: free play until both teams have a player

	if( b.exploded )
		return { Winner::Rebel, Why::TargetBombed };
	if( b.defused )
		return { Winner::SpecialForce, Why::BombDefused };

	// P15cl.1b / P15cl.1c: bomb planted, every Special Force dead and every Rebel dead too: the Rebels win (row 4 already covers a Rebel alive)
	if( b.planted && c.rebels > 0 && c.rebelsAlive <= 0 && c.sf > 0 && c.sfAlive <= 0 && c.sfDead > 0 )
		return { Winner::Rebel, Why::SfEliminated };

	const Decision e = Eliminated( c, b.planted );	// P15az.1: rows 4 to 6, shared with the team rounds of P15az.7
	if( e.winner != Winner::None )
		return e;

	if( clockExpired && !b.planted )
		return { Winner::SpecialForce, Why::TargetSaved };
	return none;
}

Decision DecideElimination( const Counts &c, bool clockExpired, bool roundsWithOneTeam )
{
	const Decision none = { Winner::None, Why::None };
	if( c.rebels + c.sf <= 0 )
		return none;	// nobody on a team: no round
	if( !roundsWithOneTeam && !( c.rebels > 0 && c.sf > 0 ))
		return none;
	const Decision e = Eliminated( c, false );
	if( e.winner != Winner::None )
		return e;
	if( clockExpired )
		return { Winner::Draw, Why::TimeUp };
	return none;
}

Decision DecideVip( const Counts &c, VipState v, bool clockExpired )
{
	if( c.rebels + c.sf <= 0 )
		return { Winner::None, Why::None };	// nobody on a team: no round
	if( v == VipState::Escaped )
		return { Winner::SpecialForce, Why::VipEscaped };
	if( v == VipState::Dead )
		return { Winner::Rebel, Why::VipAssassinated };
	const Decision e = Eliminated( c, false );
	if( e.winner != Winner::None )
		return e;
	if( clockExpired )
		return v == VipState::Alive ? Decision{ Winner::Rebel, Why::VipNotEscaped } : Decision{ Winner::Draw, Why::TimeUp };
	return { Winner::None, Why::None };
}

int HostageRescueTarget( int startCount )
{
	return startCount > 0 ? 1 : 0;
}

int HostageKillTarget( int startCount )
{
	return startCount > 0 ? startCount : 0;
}

Decision DecideHostage( const Counts &c, const HostageCounts &h, bool clockExpired, bool roundsWithOneTeam )
{
	if( c.rebels + c.sf <= 0 )
		return { Winner::None, Why::None };	// nobody on a team: no round
	if( !roundsWithOneTeam && ( c.rebels <= 0 || c.sf <= 0 ))
		return { Winner::None, Why::None };
	if( h.total <= 0 || h.target <= 0 )
		return DecideElimination( c, clockExpired, roundsWithOneTeam );	// H1: a map with no hostage is decided as an elimination round
	if( h.first == HostageFirst::Killed )
		return { Winner::Rebel, Why::HostagesKilled };	// C2: the target event happened first, so it is checked before the elimination rows
	if( h.first == HostageFirst::Rescued )
		return { Winner::SpecialForce, Why::HostagesRescued };
	const Decision e = Eliminated( c, false );
	if( e.winner != Winner::None )
		return e;
	if( clockExpired )
		return { Winner::Rebel, Why::HostagesNotRescued };	// the clock out before Special Force reached the rescue target
	return { Winner::None, Why::None };
}

const char *VipStateName( VipState v )
{
	switch( v )
	{
	case VipState::None: return "none";
	case VipState::Alive: return "alive";
	case VipState::Escaped: return "escaped";
	case VipState::Dead: return "dead";
	default: return "";
	}
}

bool CanLateSpawn( float secondsIntoLive )
{
	return secondsIntoLive < kLateSpawnWindow;
}

bool MaySpawnLate( bool spectatedSinceLive, bool modeAllowsLateSpawn )
{
	return !spectatedSinceLive && modeAllowsLateSpawn;
}

bool RestartForJoiner( const JoinFacts &f )
{
	return f.human && f.live && !CanLateSpawn( f.secondsIntoLive ) && f.humansInRound <= 1;
}

int PickC4Carrier( int rebelCount, unsigned seed )
{
	if( rebelCount <= 0 )
		return -1;
	return (int)( seed % (unsigned)rebelCount );
}

float RoundMinutes( float cvarMinutes, float modeDefaultMinutes )
{
	return ClampRoundTime( cvarMinutes == kRoundTimeAuto ? modeDefaultMinutes : cvarMinutes );
}

float ClampRoundTime( float minutes )
{
	if( minutes != minutes )
		return kDefaultRoundTimeMin;
	return minutes < 1.0f ? 1.0f : ( minutes > 9.0f ? 9.0f : minutes );
}

float ClampFreeze( float seconds )
{
	if( seconds != seconds )
		return kDefaultFreeze;
	return seconds < 0.0f ? 0.0f : ( seconds > 60.0f ? 60.0f : seconds );
}

int ClampMaxRounds( float value )
{
	if( value != value )
		return kDefaultMaxRounds;
	if( value < 0.0f )
		return 0;
	return value > 250.0f ? 250 : (int)value;
}

float ClampRestartDelay( float seconds )
{
	if( seconds != seconds )
		return kDefaultRestartDelay;
	return seconds < 1.0f ? 1.0f : ( seconds > 15.0f ? 15.0f : seconds );
}

bool MatchOver( int roundsPlayed, int maxRounds )
{
	return maxRounds > 0 && roundsPlayed >= maxRounds;
}

int FormatClock( float seconds, char *out, int size )
{
	if( !out || size < 7 )
		return 0;
	int total = 0;
	if( seconds == seconds && seconds > 0.0f )
		total = seconds > 5999.0f ? 5999 : (int)ceilf( seconds );
	const int m = total / 60, s = total % 60;
	int n = 0;
	if( m >= 10 )
		out[n++] = (char)( '0' + m / 10 );
	out[n++] = (char)( '0' + m % 10 );
	out[n++] = ':';
	out[n++] = (char)( '0' + s / 10 );
	out[n++] = (char)( '0' + s % 10 );
	out[n] = 0;
	return n;
}

int FormatClockPadded( float seconds, char *out, int size )
{
	if( !out || size < 6 )
		return 0;
	int total = 0;
	if( seconds == seconds && seconds > 0.0f )
		total = seconds > 5999.0f ? 5999 : (int)ceilf( seconds );
	const int m = total / 60, s = total % 60;
	out[0] = (char)( '0' + m / 10 );
	out[1] = (char)( '0' + m % 10 );
	out[2] = ':';
	out[3] = (char)( '0' + s / 10 );
	out[4] = (char)( '0' + s % 10 );
	out[5] = 0;
	return 5;
}

ClockKind ClockFor( int phase, int bombState )
{
	if( bombState == 1 )
		return ClockKind::Bomb;
	if( phase == (int)Phase::Live )
		return ClockKind::Round;
	if( phase == (int)Phase::Freeze )
		return ClockKind::Freeze;
	return ClockKind::Hidden;
}

float BombRemaining( float timer, float elapsed )
{
	if( !( timer > 0.0f ) || elapsed != elapsed )
		return 0.0f;
	const float left = timer - elapsed;
	return left < 0.0f ? 0.0f : ( left > timer ? timer : left );
}

float ClockSeconds( float phaseLeft, bool bombPlanted, float bombRemaining )
{
	return bombPlanted ? bombRemaining : phaseLeft;
}

const char *WhyName( Why w )
{
	switch( w )
	{
	case Why::TargetBombed: return "target-bombed";
	case Why::BombDefused: return "bomb-defused";
	case Why::SfEliminated: return "sf-eliminated";
	case Why::RebelsEliminated: return "rebels-eliminated";
	case Why::AllDead: return "all-dead";
	case Why::TargetSaved: return "target-saved";
	case Why::TimeUp: return "time-up";
	case Why::VipEscaped: return "vip-escaped";
	case Why::VipAssassinated: return "vip-assassinated";
	case Why::VipNotEscaped: return "vip-not-escaped";
	case Why::HumansInfected: return "humans-infected";
	case Why::ZombiesEliminated: return "zombies-eliminated";
	case Why::HostagesRescued: return "hostages-rescued";
	case Why::HostagesNotRescued: return "hostages-not-rescued";
	case Why::LastHostageKilled: return "last-hostage-killed";
	case Why::HostagesDead: return "hostages-dead";
	case Why::SurvivorsKilled: return "survivors-killed";
	case Why::HumansKilled: return "humans-killed";
	case Why::HostagesKilled: return "hostages-killed";
	default: return "";
	}
}

const char *WinnerName( Winner w )
{
	switch( w )
	{
	case Winner::Rebel: return "rebel";
	case Winner::SpecialForce: return "sf";
	case Winner::Draw: return "draw";
	case Winner::Player: return "player";
	default: return "none";
	}
}
// P15ax.3: best of N
int RoundTarget( const char *value, bool &valid )
{
	valid = false;
	if( value && value[0] )
	{
		char *end = nullptr;
		const double v = strtod( value, &end );
		if( end != value && *end == '\0' && ( v == 5.0 || v == 7.0 || v == 9.0 || v == 11.0 || v == 13.0 ))
		{
			valid = true;
			return (int)v;
		}
	}
	return kDefaultRoundTarget;
}

int WinsNeeded( int target )
{
	return target / 2 + 1;
}

MatchEnd CheckMatch( int rebelWins, int sfWins, int roundsPlayed, int target )
{
	const int need = WinsNeeded( target );
	if( rebelWins >= need )
		return { true, Winner::Rebel, MatchWhy::Majority };
	if( sfWins >= need )
		return { true, Winner::SpecialForce, MatchWhy::Majority };
	if( MatchOver( roundsPlayed, target ))
		return { true, rebelWins > sfWins ? Winner::Rebel : ( sfWins > rebelWins ? Winner::SpecialForce : Winner::Draw ), MatchWhy::Rounds };
	return { false, Winner::None, MatchWhy::None };
}

const char *MatchWhyName( MatchWhy w )
{
	switch( w )
	{
	case MatchWhy::Majority: return "majority";
	case MatchWhy::Rounds: return "rounds";
	default: return "";
	}
}
}
