/*
tf_zombie_type_server.cpp - Tactical Force P15cr.4: the type of the Zombie match on the server (see tf_zombie_type_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_zombie_type_server.h"

namespace tf_zombie_type_server
{
namespace
{
cvar_t tf_zombie_type_cvar = { "tf_zombie_type", "classic", FCVAR_SERVER };	// classic | survivor | nemesis | mix
cvar_t tf_zombie_type_vote_cvar = { "tf_zombie_type_vote", "", FCVAR_UNLOGGED };	// internal: the vote's type for the next map only (cleared at once)
tf_zombie_type::ZombieType g_type = tf_zombie_type::kDefaultType;
bool g_match = false;
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_zombie_type_cvar );
	CVAR_REGISTER( &tf_zombie_type_vote_cvar );
}

void BeginMap( bool zombieMatch )
{
	g_match = zombieMatch;
	g_type = tf_zombie_type::kDefaultType;
	const char *voteText = tf_zombie_type_vote_cvar.string ? tf_zombie_type_vote_cvar.string : "";
	const char *hostText = tf_zombie_type_cvar.string ? tf_zombie_type_cvar.string : "";
	const char *why = "host";
	tf_zombie_type::ZombieType t = tf_zombie_type::kDefaultType;
	if( *voteText && tf_zombie_type::FromWord( voteText, t ))
	{
		why = "voted";
	}
	else
	{
		if( !tf_zombie_type::FromWord( hostText, t ))
			why = "bad-host";
	}
	if( *voteText )
		CVAR_SET_STRING( kVoteCvar, "" );	// a one-shot: the next map uses the host's setting again
	if( zombieMatch )
		g_type = t;
	if( !strcmp( why, "bad-host" ))
		ALERT( at_console, "TFZOMBIE type-bad value=\"%s\"\n", hostText );
	ALERT( at_console, "TFZOMBIE type=%s why=%s match=%s\n", tf_zombie_type::Word( zombieMatch ? t : tf_zombie_type::kDefaultType ), why, zombieMatch ? "on" : "off" );
}

tf_zombie_type::ZombieType MatchType( void )
{
	return g_match ? g_type : tf_zombie_type::kDefaultType;
}

tf_zombie_type::RoundKind NextRoundKind( int round )
{
	const tf_zombie_type::ZombieType t = MatchType();
	const float roll = t == tf_zombie_type::ZombieType::Mix ? RANDOM_FLOAT( 0.0f, 1.0f ) : 0.0f;
	const tf_zombie_type::RoundKind k = tf_zombie_type::RoundKindFor( t, roll );
	ALERT( at_console, "TFZOMBIE round-kind round=%d kind=%s type=%s\n", round, tf_zombie_type::RoundKindWord( k ), tf_zombie_type::Word( t ));
	return k;
}
}
