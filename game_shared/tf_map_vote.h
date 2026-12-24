/*
tf_map_vote.h - Tactical Force P15ca.17: the pure rules of the end-of-match vote (game play, then map)
Compiled into the server DLL (the stages and the tally), the client DLL (the message, the cvar bridge, the self-test) and the menu DLL (the cvar text). No engine calls.

The timeline after a match end: the result (4 s), stage 1 "Game play" (10 s), stage 2 "Map" (12 s), the winning map shown (3 s), then the level changes. A stage closes
1 s after every human has voted; the stages after it move up by the same time. Map names handed to these functions are base names ("de_dust2", no folder, no ".bsp").

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_create_server.h"
#include <string>
#include <vector>

namespace tf_map_vote
{
constexpr float kResultSeconds = 4.0f, kPlaySeconds = 10.0f, kMapSeconds = 12.0f, kShowSeconds = 3.0f, kEarlyCloseSeconds = 1.0f;
constexpr int kMaxMapOptions = 6, kMaxPlayOptions = 5, kMaxVoters = 32;
constexpr int kMaxOptions = kMaxMapOptions;	// the most options of the Play, Map and Show stages
constexpr int kMaxWeatherTimes = 5, kMaxWeatherKinds = 6;	// P15ck.9: Random, Original, Dawn, Dusk, Night; Random, Clear, Rain, Snow, Fog, Thunderstorm
constexpr int kMaxWeatherOptions = kMaxWeatherTimes + kMaxWeatherKinds;	// the most options of the Weather stage (the two rows in one list)
constexpr float kWeatherSeconds = 10.0f;	// P15ck.9
constexpr int kMaxNameChars = 23;	// a map name longer than this is not offered (the message holds at most 192 bytes: 6 names, the context and the counts fit)
// P15ck.9: Weather = 6 is appended so the old wire values stay; it runs between Map and Show, so NEVER compare stages with < or >: use Order()
enum class Stage : unsigned char { None = 0, Result, Play, Map, Show, Finished, Weather };
const char *StageName( Stage s );	// "none", "result", "play", "map", "show", "finished", "weather"; "" out of range
bool KnownStage( int value );	// a wire value the enum has (0..6)
int Order( Stage s );	// chronological: None 0, Result, Play, Map, Weather, Show, Finished 6
int MaxOptionsFor( Stage s );	// kMaxWeatherOptions for Weather, else kMaxOptions

// result: [begin, begin + kResultSeconds); play: up to playEnd; map: up to mapEnd; weather: up to weatherEnd (= mapEnd when there is no weather stage); show: up to showEnd
struct Timeline { float begin, playEnd, mapEnd, weatherEnd, showEnd; };
// the vote starts at max( now, holdUntil ) (holdUntil = the end of the final killcam, 0 = none)
Timeline MakeTimeline( float now, float holdUntil );	// no weather stage (as before P15ck.9)
Timeline MakeTimeline( float now, float holdUntil, bool weatherStage );	// the weather stage (kWeatherSeconds) between the map and the show
Stage StageAt( const Timeline &t, float now );	// None before begin, Finished from showEnd on
float ResultEnd( const Timeline &t );	// begin + kResultSeconds
// closes the stage `s` (Play, Map or Weather) at newEnd when that is earlier than its end; the later stages keep their length and move up with it. Other stages: nothing
void CloseStage( Timeline &t, Stage s, float newEnd );
float EarlyClose( float end, float now, int humans, int voted );	// min( end, now + kEarlyCloseSeconds ) when humans > 0 and voted >= humans, else end

std::vector<tf_create_server::GamePlay> PlayOptions( const std::vector<std::string> &installedMaps );	// plays with at least one fitting map, enum order
// up to kMaxMapOptions maps that fit g, at random (seed), the current map left out unless nothing else fits, sorted by name (letter case ignored), no duplicates
// P15cd.1: up to kMaxMapOptions maps that fit g: the current map FIRST when it fits (installed spelling), then others at random (seed) sorted by name (letter case ignored); no duplicates
std::vector<std::string> PickMaps( tf_create_server::GamePlay g, const std::vector<std::string> &installedMaps, const char *currentMap, unsigned seed );
tf_create_server::GamePlay CurrentPlay( const char *tfModeSetting );	// "tdm" -> Team Deathmatch, "ffa" -> Free For All, "ghost" -> Ghost (P15cf.2), "zombie" -> Zombie (P15ci.1; spaces and letter case ignored), anything else (including "" and a round setting) Default

enum class TallyWhy : unsigned char { Votes = 0, TieCurrent, TieRandom, NoneCurrent, NoneRandom };
struct TallyResult { int winner; TallyWhy why; };	// winner = option index (0-based), -1 when there are no options
// votes[i] = the option index of voter i, -1 (or out of range) = no vote; currentOption = the index of the current game play (stage 1) or -1 (stage 2); roll in [0, 1)
TallyResult Tally( const int *votes, int voters, int options, int currentOption, float roll );
const char *TallyWhyName( TallyWhy w );	// "votes", "tie-current", "tie-random", "none-current", "none-random"

// ---- P15ck.9: the Weather stage (after the map): two rows of tiles, Time of day and Weather, each with Random ----
// the offered choices, Random first: times Random, Original, Dawn, Dusk, Night (Ghost and Zombie: Random, Dusk, Night); kinds Random, Clear, Rain, Snow, Fog, Thunderstorm
// (Off is never offered: a vote cannot switch the weather off), minus what the game play never uses (Snow in Ghost and Zombie) and minus a kind the map's data file bans (rain banned hides Thunderstorm too)
struct WeatherChoices { std::vector<tf_weather_choice::HostTime> times; std::vector<tf_weather_choice::HostKind> kinds; };
WeatherChoices WeatherOptions( tf_create_server::GamePlay g, const tf_weather_choice::Bans &bans );
// the wire packs the two picks of a voter in one byte: low nibble = the time pick (0 none, 1..times), high nibble = the kind pick (0 none, 1..kinds); a pick above 15 packs as none
unsigned char PackWeatherVote( int timePick, int kindPick );
void UnpackWeatherVote( unsigned char v, int &timePick, int &kindPick );
// the context string of the Weather stage: "<map>|<number of time options>" (the options list is the times, then the kinds); the Show context: "<map>|<time label>|<kind label>"
std::string WeatherContext( const std::string &map, int timeCount );
bool ParseWeatherContext( const std::string &ctx, std::string &map, int &timeCount );	// false: no '|', no number or a number above kMaxWeatherTimes
std::string WeatherShowContext( const std::string &map, const std::string &timeLabel, const std::string &kindLabel );
bool ParseWeatherShowContext( const std::string &ctx, std::string &map, std::string &timeLabel, std::string &kindLabel );	// false unless exactly two '|'
enum class WeatherWhy : unsigned char { Votes = 0, TieRandom, NoneRandom, RandomTile };
const char *WeatherWhyName( WeatherWhy w );	// "votes", "tie-random", "none-random", "random-tile"
// per row: voted = a real choice won (the row is Random when not); why: votes (one clear winner), tie-random (a tie broken at random among the tied tiles), none-random (nobody voted in the row), random-tile (the Random tile won)
struct WeatherTally { tf_weather_choice::HostTime time; tf_weather_choice::HostKind kind; bool timeVoted, kindVoted; WeatherWhy whyTime, whyKind; };
// timeVotes[i] / kindVotes[i] = the option index (0-based in that row) of voter i, -1 = none; rolls in [0, 1)
WeatherTally TallyWeather( const WeatherChoices &c, const int *timeVotes, const int *kindVotes, int voters, float rollTime, float rollKind );

// ---- the user message TFVote ----
// byte stage (0x80 set: the strings follow), byte secondsLeft x 4 (0..255), byte myVote (0 none, 1..N; the Weather stage packs two picks, PackWeatherVote), byte winner (0 none, 1..N), byte N, N x byte count,
// [with strings] string context (the game play in effect; the Weather stage: WeatherContext), N x string option. N <= MaxOptionsFor( stage )
constexpr unsigned char kStringsFlag = 0x80;
int Encode( Stage s, float secondsLeft, int myVote, int winner, const int *counts, int n, const std::string *context, const std::vector<std::string> *options, unsigned char *out, int cap );
// false when the buffer is truncated, the stage is out of range or N > MaxOptionsFor( stage ); context and options are filled only when the strings flag is set (else cleared)
bool Decode( const unsigned char *in, int len, Stage &s, float &secondsLeft, int &myVote, int &winner, std::vector<int> &counts, bool &hasStrings, std::string &context, std::vector<std::string> &options );

// ---- the client cvar bridge (the menu reads both) ----
// tf_vote_state = "<seq> <stage> <secondsLeft x10> <myVote> <winner> <count1> ... <countN>"; tf_vote_options = "<context>;<option1>;...;<optionN>"
struct State { int seq; Stage stage; float secondsLeft; int myVote, winner; std::vector<int> counts; };
std::string StateText( const State &st );
bool ParseStateText( const char *text, State &out );	// false on junk (and `out` is reset to None)
std::vector<std::string> SplitOptions( const char *text );	// ';' separated, empty items kept; nullptr and "" -> none
}
