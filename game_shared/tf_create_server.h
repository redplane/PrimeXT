/*
tf_create_server.h - Tactical Force P15ax.4: the pure rules of the Create server form
Compiled into the menu DLL (the form) and the client DLL (the self-test). No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include <string>

namespace tf_create_server
{
enum class Mode : unsigned char { Default = 0, TeamDeathmatch, FreeForAll };
const char *ModeName( Mode m );	// "Default", "Team Deathmatch", "Free for all"; "" out of range
const char *ModeSetting( Mode m );	// the server cvar tf_mode: "", "tdm", "ffa"
bool ModeFromSaved( const char *saved, Mode &out );	// the ui_tf_cs_mode text (a ModeName); false (and Default) for anything else

// what the mode Default plays on a map (P15az.7): a de_ map bomb defuse, fy_ / aim_ team rounds with the melee-only spawn, a cs_ map team rounds, an as_ map VIP assassination rounds (P15ba.1), every other map deathmatch (letter case ignored)
enum class DefaultPlay : unsigned char { BombDefuse = 0, Deathmatch, MeleeTeamRounds, TeamRounds, VipRounds };
DefaultPlay DefaultPlayFor( const char *map );
const char *DefaultPlayLabel( DefaultPlay p );	// "bomb defuse", "deathmatch", "team rounds, melee only", "team rounds", "VIP assassination"
int MapEntry( const char *map, char *out, int size );	// "de_dust2: bomb defuse"; returns the length, 0 when it does not fit
bool RoundsActive( Mode m, const char *map );	// the Type and Target rows are active: Mode Default and a map that plays rounds (de_, fy_, aim_, cs_, as_)

constexpr int kTargetCount = 5, kPlayerCount = 8;
constexpr int kTargets[kTargetCount] = { 5, 7, 9, 11, 13 };
constexpr int kDefaultTarget = 9;
constexpr int kPlayers[kPlayerCount] = { 2, 4, 6, 8, 10, 12, 14, 16 };
constexpr int kDefaultPlayers = 8;
int TargetFromSaved( const char *saved );	// one of kTargets, else kDefaultTarget
int PlayersFromSaved( const char *saved );	// one of kPlayers, else kDefaultPlayers

constexpr int kNameMaxBytes = 32, kPasswordMaxChars = 32;
constexpr const char *kDefaultRoomName = "Tactical Force";
// control characters removed, backslash and quote turned into a space, spaces trimmed at both ends, cut at kNameMaxBytes at a UTF-8 character boundary; empty: kDefaultRoomName
std::string RoomName( const char *typed );
enum class PasswordCheck : unsigned char { Ok = 0, TooLong, BadChar };
// up to kPasswordMaxChars printable ASCII characters ('!' to '~') except backslash, quote and semicolon; nullptr and "" are Ok (no password)
PasswordCheck CheckPassword( const char *typed );

struct Form { std::string room; Mode mode; std::string map; int target; int players; std::string password; };
struct StartPlan { std::string hostname, password, modeSetting, map; int target, players; };
enum class StartCheck : unsigned char { Ok = 0, NoMap, BadPassword };
// NoMap first (no map, or not installed), then BadPassword; Ok fills `out`
StartCheck Plan( const Form &f, bool mapInstalled, StartPlan &out );
}
