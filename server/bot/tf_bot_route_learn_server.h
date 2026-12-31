/*
tf_bot_route_learn_server.h - Tactical Force P15cx.2 (H158): the file maps/<map>.tfroutes of the Special Force escort routes (server side; the pure rules are game_shared/bot/tf_bot_route_learn.h)
Loaded once per map load (the first time the plan needs it, so the navigation source is known), written at every round end and at the map end. Generated, never committed.
A broken file, or one made for another build of the map or another navigation source or navigation data, is discarded and a new one is written.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "bot/tf_bot_route_learn.h"

namespace tf_bot_route_learn_server
{
void Reset( void );			// a new level: forget the loaded record (the next Ensure loads)
// loads the record of this map when it is not loaded yet (one TFBOTFLANK route-learn load line); false when the learning is off (tf_dev_sf_old 1) or the map has no key
bool Ensure( void );
tf_bot_route_learn::Store &Data( void );
bool Save( const char *why );		// writes the file now (one TFBOTFLANK route-learn save line); false when it cannot (the record stays in memory)
void LevelShutdown( void );		// saves when something changed
void MarkDirty( void );
#ifdef TF_DEV_TESTS
void DevReset( void );			// tf_dev_route_learn_reset: empties the record of this map (memory and file)
void DevCorrupt( void );		// tf_test_bot_hostage route-learn: flips a byte of the file on disk
#endif
}
