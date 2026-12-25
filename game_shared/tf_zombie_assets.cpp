/*
tf_zombie_assets.cpp - Tactical Force: the files a Zombie match cannot run without (pure; see tf_zombie_assets.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_zombie_assets.h"
#include "tf_zombie_class.h"
#include <stdio.h>
#include <string.h>

namespace tf_zombie_assets
{
int RequiredFiles( Required *out, int maxOut )
{
	if( !out || maxOut <= 0 )
		return 0;
	int n = 0;
	int rows = 0;
	const tf_zombie_class::Def *table = tf_zombie_class::Table( rows );
	const tf_zombie_class::Def *classic = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	if( classic && n < maxOut )
	{
		out[n].kind = Kind::PlayerModel;
		snprintf( out[n].path, kPathMax, "models/player/%s/%s.mdl", classic->modelKey, classic->modelKey );
		n++;
	}
	for( int i = 0; table && i < rows && n < maxOut; i++ )
	{
		if( !table[i].handModel || !table[i].handModel[0] )
			continue;
		out[n].kind = Kind::HandModel;
		snprintf( out[n].path, kPathMax, "%s", table[i].handModel );
		n++;
	}
	return n;
}

int FirstMissing( const bool *present, int n )
{
	if( !present || n <= 0 )
		return -1;
	for( int i = 0; i < n; i++ )
		if( !present[i] )
			return i;
	return -1;
}

const char *KindName( Kind k )
{
	switch( k )
	{
	case Kind::PlayerModel: return "zombie player model";
	case Kind::HandModel: return "zombie hand model (v_ knife)";
	}
	return "file";
}

int ErrorText( char *buf, int size, const Required *req, const bool *present, int n, const char *map )
{
	if( !buf || size <= 0 )
		return 0;
	buf[0] = '\0';
	if( !req || !present || n <= 0 )
		return 0;
	int missing = 0;
	for( int i = 0; i < n; i++ )
		if( !present[i] )
			missing++;
	if( missing == 0 )
		return 0;
	char list[kErrorMax] = "";
	int seen = 0;
	for( int i = 0; i < n; i++ )
	{
		if( present[i] )
			continue;
		seen++;
		const char *sep = seen == 1 ? "" : ( seen == missing ? " and " : ", " );
		const size_t used = strlen( list );
		snprintf( list + used, sizeof( list ) - used, "%sthe %s %s", sep, KindName( req[i].kind ), req[i].path );
	}
	const char *verb = missing == 1 ? "is" : "are";
	if( map && map[0] )
		snprintf( buf, size, "Zombie mode cannot start on %s: %s %s not installed. Run scripts\\import-dev-assets.bat, then start the server again.", map, list, verb );
	else
		snprintf( buf, size, "Zombie mode cannot start: %s %s not installed. Run scripts\\import-dev-assets.bat, then start the server again.", list, verb );
	buf[size - 1] = '\0';
	return (int)strlen( buf );
}

Refuse RefuseAction( bool dedicated, bool humanInGame, float waited )
{
	if( dedicated )
		return Refuse::StopServer;
	return humanInGame || waited >= kHostWait ? Refuse::ReturnToMenu : Refuse::Wait;
}
}
