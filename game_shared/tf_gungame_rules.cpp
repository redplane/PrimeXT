/*
tf_gungame_rules.cpp - Tactical Force P15cz.1: the pure rules of the Gun game (see tf_gungame_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_gungame_rules.h"
#include <string.h>
#include <initializer_list>

namespace tf_gungame_rules
{
using tf_weapon_registry::WeaponClass;

bool PoolClass( WeaponClass c )
{
	return c == WeaponClass::Pistol || c == WeaponClass::Shotgun || c == WeaponClass::Rifle || c == WeaponClass::MarksmanRifle || c == WeaponClass::SniperRifle
		|| c == WeaponClass::SubmachineGun;
}

bool PickupRefused( const char *what )
{
	if( !what )
		return false;
	return !strcmp( what, "weaponbox" ) || !strcmp( what, "armoury_entity" ) || !strncmp( what, "weapon_", 7 ) || !strcmp( what, "item_kevlar" )
		|| !strcmp( what, "item_assaultsuit" ) || !strcmp( what, "item_battery" );
}

bool PoolSlot( tf_loadout_choice::Slot s )
{
	return s == tf_loadout_choice::Slot::Primary || s == tf_loadout_choice::Slot::Secondary;
}

int BuildPool( int *outWeaponIds, int max )
{
	int n = 0;
	for( int i = 0; i < tf_loadout_choice::Count() && n < max; i++ )
	{
		const tf_loadout_choice::Choice &c = tf_loadout_choice::At( i );
		if( !PoolSlot( c.slot ))
			continue;
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( c.classname );
		if( !e || !PoolClass( e->weaponClass ))
			continue;
		if( outWeaponIds )
			outWeaponIds[n] = e->weaponId;
		n++;
	}
	return n;
}

int Draw( const int *poolIds, int n, int lastId, float roll, bool &repeatForced )
{
	repeatForced = false;
	if( !poolIds || n <= 0 )
		return -1;
	if( !( roll >= 0.0f ))	// negative and NaN
		roll = 0.0f;
	if( roll >= 1.0f )
		roll = 0.999999f;
	int lastAt = -1;
	for( int i = 0; i < n; i++ )
		if( poolIds[i] == lastId )
		{
			lastAt = i;
			break;
		}
	if( lastAt < 0 )
	{
		int k = (int)( roll * (float)n );
		return poolIds[k >= n ? n - 1 : k];
	}
	if( n == 1 )
	{
		repeatForced = true;
		return poolIds[0];
	}
	int k = (int)( roll * (float)( n - 1 ));
	if( k >= n - 1 )
		k = n - 2;
	return poolIds[k >= lastAt ? k + 1 : k];
}

int KnifeStageScore( int limit )
{
	return ( limit < 2 ? 2 : limit ) - 1;
}

bool InKnifeStage( int score, int limit )
{
	return score >= KnifeStageScore( limit );
}

const char *KillWhyName( KillWhy w )
{
	switch( w )
	{
	case KillWhy::Counted: return "counted";
	case KillWhy::NotLive: return "not-live";
	case KillWhy::SelfOrWorld: return "self-or-world";
	case KillWhy::TeamKill: return "team-kill";
	case KillWhy::Unassigned: return "unassigned";
	case KillWhy::NotKnifeAtStage: return "not-knife-at-stage";
	default: return "";
	}
}

KillVerdict Judge( const KillIn &in )
{
	KillVerdict v = { false, false, false, false, KillWhy::Counted };
	if( !in.live ) { v.why = KillWhy::NotLive; return v; }
	if( !in.killerIsOtherPlayer ) { v.why = KillWhy::SelfOrWorld; return v; }
	if( in.teamKill ) { v.why = KillWhy::TeamKill; return v; }
	if( !in.scorerAssigned ) { v.why = KillWhy::Unassigned; return v; }
	const int limit = in.limit < 2 ? 2 : in.limit;
	if( in.scoreBefore >= limit - 1 && !in.knifeKill ) { v.why = KillWhy::NotKnifeAtStage; return v; }
	const int after = in.scoreBefore + 1;
	v.counts = true;
	v.wins = after >= limit;
	v.entersKnifeStage = !v.wins && after == limit - 1;
	v.reroll = !v.wins && !v.entersKnifeStage;
	return v;
}

static int Format( const char *prefix, const char *name, const char *suffix, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = 0;
	if( !name || !*name )
		return 0;
	int n = 0;
	for( const char *part : { prefix, name, suffix } )
		for( const char *c = part; *c && n < size - 1; c++ )
			out[n++] = *c;
	out[n] = 0;
	return n;
}

int RollText( const char *displayName, char *out, int size ) { return Format( "New weapon: ", displayName, "", out, size ); }

const char *KnifeText( void ) { return "Knife only: one kill to win"; }

int KnifeNote( const char *subject, char *out, int size ) { return Format( "", subject, " is on the knife", out, size ); }
}
