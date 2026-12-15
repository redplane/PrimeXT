/*
tf_intermission_join.cpp - a player who joins during the intermission (see tf_intermission_join.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_intermission_join.h"
#include <string.h>

#ifdef _MSC_VER
#define TF_STRICMP _stricmp
#else
#include <strings.h>
#define TF_STRICMP strcasecmp
#endif

namespace tf_intermission_join
{
bool HoldOnSpawn( bool gameOver )
{
	return gameOver;
}

bool SendHudNow( bool gameOver, bool initHudPending )
{
	return gameOver && initHudPending;
}

int PickSpot( int count, unsigned draw )
{
	if( count <= 0 )
		return -1;
	return (int)( draw % (unsigned)count );
}

int SpotClassOrder( const char *teamClass, const char *otherClass, const char **out, int max )
{
	if( !out || max <= 0 )
		return 0;

	const char *candidates[4] = { teamClass, otherClass, "info_player_deathmatch", "info_player_start" };
	int n = 0;
	for( int i = 0; i < 4 && n < max; i++ )
	{
		const char *c = candidates[i];
		if( !c || !c[0] )
			continue;
		bool dup = false;
		for( int k = 0; k < n; k++ )
			if( !TF_STRICMP( out[k], c ))
				dup = true;
		if( !dup )
			out[n++] = c;
	}
	return n;
}

bool RefuseCommand( bool gameOver, const char *cmd )
{
	return gameOver && cmd && !TF_STRICMP( cmd, "jointeam" );
}
}
