/*
tf_deathmatch_type.h - Tactical Force P15cz.1: the sub game play of Team Deathmatch and Free For All (Default or Gun game)
Pure rules, compiled into the server, the client and the menu DLL (task 79 uses it in the Create Server screen and the vote). No engine calls.
The host's setting is the server cvar tf_deathmatch_type ("default", "gungame", "random"; P15cz.3: Random is drawn 50 / 50 at every map load).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"

namespace tf_deathmatch_type
{
enum class DeathmatchType : unsigned char { Default = 0, GunGame, Random, Count };	// P15cz.3: Random = 2 (resolved to Default or GunGame at the map load)
constexpr DeathmatchType kDefaultType = DeathmatchType::Default;

const char *Word( DeathmatchType t );		// "default", "gungame", "random"; "" for Count
const char *Label( DeathmatchType t );		// "Default", "Gun game", "Random"; ""
// a word or a label, letter case and spaces ignored ("Gun game", " GUNGAME ", "default"); false (out = Default) for anything else, nullptr and ""
bool FromWord( const char *text, DeathmatchType &out );
DeathmatchType FromSaved( const char *saved );	// FromWord, else kDefaultType
// P15cz.3 (D3.1): Random -> Default when roll < 0.5, else GunGame (roll in [0, 1); a NaN roll gives Default); Default and GunGame resolve to themselves; Count gives Default
DeathmatchType Resolve( DeathmatchType t, float roll );
// "<playName> (<Label>)", e.g. "Team Deathmatch (Gun game)" into out (always terminated); returns the length (0 and out "" for Count, a null playName or a bad buffer)
int DisplayLabel( const char *playName, DeathmatchType t, char *out, int size );
bool AppliesTo( tf_game_mode::Mode m );		// Team Deathmatch and Free For All only
}
