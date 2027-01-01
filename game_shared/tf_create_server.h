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
#include <vector>
#include "tf_weather_choice.h"
#include "tf_zombie_type.h"
#include "tf_deathmatch_type.h"
#include "tf_gungame_order.h"

namespace tf_create_server
{
enum class Mode : unsigned char { Default = 0, TeamDeathmatch, FreeForAll, Ghost, Zombie };	// P15cf.2: Ghost appended; P15ci.1: Zombie appended
const char *ModeName( Mode m );	// "Default", "Team Deathmatch", "Free for all", "Ghost", "Zombie"; "" out of range
const char *ModeSetting( Mode m );	// the server cvar tf_mode: "", "tdm", "ffa", "ghost", "zombie"
bool ModeFromSaved( const char *saved, Mode &out );	// the ui_tf_cs_mode text (a ModeName); false (and Default) for anything else

// what the mode Default plays on a map (P15az.7): a de_ map bomb defuse, fy_ / aim_ team rounds with the melee-only spawn, a cs_ map team rounds, an as_ map VIP assassination rounds (P15ba.1), every other map deathmatch (letter case ignored)
enum class DefaultPlay : unsigned char { BombDefuse = 0, Deathmatch, MeleeTeamRounds, TeamRounds, VipRounds };
DefaultPlay DefaultPlayFor( const char *map );
const char *DefaultPlayLabel( DefaultPlay p );	// "bomb defuse", "deathmatch", "team rounds, melee only", "team rounds", "VIP assassination"
int MapEntry( const char *map, char *out, int size );	// "de_dust2: bomb defuse"; returns the length, 0 when it does not fit
bool RoundsActive( Mode m, const char *map );	// the Type and Target rows are active: Mode Default and a map that plays rounds (de_, fy_, aim_, cs_, as_), or (P15cf.2) Mode Ghost and a de_, cs_ or as_ map, or (P15ci.1) Mode Zombie and a de_, cs_, as_ or zm_ map

constexpr int kTargetCount = 5, kPlayerCount = 16;
constexpr int kTargets[kTargetCount] = { 5, 7, 9, 11, 13 };
constexpr int kDefaultTarget = 9;
constexpr int kPlayers[kPlayerCount] = { 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32 };	// P15ce.9: every even count up to the engine limit
constexpr int kMinPlayers = 2, kMaxPlayers = 32;	// MAX_CLIENTS of the engine
constexpr int kDefaultPlayers = 8;
int TargetFromSaved( const char *saved );	// one of kTargets, else kDefaultTarget
int PlayersFromSaved( const char *saved );	// one of kPlayers, else kDefaultPlayers
int PlayersWanted( const char *saved );	// P15ce.9: the saved count the form tries to show: any whole number from kMinPlayers to kMaxPlayers (an odd capacity was offered once), else kDefaultPlayers
int PlayersFor( int wanted, int capacity );	// P15ce.9: min( wanted, capacity ), both already valid: a chosen count above what the map holds becomes the map's maximum

constexpr int kNameMaxBytes = 32, kPasswordMaxChars = 32;
constexpr const char *kDefaultRoomName = "Tactical Force";
// control characters removed, backslash and quote turned into a space, spaces trimmed at both ends, cut at kNameMaxBytes at a UTF-8 character boundary; empty: kDefaultRoomName
std::string RoomName( const char *typed );
enum class PasswordCheck : unsigned char { Ok = 0, TooLong, BadChar };
// up to kPasswordMaxChars printable ASCII characters ('!' to '~') except backslash, quote and semicolon; nullptr and "" are Ok (no password)
PasswordCheck CheckPassword( const char *typed );

struct Form { std::string room; Mode mode; std::string map; int target; int players; std::string password;
	int capacity = 0; };	// P15ce.9: what the map holds (0 = not known): players above it become it, and an odd capacity is a valid count
struct StartPlan { std::string hostname, password, modeSetting, map; int target, players; };
enum class StartCheck : unsigned char { Ok = 0, NoMap, BadPassword, MapNotForPlay, BadRoundTime };	// P15bs.1: the last two are appended
// NoMap first (no map, or not installed), then BadPassword; Ok fills `out`
StartCheck Plan( const Form &f, bool mapInstalled, StartPlan &out );
// ---- P15bs.1: game play first ----
enum class GamePlay : unsigned char { Default = 0, TeamDeathmatch, FreeForAll, Ghost, Zombie, Count };	// P15cf.2: four (reverses P15bs.2 "only three"; decision 13); P15ci.1: five (Zombie)
const char *GamePlayName( GamePlay g );	// "Default", "Team Deathmatch", "Free For All", "Ghost", "Zombie"; "" out of range
bool GamePlayFromSaved( const char *saved, GamePlay &out );	// a GamePlayName or a P15bs.1 round label ("Bomb Defuse", "Team Rounds", "VIP Assassination" -> Default), case-insensitive; false and Default otherwise
GamePlay GamePlayFromOld( const char *savedMode );	// the P15ax.4 ui_tf_cs_mode translated: Team Deathmatch, Free for all, anything else Default
constexpr GamePlay kDefaultGamePlay = GamePlay::Default;
bool IsRoundBased( GamePlay g );	// Default, Ghost and Zombie (the server detects the mission from the map prefix)
Mode ModeFor( GamePlay g );	// Default -> Mode::Default (the map prefix decides), TDM -> TeamDeathmatch, FFA -> FreeForAll, Ghost -> Ghost, Zombie -> Zombie
bool MapFits( GamePlay g, const char *map );	// Default: de_ as_ cs_ fy_ aim_ maps; TDM / FFA / Ghost (P15cf.2): de_ cs_ as_ maps only (P15cd.1; letter case of the prefix ignored); Zombie (P15ci.1, Z2): de_ cs_ as_ zm_; nullptr and "" fit nothing

constexpr int kKillChoiceCount = 3, kTimeChoiceCount = 3;
constexpr int kTdmKills[kKillChoiceCount] = { 50, 100, 150 };
constexpr int kDefaultTdmKills = 100;
constexpr int kFfaKills[kKillChoiceCount] = { 15, 30, 60 };
constexpr int kDefaultFfaKills = 30;
constexpr int kMatchMinutes[kTimeChoiceCount] = { 10, 15, 30 };
constexpr int kDefaultMatchMinutes = 10;
int TdmKillsFromSaved( const char *saved );	// one of the list, else the default
int FfaKillsFromSaved( const char *saved );
int MatchMinutesFromSaved( const char *saved );

constexpr int kDefaultRoundSeconds = 150, kMinRoundSeconds = 60, kMaxRoundSeconds = 540;
constexpr int kDefaultZombieRoundSeconds = 180;	// P15ci.1 (Z5): a Zombie round lasts 3:00 unless the host types another time
int DefaultRoundSeconds( GamePlay g );	// the round-time field's default: Zombie kDefaultZombieRoundSeconds, every other game play kDefaultRoundSeconds
constexpr int kDefaultHostageRoundSeconds = 300;	// P15cm.7 (H45, human 2026-12-27): a hostage rescue round lasts 5:00 unless the host types another time
// the round-time field's default for a game play on a map: kDefaultHostageRoundSeconds for Default or Ghost on a cs_ map (hostage rescue), else DefaultRoundSeconds( g )
int DefaultRoundSecondsFor( GamePlay g, const char *map );
enum class RoundTimeCheck : unsigned char { Ok = 0, BadFormat, OutOfRange };
// "m:ss" (ss two digits 00-59) or "m"; spaces at both ends ignored; 1:00 to 9:00; empty and nullptr give 150. `seconds` is set only on Ok
RoundTimeCheck ParseRoundTime( const char *typed, int &seconds );
std::string FormatRoundTime( int seconds );	// "2:30"
std::string RoundTimeSetting( int seconds );	// the mp_roundtime text (minutes): "2.5", "3", "2.333333"

constexpr int kBotDifficultyCount = 4;
constexpr int kDefaultBotDifficulty = 1;
const char *BotDifficultyName( int d );	// "Easy", "Normal", "Hard", "Expert"; "" out of range
int BotDifficultyFromSaved( const char *saved );	// "0".."3", else 1

// P15co.5: the Bot chat row (the host setting tf_bot_chat): On, Team plans only, Off
enum class BotChat : unsigned char { On = 0, PlansOnly, Off, Count };
constexpr BotChat kDefaultBotChat = BotChat::On;
const char *BotChatLabel( BotChat b );	// "On", "Team plans only", "Off"; "" for Count
const char *BotChatWord( BotChat b );	// the tf_bot_chat value and the saved word (ui_tf_cs_bot_chat): "on", "plans", "off"
BotChat BotChatFromSaved( const char *saved );	// a word or a label, letter case ignored; nullptr, empty or unknown (an older menu saved nothing): On

// P15ca.15: what a dead player may watch in a team round (the server setting tf_spectate_mode): the Spectate drop-down
enum class Spectate : unsigned char { TeamLocked = 0, InterTeamLocked, FreeLook, Count };
constexpr Spectate kDefaultSpectate = Spectate::TeamLocked;
const char *SpectateName( Spectate s );	// "Team locked", "Inter-team locked", "Free look"; "" for Count
const char *SpectateSetting( Spectate s );	// the tf_spectate_mode value: "team", "all", "free"
Spectate SpectateFromSaved( const char *saved );	// a name or a setting, case-insensitive; anything else (also nullptr) is Team locked

struct GameForm { std::string room; GamePlay play; std::string map; int target; int players; std::string password;
	std::string roundTime; int kills; int matchMinutes; bool fillBots; int botDifficulty; Spectate spectate = kDefaultSpectate;
	bool autoKickBots = true;	// P15ca.21: tf_bot_auto_kick; only meaningful with fillBots
	int capacity = 0;	// P15ce.9: what the map holds (0 = not known)
	tf_weather_choice::HostKind weather = tf_weather_choice::HostKind::Random;	// P15ck.8: the Weather row
	tf_weather_choice::HostTime weatherTime = tf_weather_choice::HostTime::Random;	// P15ck.8: the Time of day row
	BotChat botChat = kDefaultBotChat;	// P15co.5: the Bot chat row
	tf_zombie_type::ZombieType zombieType = tf_zombie_type::kDefaultType;	// P15cr.5: the Zombie type row (only meaningful for the Zombie game play)
	tf_deathmatch_type::DeathmatchType deathmatchType = tf_deathmatch_type::kDefaultType;	// P15cz.3: the Sub game play row (only meaningful for Team Deathmatch and Free For All)
	tf_gungame_order::Order gungameOrder = tf_gungame_order::kDefaultOrder; };	// P15dc.2 (D2.1): the Weapon order row (only meaningful for Team Deathmatch / Free For All with Gun game or Random)
struct Setting { std::string name, value; };
struct GamePlan { StartPlan base; GamePlay play; int roundSeconds; int kills; int matchMinutes; bool fillBots; int botDifficulty; Spectate spectate; std::vector<Setting> settings;
	bool autoKickBots;	// P15ca.21: true whenever fillBots is false (the setting is always sent)
	std::vector<Setting> weather;	// P15ck.8: tf_weather and tf_weather_time (always both; Off still sends both), executed after `settings`; kept apart so `settings` (8 names, spectate last) is unchanged
	Setting botChat;	// P15co.5: tf_bot_chat <on|plans|off>, executed with the weather (kept apart from `settings` like `weather`)
	Setting zombieType;	// P15cr.5: tf_zombie_type <classic|survivor|mix>, always filled (classic for a non-Zombie form), executed with the weather
	Setting deathmatchType;	// P15cz.3: tf_deathmatch_type <default|gungame|random>, always filled (default for a game play that has no Sub game play row), executed with the weather
	Setting gungameOrder; };	// P15dc.2 (D2.1): tf_gungame_order <sequential|random>, always filled (random while the Weapon order row is hidden), executed with the weather
// NoMap, MapNotForPlay, BadPassword, BadRoundTime (round game plays only); Ok fills `out`: `base` (as Plan) and `settings`, the server cvars to set, in order, after the listen-server config
StartCheck PlanGame( const GameForm &f, bool mapInstalled, GamePlan &out );

// P15cr.5: the Zombie type row (Classic / Survivor / Mix, the host setting tf_zombie_type) is shown only when the game play is Zombie
bool ZombieTypeRowShown( GamePlay g );
// P15cz.3: the Sub game play row (Default / Gun game / Random, the host setting tf_deathmatch_type) is shown only for Team Deathmatch and Free For All (it takes the slot of the Zombie type row, the two are never shown together)
bool DeathmatchTypeRowShown( GamePlay g );
// P15dc.2 (D2.1): the Weapon order row (Sequential / Random, the host setting tf_gungame_order) sits under the Sub game play row and is shown when that row is shown and its value is Gun game or Random
bool GunGameOrderRowShown( GamePlay g, tf_deathmatch_type::DeathmatchType t );

// ---- P15ck.8: the Weather and Time of day rows ----
// the ordered lists the rows offer: every choice, except Ghost and Zombie (the dark family) which never offer Snow, Original or Dawn (tf_weather_choice::OfferedInDark)
std::vector<tf_weather_choice::HostKind> WeatherKindsFor( GamePlay g );
std::vector<tf_weather_choice::HostTime> WeatherTimesFor( GamePlay g );
bool WeatherOffered( GamePlay g, tf_weather_choice::HostKind k );
bool WeatherOffered( GamePlay g, tf_weather_choice::HostTime t );
// the saved setting word (ui_tf_cs_weather, ui_tf_cs_weather_time), letter case ignored; nullptr, empty or unknown (an older menu saved nothing): Random
tf_weather_choice::HostKind WeatherKindFromSaved( const char *saved );
tf_weather_choice::HostTime WeatherTimeFromSaved( const char *saved );
// a choice the game play does not offer becomes Random (the row shows it); true when one of them changed
bool FitWeatherToPlay( GamePlay g, tf_weather_choice::HostKind &k, tf_weather_choice::HostTime &t );
// Time of day is greyed (and keeps its value) while Weather is Off
bool WeatherTimeActive( tf_weather_choice::HostKind k );
}
