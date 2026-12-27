/*
tf_spectate_rules.cpp - Tactical Force P15ca.15: the pure rules of the spectator mode (see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_spectate_rules.h"
#include <string.h>
#include <ctype.h>

namespace tf_spectate_rules
{
namespace
{
bool EqualsNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
		if( tolower( (unsigned char)*a ) != tolower( (unsigned char)*b ))
			return false;
	return *a == *b;
}

// the scoreboard order: team, then index
bool Before( const Candidate &a, const Candidate &b )
{
	return a.team != b.team ? a.team < b.team : a.index < b.index;
}
}

Setting FromCvar( const char *value )
{
	if( !value )
		return Setting::TeamLocked;
	if( EqualsNoCase( value, "all" ))
		return Setting::InterTeamLocked;
	if( EqualsNoCase( value, "free" ))
		return Setting::FreeLook;
	return Setting::TeamLocked;
}

const char *CvarValue( Setting s )
{
	switch( s )
	{
	case Setting::InterTeamLocked: return "all";
	case Setting::FreeLook: return "free";
	default: return "team";
	}
}

// the OBS_* values of pm_defs.h (the server's static_assert keeps them in step)
int ObsMode( View v )
{
	switch( v )
	{
	case View::InEye: return 4;
	case View::Chase: return 2;
	case View::Roam: return 3;
	default: return 0;
	}
}

View FromObsMode( int obs )
{
	switch( obs )
	{
	case 4: return View::InEye;
	case 2: return View::Chase;
	case 3: return View::Roam;
	default: return View::DeathView;
	}
}

View NextView( Setting s, View v )
{
	switch( v )
	{
	case View::InEye: return View::Chase;
	case View::Chase: return s == Setting::FreeLook ? View::Roam : View::InEye;
	default: return View::InEye;	// Roam and DeathView
	}
}

bool Applies( tf_game_mode::Mode m )
{
	return m == tf_game_mode::Mode::BombDefuse || m == tf_game_mode::Mode::Elimination || m == tf_game_mode::Mode::HostageRescue || m == tf_game_mode::Mode::VipAssassination || m == tf_game_mode::Mode::Zombie;
}

bool StartDue( float now, float diedAt, float holdUntil )
{
	float at = diedAt + kStartDelay;
	if( holdUntil > at )
		at = holdUntil;
	return now >= at;
}

bool MayWatch( Setting s, int spectatorTeam, const Candidate &c )
{
	if( !c.alive )
		return false;
	if( s != Setting::TeamLocked )
		return true;
	return spectatorTeam == 0 || c.team == 0 || c.team == spectatorTeam;
}

int FirstTarget( Setting s, int spectatorTeam, const Candidate *c, int n )
{
	int best = 0;
	float bestDist = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		if( !MayWatch( s, spectatorTeam, c[i] ))
			continue;
		if( c[i].isKiller )
			return c[i].index;
		if( !best || c[i].distToBody < bestDist )
		{
			best = c[i].index;
			bestDist = c[i].distToBody;
		}
	}
	return best;
}

int NextTarget( Setting s, int spectatorTeam, const Candidate *c, int n, int current, int dir )
{
	// the allowed candidates in scoreboard order (insertion sort; n <= 32)
	const Candidate *ok[64];
	int count = 0;
	for( int i = 0; i < n && count < 64; i++ )
	{
		if( !MayWatch( s, spectatorTeam, c[i] ))
			continue;
		int j = count++;
		while( j > 0 && Before( c[i], *ok[j - 1] ))
		{
			ok[j] = ok[j - 1];
			j--;
		}
		ok[j] = &c[i];
	}
	if( !count )
		return 0;

	int at = -1;
	for( int i = 0; i < count; i++ )
		if( ok[i]->index == current )
			at = i;
	if( at < 0 )
	{
		// the current one is not allowed (dead, forbidden or none): the first one forward, the last one backward
		// (a dead current is still found in the full list, so the neighbour of its slot is taken)
		const Candidate *cur = nullptr;
		for( int i = 0; i < n; i++ )
			if( c[i].index == current )
				cur = &c[i];
		if( cur )
		{
			// the first allowed candidate after (dir > 0) or before (dir < 0) the current in the scoreboard order
			if( dir >= 0 )
			{
				for( int i = 0; i < count; i++ )
					if( Before( *cur, *ok[i] ))
						return ok[i]->index;
				return ok[0]->index;
			}
			for( int i = count - 1; i >= 0; i-- )
				if( Before( *ok[i], *cur ))
					return ok[i]->index;
			return ok[count - 1]->index;
		}
		return dir >= 0 ? ok[0]->index : ok[count - 1]->index;
	}
	const int step = dir >= 0 ? 1 : -1;
	return ok[( at + step + count ) % count]->index;
}

bool HideWatchedBody( bool watchesInEye, bool killcamActive )
{
	return watchesInEye && !killcamActive;	// a kill cam (personal or final) owns the picture: the watched slot is just another puppet
}

bool SwitchAfterDeath( float now, float targetDiedAt )
{
	return now >= targetDiedAt + kDeadTargetHold;
}
}
