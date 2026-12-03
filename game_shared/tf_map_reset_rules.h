/*
tf_map_reset_rules.h - Tactical Force P15j: which map entities the round restart puts back (pure rules, no engine calls)
Counter-Strike's CleanUpMap restarts breakables, doors, trains, buttons and water. Half-Life deletes a broken breakable, so here the
entity is created again from its map data (server/tf_map_reset.cpp). Triggers and logic entities are not restored: replaying them would fire them again.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef TF_MAP_RESET_RULES_H
#define TF_MAP_RESET_RULES_H

#include <string.h>

namespace tf_map_reset
{
inline const char *const *RestoredClasses( int &count )
{
	static const char *const kClasses[] = { "func_breakable", "func_pushable", "func_door", "func_door_rotating", "func_plat", "func_platrot",
		"func_train", "func_tracktrain", "func_button", "func_rot_button", "func_wall_toggle", "func_water" };
	count = (int)( sizeof( kClasses ) / sizeof( kClasses[0] ));
	return kClasses;
}

inline bool IsRestorable( const char *classname )
{
	if( !classname )
		return false;
	int n = 0;
	const char *const *c = RestoredClasses( n );
	for( int i = 0; i < n; i++ )
		if( !strcmp( classname, c[i] ))
			return true;
	return false;
}

// classes the cleanup removes outright (Counter-Strike: RemoveOther "grenade", REGAMEDLL_FIXES "gib")
inline bool IsDebrisClass( const char *classname )
{
	return classname && ( !strcmp( classname, "gib" ) || !strcmp( classname, "grenade" ));
}

// an entity in a parent / child relation is not recreated (the link would be lost)
inline bool ShouldSkip( bool hasParent, bool isParent ) { return hasParent || isParent; }
}

#endif
