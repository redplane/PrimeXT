/*
tf_handshake.cpp - Tactical Force P15ax.5: see tf_handshake.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_handshake.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <initializer_list>

namespace tf_handshake
{
const char *GameplayName( Gameplay g )
{
	switch( g )
	{
	case Gameplay::Deathmatch: return "Deathmatch";
	case Gameplay::BombDefuse: return "Bomb defuse";
	case Gameplay::TeamDeathmatch: return "Team Deathmatch";
	case Gameplay::FreeForAll: return "Free for all";
	case Gameplay::TeamRounds: return "Team rounds";
	}
	return "";
}

bool GameplayFromName( const char *name, Gameplay &out )
{
	if( !name )
		return false;
	for( Gameplay g : { Gameplay::Deathmatch, Gameplay::BombDefuse, Gameplay::TeamDeathmatch, Gameplay::FreeForAll, Gameplay::TeamRounds } )
		if( !strcmp( name, GameplayName( g )))
		{
			out = g;
			return true;
		}
	return false;
}

Gameplay GameplayFor( tf_game_mode::Mode m )
{
	switch( m )
	{
	case tf_game_mode::Mode::BombDefuse: return Gameplay::BombDefuse;
	case tf_game_mode::Mode::TeamDeathmatch: return Gameplay::TeamDeathmatch;
	case tf_game_mode::Mode::FreeForAll: return Gameplay::FreeForAll;
	case tf_game_mode::Mode::Elimination: return Gameplay::TeamRounds;
	case tf_game_mode::Mode::HostageRescue: return Gameplay::TeamRounds;	// P15cm.1: no new key, the menu needs no change
	case tf_game_mode::Mode::VipAssassination: return Gameplay::TeamRounds;	// P15ba.1
	case tf_game_mode::Mode::Zombie: return Gameplay::TeamRounds;	// P15ci.1: an older menu lists the server as team rounds; sv_tf_zombie says Zombie
	default: return Gameplay::Deathmatch;
	}
}

const char *DisplayName( const Answer &a )
{
	return a.ghost ? "Ghost" : ( a.zombie ? "Zombie" : GameplayName( a.gameplay ));
}

const char *DisplayLabel( const Answer &a )
{
	static char labels[(int)tf_zombie_type::ZombieType::Count][32];
	if( a.zombie && !a.ghost && a.zombieType >= 0 && a.zombieType < (int)tf_zombie_type::ZombieType::Count )
	{
		char *l = labels[a.zombieType];
		if( !l[0] )
			tf_zombie_type::DisplayLabel( (tf_zombie_type::ZombieType)a.zombieType, l, 32 );
		return l;
	}
	// P15cz.3: a Gun game Team Deathmatch / Free For All (not a Ghost or Zombie match, whatever the key says)
	if( !a.ghost && !a.zombie && a.deathmatchType == (int)tf_deathmatch_type::DeathmatchType::GunGame && ( a.gameplay == Gameplay::TeamDeathmatch || a.gameplay == Gameplay::FreeForAll ))
	{
		static char gun[2][1 + (int)tf_gungame_order::Order::Count][48];	// by game play, then no order key (an older server) or the order
		const int o = a.gungameOrder >= 0 && a.gungameOrder < (int)tf_gungame_order::Order::Count ? a.gungameOrder + 1 : 0;
		char *l = gun[a.gameplay == Gameplay::TeamDeathmatch ? 0 : 1][o];
		if( !l[0] )
		{
			if( o == 0 )
				tf_deathmatch_type::DisplayLabel( GameplayName( a.gameplay ), tf_deathmatch_type::DeathmatchType::GunGame, l, 48 );
			else
				snprintf( l, 48, "%s (Gun game, %s)", GameplayName( a.gameplay ), tf_gungame_order::Label( (tf_gungame_order::Order)( o - 1 )));
		}
		return l;
	}
	return DisplayName( a );
}

int TriesAllowed( bool knownAlive )
{
	return knownAlive ? kTriesKnownAlive : kTries;
}

double RetryDelay( int triesDone, bool knownAlive )
{
	return ( knownAlive && triesDone >= 2 ) ? kBackoffKnownAlive : 0.0;
}

bool InfoValue( const char *info, const char *key, char *out, int size )
{
	if( !info || !key || !out || size <= 0 )
		return false;
	const size_t klen = strlen( key );
	const char *p = info;
	while( *p == '\\' )
	{
		const char *k = p + 1;
		const char *kend = strchr( k, '\\' );
		if( !kend )
			return false;	// a key without a value
		const char *v = kend + 1;
		const char *vend = strchr( v, '\\' );
		const size_t vlen = vend ? (size_t)( vend - v ) : strlen( v );
		if( (size_t)( kend - k ) == klen && !strncmp( k, key, klen ))
		{
			if( (int)vlen >= size )
				return false;
			memcpy( out, v, vlen );
			out[vlen] = '\0';
			return true;
		}
		if( !vend )
			return false;
		p = vend;
	}
	return false;
}

namespace
{
bool HexId( const char *s )
{
	if( strlen( s ) != 16 )
		return false;
	for( ; *s; s++ )
		if( !(( *s >= '0' && *s <= '9' ) || ( *s >= 'a' && *s <= 'f' ) || ( *s >= 'A' && *s <= 'F' )))
			return false;
	return true;
}
}

bool ParseAnswer( const char *info, Answer &out )
{
	if( !info || info[0] != '\\' )
		return false;
	char fmt[16], ver[32], mn[32], bl[32], gp[48], id[32];
	if( !InfoValue( info, kFormatKey, fmt, sizeof( fmt )) || !InfoValue( info, kVersionKey, ver, sizeof( ver )) || !InfoValue( info, kMinKey, mn, sizeof( mn ))
		|| !InfoValue( info, kBelowKey, bl, sizeof( bl )) || !InfoValue( info, kGameplayKey, gp, sizeof( gp )) || !InfoValue( info, kIdKey, id, sizeof( id )))
		return false;
	if( atoi( fmt ) != kFormat || strcmp( fmt, "1" ) != 0 )
		return false;
	Answer a;
	memset( &a, 0, sizeof( a ));
	if( !tf_version::Parse( ver, a.version ) || !tf_version::Parse( mn, a.accepts.min ) || !tf_version::Parse( bl, a.accepts.below ))
		return false;
	if( tf_version::Compare( a.accepts.min, a.version ) > 0 || tf_version::Compare( a.version, a.accepts.below ) >= 0 )
		return false;
	if( !GameplayFromName( gp, a.gameplay ) || !HexId( id ))
		return false;
	char gh[8];
	a.ghost = InfoValue( info, kGhostKey, gh, sizeof( gh )) && !strcmp( gh, "1" );	// P15cf.2: optional
	char zm[8];
	a.zombie = InfoValue( info, kZombieKey, zm, sizeof( zm )) && !strcmp( zm, "1" );	// P15ci.1: optional
	char zt[16];
	tf_zombie_type::ZombieType zty;
	a.zombieType = a.zombie && InfoValue( info, kZombieTypeKey, zt, sizeof( zt )) && tf_zombie_type::FromWord( zt, zty ) ? (int)zty : -1;	// P15cr.5: optional
	char dm[16];
	tf_deathmatch_type::DeathmatchType dmt;
	a.deathmatchType = InfoValue( info, kDeathmatchTypeKey, dm, sizeof( dm )) && tf_deathmatch_type::FromWord( dm, dmt ) && dmt != tf_deathmatch_type::DeathmatchType::Random ? (int)dmt : -1;	// P15cz.3: optional; never "random" (the server publishes the resolved kind)
	char go[16];
	tf_gungame_order::Order gor;
	a.gungameOrder = a.deathmatchType == (int)tf_deathmatch_type::DeathmatchType::GunGame && InfoValue( info, kGunGameOrderKey, go, sizeof( go )) && tf_gungame_order::FromWord( go, gor ) ? (int)gor : -1;	// P15dc.2: optional, read only for a Gun game answer
	memcpy( a.id, id, 16 );
	a.id[16] = '\0';
	out = a;
	return true;
}

int FormatId( unsigned long long value, char *out, int size )
{
	if( !out || size < 17 )
		return 0;
	snprintf( out, size, "%016llx", value );
	return 16;
}

tf_version::Verdict CheckClient( const char *userinfoVersion, const tf_version::Range &r )
{
	return tf_version::Check( userinfoVersion, r );
}

int RefuseReason( tf_version::Verdict v, const char *clientVersion, const tf_version::Range &r, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = '\0';
	if( v == tf_version::Verdict::Accepted )
		return 0;
	char lo[24], hi[24], cv[24] = "";
	tf_version::Format( r.min, lo, sizeof( lo ));
	tf_version::Format( r.below, hi, sizeof( hi ));
	tf_version::Version c;
	if( clientVersion && tf_version::Parse( clientVersion, c ))
		tf_version::Format( c, cv, sizeof( cv ));
	int n;
	if( v == tf_version::Verdict::TooOld )
		n = snprintf( out, size, "Your Tactical Force %s is too old for this server (it accepts %s to below %s).", cv, lo, hi );
	else if( v == tf_version::Verdict::TooNew )
		n = snprintf( out, size, "Your Tactical Force %s is too new for this server (it accepts %s to below %s).", cv, lo, hi );
	else
		n = snprintf( out, size, "This server accepts Tactical Force %s to below %s; your game sent no Tactical Force version.", lo, hi );
	if( n < 0 || n >= size )
	{
		out[size - 1] = '\0';
		n = (int)strlen( out );
	}
	return n;
}
}
