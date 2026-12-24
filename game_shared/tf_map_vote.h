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
constexpr int kMaxOptions = kMaxMapOptions;	// the most options of any stage
constexpr int kMaxNameChars = 23;	// a map name longer than this is not offered (the message holds at most 192 bytes: 6 names, the context and the counts fit)
enum class Stage : unsigned char { None = 0, Result, Play, Map, Show, Finished };
const char *StageName( Stage s );	// "none", "result", "play", "map", "show", "finished"; "" out of range

// result: [begin, begin + kResultSeconds); play: up to playEnd; map: up to mapEnd; show: up to showEnd
struct Timeline { float begin, playEnd, mapEnd, showEnd; };
// the vote starts at max( now, holdUntil ) (holdUntil = the end of the final killcam, 0 = none)
Timeline MakeTimeline( float now, float holdUntil );
Stage StageAt( const Timeline &t, float now );	// None before begin, Finished from showEnd on
float ResultEnd( const Timeline &t );	// begin + kResultSeconds
// closes the stage `s` (Play or Map) at newEnd when that is earlier than its end; the later stages keep their length and move up with it. Other stages: nothing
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

// ---- the user message TFVote ----
// byte stage (0x80 set: the strings follow), byte secondsLeft x 4 (0..255), byte myVote (0 none, 1..N), byte winner (0 none, 1..N), byte N, N x byte count,
// [with strings] string context (the game play in effect), N x string option
constexpr unsigned char kStringsFlag = 0x80;
int Encode( Stage s, float secondsLeft, int myVote, int winner, const int *counts, int n, const std::string *context, const std::vector<std::string> *options, unsigned char *out, int cap );
// false when the buffer is truncated, the stage is out of range or N > kMaxOptions; context and options are filled only when the strings flag is set (else cleared)
bool Decode( const unsigned char *in, int len, Stage &s, float &secondsLeft, int &myVote, int &winner, std::vector<int> &counts, bool &hasStrings, std::string &context, std::vector<std::string> &options );

// ---- the client cvar bridge (the menu reads both) ----
// tf_vote_state = "<seq> <stage> <secondsLeft x10> <myVote> <winner> <count1> ... <countN>"; tf_vote_options = "<context>;<option1>;...;<optionN>"
struct State { int seq; Stage stage; float secondsLeft; int myVote, winner; std::vector<int> counts; };
std::string StateText( const State &st );
bool ParseStateText( const char *text, State &out );	// false on junk (and `out` is reset to None)
std::vector<std::string> SplitOptions( const char *text );	// ';' separated, empty items kept; nullptr and "" -> none
}
