/*
tf_npc_spawn_rule.cpp - Tactical Force P14c: where test NPCs spawn (see tf_npc_spawn_rule.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_spawn_rule.h"

namespace tf_npc_spawn_rule
{
const char *TestSpawnClass( bool deathmatch )
{
	return deathmatch ? "info_player_start" : "info_player_deathmatch";
}

int PickDistinct( int want, int available, unsigned seed, int *outIndices )
{
	if( want <= 0 || available <= 0 || !outIndices )
		return 0;
	enum { kMax = 256 };
	int pool[kMax];
	const int size = available < (int)kMax ? available : (int)kMax;
	for( int i = 0; i < size; i++ ) pool[i] = i;
	const int take = want < size ? want : size;
	unsigned s = seed * 2654435761u + 1u;
	for( int i = 0; i < take; i++ )
	{
		s = s * 1664525u + 1013904223u;
		const int j = i + (int)(( s >> 8 ) % (unsigned)( size - i ));
		const int t = pool[i]; pool[i] = pool[j]; pool[j] = t;
		outIndices[i] = pool[i];
	}
	return take;
}
}
