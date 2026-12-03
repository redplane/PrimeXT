/*
tf_map_reset.h - Tactical Force P15j: the map back to its start at a round restart (Counter-Strike CleanUpMap)
While the map loads, ED_ParseEdict records the key/values of every entity of a restored class (tf_map_reset_rules.h). At a restart the live entity
is removed and a new one is created from the record and spawned as at map load, so a broken breakable is whole again and a door, train or button is
back at its start. Parented entities are skipped. Multiplayer bomb defuse only (the mode calls RestoreAll).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef TF_MAP_RESET_H
#define TF_MAP_RESET_H

class CBaseEntity;

namespace tf_map_reset
{
void Begin( void );	// ED_ParseEdict: a new entity's key/values follow
void Collect( const char *key, const char *value );
void End( const char *classname, CBaseEntity *entity, bool isWorld );	// the entity was created; a world entity clears every record
void Seal( void );	// after the map spawned: drops the records whose entity was refused at spawn

struct Result { int records, restored, skipped, debris; };
Result RestoreAll( void );	// recreates the recorded entities; removes gibs and grenades
int CountLive( int &total, const char *classname );	// live / recorded entities of a class (logs and tests)
}

#endif
