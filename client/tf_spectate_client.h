/*
tf_spectate_client.h - Tactical Force P15ca.15: what the client knows of its spectator view (the TFSpec message of the server)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_spectate_client
{
void Set( int view, int target, int setting, int health );	// the TFSpec message (view = tf_spectate_rules::View)
void Reset( void );	// a new map
int Target( void );	// the watched player index (0 = none)
int View( void );	// tf_spectate_rules::View as int
int Setting( void );	// 0 team, 1 all, 2 free
int Health( void );
bool WatchesInEye( int entIndex );	// this player entity is watched in first person: his own body is not drawn and his shots are the local ones
}
