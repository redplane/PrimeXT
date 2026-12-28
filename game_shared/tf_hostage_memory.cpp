/*
tf_hostage_memory.cpp - Tactical Force P15cm.4: what the hostages of a map remember (see tf_hostage_memory.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_memory.h"
#include <math.h>
#include <string.h>
#include <ctype.h>

namespace tf_hostage_memory
{
namespace
{
bool EqualNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
		if( tolower( (unsigned char)*a ) != tolower( (unsigned char)*b ))
			return false;
	return *a == *b;
}

void CopyCut( char *dst, int size, const char *src )
{
	memset( dst, 0, size );
	if( !src )
		return;
	for( int i = 0; src[i] && i < size - 1; i++ )
		dst[i] = src[i];
}
}

bool IsRealAuthId( const char *authId )
{
	if( !authId || !authId[0] )
		return false;
	static const char *const fake[] = { "BOT", "ID_BOT", "ID_LOOPBACK", "ID_LAN", "ID_", "STEAM_ID_LAN", "VALVE_ID_LAN", "STEAM_ID_LOOPBACK", "VALVE_ID_LOOPBACK", "STEAM_ID_PENDING", "UNKNOWN", "HLTV" };
	for( const char *f : fake )
		if( EqualNoCase( authId, f ))
			return false;
	return true;
}

PlayerKey MakeKey( const char *name, const char *authId )
{
	PlayerKey k;
	CopyCut( k.name, sizeof( k.name ), name );
	CopyCut( k.id, sizeof( k.id ), IsRealAuthId( authId ) ? authId : "" );
	return k;
}

int PickBackSpot( const BackSpot *cand, int n, const float ( *others )[2], int nOthers )
{
	int best = -1;
	float bestD = -1.0f;
	for( int i = 0; cand && i < n; i++ )
	{
		if( !cand[i].clear )
			continue;
		float d = 1e9f;
		for( int k = 0; others && k < nOthers; k++ )
		{
			const float dx = cand[i].x - others[k][0], dy = cand[i].y - others[k][1];
			const float dk = sqrtf( dx * dx + dy * dy );
			if( dk < d )
				d = dk;
		}
		if( d >= kBackAwayApart )
			return i;
		if( d > bestD )
		{
			bestD = d;
			best = i;
		}
	}
	return best;
}

bool BackAwayGivesUp( int tries )
{
	return tries >= kBackAwayMaxTries;
}

bool SameKey( const PlayerKey &a, const PlayerKey &b )
{
	if( a.id[0] && b.id[0] )
		return !strcmp( a.id, b.id );
	return a.name[0] && !strcmp( a.name, b.name );
}

void Clear( MapMemory &m )
{
	memset( &m, 0, sizeof( m ));
}

bool IsSfKiller( const MapMemory &m, const PlayerKey &k )
{
	for( int i = 0; i < m.nSfKillers; i++ )
		if( SameKey( m.sfKillers[i], k ))
			return true;
	return false;
}

void NoteHostageDeath( MapMemory &m, const PlayerKey *killer, bool killerIsSf, bool wasFollowing )
{
	if( wasFollowing )
		m.followingDeaths++;
	if( killer && killerIsSf && !IsSfKiller( m, *killer ) && m.nSfKillers < kMaxKillers )
		m.sfKillers[m.nSfKillers++] = *killer;
}

const char *ReasonName( Reason r )
{
	switch( r )
	{
	case Reason::RebelKilledHeld: return "rebel-killed-held";
	case Reason::SfKilledHostage: return "sf-killed-hostage";
	case Reason::LostWhileLeading: return "lost-while-leading";
	default: return "";
	}
}

int PunishmentsFor( const DeathFacts &f, int outPlayer[2], Reason outWhy[2] )
{
	using tf_round_rules::HostageKiller;
	int n = 0;
	const bool player = f.killerIsPlayer && f.killer > 0;
	if( player )
	{
		const HostageKiller team = tf_hostage_rules::KillerOf( f.killerTeam );
		if( team == HostageKiller::Rebel && !tf_hostage_control::BeingRescued( f.control ))
		{
			outPlayer[n] = f.killer;
			outWhy[n++] = Reason::RebelKilledHeld;
		}
		else if( team == HostageKiller::SpecialForce )
		{
			outPlayer[n] = f.killer;
			outWhy[n++] = Reason::SfKilledHostage;
		}
	}
	if( f.control == tf_hostage_control::Control::LedBySf && f.leader > 0 && !( n > 0 && outPlayer[0] == f.leader ))
	{
		outPlayer[n] = f.leader;
		outWhy[n++] = Reason::LostWhileLeading;
	}
	return n;
}

void Punish( MapMemory &m, const PlayerKey &k, Reason r )
{
	if( IsPenalised( m, k ) || m.nPenalised >= kMaxPenalised )
		return;
	m.penalised[m.nPenalised] = k;
	m.why[m.nPenalised] = r;
	m.nPenalised++;
}

bool IsPenalised( const MapMemory &m, const PlayerKey &k )
{
	for( int i = 0; i < m.nPenalised; i++ )
		if( SameKey( m.penalised[i], k ))
			return true;
	return false;
}

int TakePenalised( MapMemory &m, PlayerKey *out, Reason *why, int cap )
{
	int n = 0;
	for( int i = 0; i < m.nPenalised; i++ )
		if( out && n < cap )
		{
			out[n] = m.penalised[i];
			if( why )
				why[n] = m.why[i];
			n++;
		}
	memset( m.penalised, 0, sizeof( m.penalised ));
	memset( m.why, 0, sizeof( m.why ));
	m.nPenalised = 0;
	return n;
}

float ObeyChance( tf_hostage_rules::Trait t, int followingDeaths )
{
	const float d = followingDeaths < 0 ? 0.0f : (float)followingDeaths;
	float v;
	switch( t )
	{
	case tf_hostage_rules::Trait::Neutral:
		v = tf_hostage_rules::kNeutralObey - kDropPerDeath * d;
		return v < kNeutralFloor ? kNeutralFloor : v;
	case tf_hostage_rules::Trait::Brave:
		v = tf_hostage_rules::kBraveObey - kDropPerDeath * d;
		return v < kBraveFloor ? kBraveFloor : v;
	default:
		return 0.0f;	// a coward never obeys a call from afar; the drop does not touch it
	}
}

bool RollRefuses( float roll ) { return roll < kRefuseChance; }

void PenaltyLoadout( tf_loadout_choice::Loadout &l )
{
	using namespace tf_loadout_choice;
	l.slot[(int)Slot::Primary] = nullptr;
	l.count[(int)Slot::Primary] = 0;
	l.slot[(int)Slot::Explosive] = nullptr;
	l.count[(int)Slot::Explosive] = 0;
	l.slot[(int)Slot::Flash] = nullptr;
	l.count[(int)Slot::Flash] = 0;
	if( !l.slot[(int)Slot::Secondary] )
	{
		l.slot[(int)Slot::Secondary] = FindByClassname( kPenaltySecondary );
		l.count[(int)Slot::Secondary] = l.slot[(int)Slot::Secondary] ? 1 : 0;
	}
	if( FillDefaultMelee( l ))
		l.count[(int)Slot::Melee] = 1;
}
}
