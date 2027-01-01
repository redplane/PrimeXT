/*
tf_deathmatch_type.h - Tactical Force P15cz.1: the sub game play of Team Deathmatch and Free For All (Default or Gun game)
Pure rules, compiled into the server, the client and the menu DLL (task 79 uses it in the Create Server screen and the vote). No engine calls.
The host's setting is the server cvar tf_deathmatch_type ("default", "gungame"; task 79 adds "random").

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"

namespace tf_deathmatch_type
{
enum class DeathmatchType : unsigned char { Default = 0, GunGame, Count };	// task 79 inserts Random = 2 before Count
constexpr DeathmatchType kDefaultType = DeathmatchType::Default;

const char *Word( DeathmatchType t );		// "default", "gungame"; "" for Count
const char *Label( DeathmatchType t );		// "Default", "Gun game"; ""
// a word or a label, letter case and spaces ignored ("Gun game", " GUNGAME ", "default"); false (out = Default) for anything else, nullptr and ""
bool FromWord( const char *text, DeathmatchType &out );
DeathmatchType FromSaved( const char *saved );	// FromWord, else kDefaultType
bool AppliesTo( tf_game_mode::Mode m );		// Team Deathmatch and Free For All only
}
