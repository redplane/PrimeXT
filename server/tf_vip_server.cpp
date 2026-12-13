/*
tf_vip_server.cpp - Tactical Force P15ba.2: the server side of the VIP's model (see tf_vip_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "tf_vip_server.h"

namespace tf_vip_server
{
static bool g_installed = false;
static bool g_missingLogged = false;

void NoteModel( bool installed )
{
	g_installed = installed;
	g_missingLogged = false;
}

bool ModelInstalled( void )
{
	return g_installed;
}

void LogModelMissingOnce( void )
{
	if( g_installed || g_missingLogged )
		return;
	g_missingLogged = true;
	ALERT( at_console, "TFVIP model missing path=%s (the VIP wears the Special Force model)\n", kModelPath );
}
}
