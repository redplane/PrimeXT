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

#ifdef TF_DEV_TESTS
static cvar_t *g_devClientVersion = nullptr;
#endif

static void PrintVersionLine( void )
{
	char line[160];
	if( tf_version::InfoLine( "client", tf_build::KindName(), line, sizeof( line )))
		gEngfuncs.Con_Printf( "%s\n", line );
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
