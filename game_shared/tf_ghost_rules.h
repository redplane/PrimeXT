/*
tf_ghost_rules.h - Tactical Force P15cf.2: the pure rules of the Ghost game play
Compiled into the client DLL (the self-test) and the server DLL. No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_ghost_rules
{
// Ghost plays only the missions of de_, cs_ and as_ maps (the same single map rule as Team Deathmatch and Free For All, P15cd.1): the map-name prefix, letter case ignored; nullptr and "" false
bool MapAllowsGhost( const char *map );
}
