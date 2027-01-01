/*
tf_handshake_server.cpp - Tactical Force P15ax.5: see tf_handshake_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_handshake_server.h"
#include "tf_handshake.h"
#include "tf_build.h"
#include "tf_zombie_type_server.h"
#include "tf_gungame_server.h"
#include <string.h>
#include <stdio.h>

namespace tf_handshake_server
{
namespace
{
cvar_t g_format = { "sv_tf_handshake", "1", FCVAR_SERVER | FCVAR_UNLOGGED };
cvar_t g_version = { "sv_tf_version", "1.1.0", FCVAR_SERVER | FCVAR_UNLOGGED };
cvar_t g_min = { "sv_tf_client_min", "1.1.0", FCVAR_SERVER | FCVAR_UNLOGGED };
cvar_t g_below = { "sv_tf_client_below", "2.0.0", FCVAR_SERVER | FCVAR_UNLOGGED };
cvar_t g_gameplay = { "sv_tf_gameplay", "Deathmatch", FCVAR_SERVER | FCVAR_UNLOGGED };
cvar_t g_ghost = { "sv_tf_ghost", "0", FCVAR_SERVER | FCVAR_UNLOGGED };	// P15cf.2: optional, "1" in a Ghost match
cvar_t g_zombie = { "sv_tf_zombie", "0", FCVAR_SERVER | FCVAR_UNLOGGED };	// P15ci.1: optional, "1" in a Zombie match
cvar_t g_zombieType = { "sv_tf_zombie_type", "", FCVAR_SERVER | FCVAR_UNLOGGED };	// P15cr.5: optional, classic | survivor | mix in a Zombie match, else empty
cvar_t g_deathmatchType = { "sv_tf_deathmatch_type", "", FCVAR_SERVER | FCVAR_UNLOGGED };	// P15cz.3: optional, default | gungame (the resolved kind, never random) in a Team Deathmatch / Free For All match, else empty
cvar_t g_gungameOrder = { "sv_tf_gungame_order", "", FCVAR_SERVER | FCVAR_UNLOGGED };	// P15dc.2: optional, sequential | random in a Gun game match, else empty
cvar_t g_id = { "sv_tf_id", "0000000000000000", FCVAR_SERVER | FCVAR_UNLOGGED };
#ifdef TF_DEV_TESTS
cvar_t g_devVersion = { "tf_dev_server_version", "", 0 };	// test build: when it parses, the server publishes (and checks with) this version
cvar_t g_devMin = { "tf_dev_server_min", "", 0 };		// test build: when it parses, the server accepts clients from this version
cvar_t g_devBreak = { "tf_dev_handshake_break", "0", 0 };	// test build: 1 = the published values are left alone (an evidence run sets sv_tf_handshake 0 to play a server of another game)
#endif

cvar_t *const kPublished[] = { &g_format, &g_version, &g_min, &g_below, &g_gameplay, &g_id, &g_ghost, &g_zombie, &g_zombieType, &g_deathmatchType, &g_gungameOrder };
char g_expected[11][48];	// what Publish set last, per cvar
bool g_published = false;

void Set( int i, const char *value )
{
	strncpy( g_expected[i], value, sizeof( g_expected[i] ) - 1 );
	g_expected[i][sizeof( g_expected[i] ) - 1] = '\0';
	CVAR_SET_STRING( kPublished[i]->name, value );
}

tf_version::Version ServerVersion( void )
{
	tf_version::Version v = tf_version::kVersion;
#ifdef TF_DEV_TESTS
	tf_version::Version o;
	if( tf_version::Parse( g_devVersion.string, o ))
		v = o;
#endif
	return v;
}
}

tf_version::Range ServerRange( void )
{
	const tf_version::Version v = ServerVersion();
	tf_version::Range r = { tf_version::kMinClient, tf_version::UpperBound( v ) };
#ifdef TF_DEV_TESTS
	tf_version::Version o;
	if( tf_version::Parse( g_devMin.string, o ))
		r.min = o;
#endif
	return r;
}

void RegisterCvars( void )
{
	for( cvar_t *c : kPublished )
		CVAR_REGISTER( c );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &g_devVersion );
	CVAR_REGISTER( &g_devMin );
	CVAR_REGISTER( &g_devBreak );
#endif
	// the id of this server process: drawn once (two random numbers and the start time)
	const unsigned long long a = (unsigned)RANDOM_LONG( 0, 0x7fffffff ), b = (unsigned)RANDOM_LONG( 0, 0x7fffffff );
	char id[24];
	tf_handshake::FormatId(( a << 33 ) ^ ( b << 2 ) ^ (unsigned long long)(long long)( g_engfuncs.pfnTime() * 1000.0 ), id, sizeof( id ));
	Set( 5, id );
}

void Publish( const tf_game_mode::Resolution &res )
{
	char ver[24], lo[24], hi[24];
	const tf_version::Range r = ServerRange();
	tf_version::Format( ServerVersion(), ver, sizeof( ver ));
	tf_version::Format( r.min, lo, sizeof( lo ));
	tf_version::Format( r.below, hi, sizeof( hi ));
	const char *gp = tf_handshake::GameplayName( tf_handshake::GameplayFor( res.mode ));
	Set( 0, "1" );
	Set( 1, ver );
	Set( 2, lo );
	Set( 3, hi );
	Set( 4, gp );
	Set( 6, res.ghost ? "1" : "0" );	// P15cf.2
	Set( 7, res.mode == tf_game_mode::Mode::Zombie ? "1" : "0" );	// P15ci.1
	Set( 8, res.mode == tf_game_mode::Mode::Zombie ? tf_zombie_type::Word( tf_zombie_type_server::MatchType()) : "" );	// P15cr.5
	Set( 9, res.mode == tf_game_mode::Mode::TeamDeathmatch || res.mode == tf_game_mode::Mode::FreeForAll ? tf_deathmatch_type::Word( tf_gungame_server::MatchType()) : "" );	// P15cz.3
	Set( 10, tf_gungame_server::MatchType() == tf_deathmatch_type::DeathmatchType::GunGame ? tf_gungame_order::Word( tf_gungame_server::MatchOrder()) : "" );	// P15dc.2 (D2.11)
	g_published = true;
	ALERT( at_console, "TFHANDSHAKE publish version=%s accepts=%s..%s gameplay=\"%s\" id=%s\n", ver, lo, hi, gp, g_id.string );
}

void Reassert( void )
{
	if( !g_published )
		return;
#ifdef TF_DEV_TESTS
	if( g_devBreak.value != 0.0f )
		return;
#endif
	for( int i = 0; i < 11; i++ )
	{
		const char *now = kPublished[i]->string ? kPublished[i]->string : "";
		if( strcmp( now, g_expected[i] ) != 0 )
		{
			ALERT( at_console, "TFLOCKED cvar=%s tried=\"%s\" kept=%s when=frame\n", kPublished[i]->name, now, g_expected[i] );
			CVAR_SET_STRING( kPublished[i]->name, g_expected[i] );
		}
	}
}

bool CheckConnect( edict_t *e, char reason[128] )
{
	reason[0] = '\0';
	if( !e || FBitSet( e->v.flags, FL_FAKECLIENT ))
		return true;
	char *buf = g_engfuncs.pfnGetInfoKeyBuffer( e );
	const char *ver = buf ? g_engfuncs.pfnInfoKeyValue( buf, tf_handshake::kUserinfoKey ) : "";
	const tf_version::Range r = ServerRange();
	const tf_version::Verdict v = tf_handshake::CheckClient( ver, r );
	const char *name = buf ? g_engfuncs.pfnInfoKeyValue( buf, "name" ) : "";
	if( v == tf_version::Verdict::Accepted )
	{
		ALERT( at_console, "TFHANDSHAKE accept name=\"%s\" version=%s\n", name, ver );
		return true;
	}
	tf_handshake::RefuseReason( v, ver, r, reason, 128 );
	ALERT( at_console, "TFHANDSHAKE refuse name=\"%s\" version=\"%s\" verdict=%s\n", name, ver ? ver : "", v == tf_version::Verdict::TooOld ? "too-old" : ( v == tf_version::Verdict::TooNew ? "too-new" : "malformed" ));
	return false;
}
}
