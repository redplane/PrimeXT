/*
tf_team_choice.cpp - Tactical Force P15ca.16: see tf_team_choice.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_team_choice.h"
#include <string.h>

namespace tf_team_choice
{
namespace
{
const char *const kNames[] = { "Auto", "Rebel", "Special Force" };
const char *const kLogNames[] = { "auto", "rebel", "sf" };
const char *const kValues[] = { "0", "1", "2" };

bool Valid( Choice c ) { return (int)c >= 0 && (int)c < (int)Choice::Count; }

bool IEq( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
	{
		const char x = ( *a >= 'A' && *a <= 'Z' ) ? (char)( *a + 32 ) : *a;
		const char y = ( *b >= 'A' && *b <= 'Z' ) ? (char)( *b + 32 ) : *b;
		if( x != y )
			return false;
	}
	return *a == *b;
}
}

const char *Name( Choice c ) { return Valid( c ) ? kNames[(int)c] : ""; }
const char *LogName( Choice c ) { return Valid( c ) ? kLogNames[(int)c] : ""; }
const char *UserInfoValue( Choice c ) { return Valid( c ) ? kValues[(int)c] : ""; }

bool FromSaved( const char *s, Choice &out )
{
	out = Choice::Auto;
	if( !s )
		return false;
	for( int i = 0; i < (int)Choice::Count; i++ )
		if( !strcmp( s, kValues[i] ) || IEq( s, kNames[i] ))
		{
			out = (Choice)i;
			return true;
		}
	return false;
}

Choice FromUserInfo( const char *value )
{
	if( !value )
		return Choice::Auto;
	if( !strcmp( value, "1" ))
		return Choice::Rebel;
	if( !strcmp( value, "2" ))
		return Choice::SpecialForce;
	return Choice::Auto;
}

bool RowActiveForCreate( tf_create_server::GamePlay g )
{
	return g == tf_create_server::GamePlay::Default || g == tf_create_server::GamePlay::TeamDeathmatch || g == tf_create_server::GamePlay::Ghost || g == tf_create_server::GamePlay::Zombie;	// P15cf.2; P15ci.1: in a Zombie match the choice is the look (Rebel or Special Force)
}

bool RowActiveForJoin( bool answered, tf_handshake::Gameplay g )
{
	if( !answered )
		return false;
	return g == tf_handshake::Gameplay::BombDefuse || g == tf_handshake::Gameplay::TeamRounds || g == tf_handshake::Gameplay::TeamDeathmatch;
}

bool JoinTeamAllowed( bool isBot, bool hasTeam, bool devOverride )
{
	return isBot || !hasTeam || devOverride;
}
}
