/*
tf_version_client.cpp - Tactical Force P15ax.1: see tf_version_client.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "tf_build.h"
#include "tf_version_client.h"
#include "tf_handshake.h"
#include "tf_team_choice.h"
#include <string.h>

#ifdef TF_DEV_TESTS
static cvar_t *g_devClientVersion = nullptr;
#endif

static void PrintVersionLine( void )
{
	char line[160];
	if( tf_version::InfoLine( "client", tf_build::KindName(), line, sizeof( line )))
		gEngfuncs.Con_DPrintf( "%s\n", line );
}

static void Version_f( void )
{
	PrintVersionLine();
}

void TF_Version_Init( void )
{
	PrintVersionLine();
	gEngfuncs.pfnAddCommand( "tf_version", Version_f );
#ifdef TF_DEV_TESTS
	g_devClientVersion = gEngfuncs.pfnRegisterVariable( "tf_dev_client_version", "", 0 );	// test build only; "" = the build's own version
#endif
	gEngfuncs.pfnRegisterVariable( tf_handshake::kUserinfoKey, "", FCVAR_USERINFO );	// P15ax.5: the version a server checks at connect
	gEngfuncs.pfnRegisterVariable( tf_team_choice::kUserInfoKey, "0", FCVAR_USERINFO );	// P15ca.16: the team a player chose in Create server / Join server (hidden: a key starting with _)
	TF_Version_Frame();
}

void TF_Version_Frame( void )
{
	static char last[48] = "";
	char want[48];
	tf_version::Format( tf_version::kVersion, want, sizeof( want ));
#ifdef TF_DEV_TESTS
	if( g_devClientVersion && g_devClientVersion->string && g_devClientVersion->string[0] )
	{
		strncpy( want, g_devClientVersion->string, sizeof( want ) - 1 );
		want[sizeof( want ) - 1] = '\0';
	}
#endif
	if( strcmp( want, last ) != 0 )
	{
		gEngfuncs.Cvar_Set( tf_handshake::kUserinfoKey, want );
		strcpy( last, want );
	}
}

tf_version::Version TF_Version_ClientClaim( void )
{
#ifdef TF_DEV_TESTS
	tf_version::Version v;
	if( g_devClientVersion && tf_version::Parse( g_devClientVersion->string, v ))
		return v;
#endif
	return tf_version::kVersion;
}
