/*
tf_team_choice.h - Tactical Force P15ca.16: the team a player chooses before he joins (Auto, Rebel, Special Force), engine-free
The choice is the hidden user-info key _tfteam (a key starting with _ is not sent to other clients, like _tfver). Create server and Join server set it, the team
mode reads it at the player's first spawn on a map. A human cannot change team in game (JoinTeamAllowed).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_create_server.h"
#include "tf_handshake.h"

namespace tf_team_choice
{
enum class Choice : unsigned char { Auto = 0, Rebel = 1, SpecialForce = 2, Count };	// the jointeam numbers
constexpr const char *kUserInfoKey = "_tfteam";
constexpr const char *kSavedCvar = "ui_tf_team";	// the remembered preference of both screens (archived); _tfteam is what a server sees (Auto when the screen has no team row)
const char *Name( Choice c );			// "Auto", "Rebel", "Special Force"; "" out of range
const char *LogName( Choice c );		// "auto", "rebel", "sf"; "" out of range
const char *UserInfoValue( Choice c );	// "0", "1", "2"; "" out of range
bool FromSaved( const char *s, Choice &out );	// "0".."2" or a Name (case-insensitive); false and Auto otherwise
Choice FromUserInfo( const char *value );	// exactly "1" or "2" -> that team; anything else (null, "", "0", junk) Auto
bool RowActiveForCreate( tf_create_server::GamePlay g );	// Default, Team Deathmatch
bool RowActiveForJoin( bool answered, tf_handshake::Gameplay g );	// answered and Bomb defuse, Team rounds, Team Deathmatch
bool JoinTeamAllowed( bool isBot, bool hasTeam, bool devOverride );	// isBot || !hasTeam || devOverride
}
