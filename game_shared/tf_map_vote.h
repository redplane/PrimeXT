/*
tf_map_vote.h - Tactical Force P15ca.17: the pure rules of the end-of-match vote (game play, then map)
Compiled into the server DLL (the stages and the tally), the client DLL (the message, the cvar bridge, the self-test) and the menu DLL (the cvar text). No engine calls.

The timeline after a match end: the result (4 s), stage 1 "Game play" (10 s), stage 2 "Map" (12 s), P15cn.1 stage "Team" (10 s, only when the next map is played with teams), P15ck.9 stage "Weather" (10 s, unless the host's weather is Off), the winning choices shown (3 s), then the level changes. A stage closes
1 s after every human has voted; the stages after it move up by the same time. Map names handed to these functions are base names ("de_dust2", no folder, no ".bsp").

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_create_server.h"
#include "tf_team_vote.h"
#include "tf_zombie_type.h"
#include "tf_deathmatch_type.h"
#include <string>
#include <vector>

namespace tf_map_vote
{
constexpr float kResultSeconds = 4.0f, kPlaySeconds = 10.0f, kMapSeconds = 12.0f, kShowSeconds = 3.0f, kEarlyCloseSeconds = 1.0f;
constexpr int kMaxMapOptions = 6, kMaxPlayOptions = 5, kMaxVoters = 32;
constexpr int kMaxOptions = kMaxMapOptions;	// the most options of the Map and Show stages
constexpr int kZombieKinds = (int)tf_zombie_type::ZombieType::Count;	// P15cr.5: Classic, Survivor, Nemesis (P15cs.1), Mix (tf_zombie_type order), the second row of the Play stage under the Zombie tile
constexpr int kDeathmatchKinds = (int)tf_deathmatch_type::DeathmatchType::Count;	// P15cz.3: Default, Gun game, Random (tf_deathmatch_type order), the kind row under the Team Deathmatch and the Free For All tiles
constexpr int kGunGameOrders = (int)tf_gungame_order::Order::Count;	// P15dc.2 (D2.3): Sequential, Random (tf_gungame_order order), the order row under the Team Deathmatch and the Free For All tiles
constexpr int kMaxOrderRows = 2;	// P15dc.2: the Team Deathmatch order row and the Free For All order row
constexpr int kMaxKindRows = 3;	// P15cz.3: the Zombie row, the Team Deathmatch row, the Free For All row
constexpr int kMaxPlayStageOptions = kMaxPlayOptions + kZombieKinds + 2 * kDeathmatchKinds + kMaxOrderRows * kGunGameOrders;	// P15cr.5, P15cz.3, P15dc.2: the most options of the Play stage (5 plays + 4 Zombie kinds + 2 x 3 deathmatch kinds + 2 x 2 order tiles = 19)
constexpr int kMaxMessageBytes = 256;	// P15dc.2 (D2.6): the TFVote send buffer (was 192); the worst Play stage message is 225 bytes
constexpr int kMaxWeatherTimes = 5, kMaxWeatherKinds = 6;	// P15ck.9: Random, Original, Dawn, Dusk, Night; Random, Clear, Rain, Snow, Fog, Thunderstorm
constexpr int kMaxWeatherOptions = kMaxWeatherTimes + kMaxWeatherKinds;	// the most options of the Weather stage (the two rows in one list)
constexpr int kMaxStageOptions = kMaxPlayStageOptions > kMaxWeatherOptions ? kMaxPlayStageOptions : kMaxWeatherOptions;	// P15cz.3: the most options (counts) of any stage: fixed arrays that hold a stage's counts use this
constexpr float kWeatherSeconds = 10.0f;	// P15ck.9
constexpr float kTeamSeconds = 10.0f;	// P15cn.1
constexpr int kMaxNameChars = 23;	// a map name longer than this is not offered (the message holds at most kMaxMessageBytes bytes: 6 names, the context and the counts fit)
// P15ck.9: Weather = 6 and P15cn.1: Team = 7 are appended so the old wire values stay; they run between Map and Show, so NEVER compare stages with < or >: use Order()
enum class Stage : unsigned char { None = 0, Result, Play, Map, Show, Finished, Weather, Team };
const char *StageName( Stage s );	// "none", "result", "play", "map", "show", "finished", "weather", "team"; "" out of range
bool KnownStage( int value );	// a wire value the enum has (0..7)
int Order( Stage s );	// chronological: None 0, Result, Play, Map, Team, Weather, Show, Finished 7
bool IsVoteStage( Stage s );	// P15cn.1: the stages with tiles to click: Play, Map, Team, Weather
bool IsScreenStage( Stage s );	// the stages the vote screen is open for: IsVoteStage or Show
int MaxOptionsFor( Stage s );	// kMaxWeatherOptions for Weather, kMaxPlayStageOptions for Play (P15cr.5), else kMaxOptions

// result: [begin, begin + kResultSeconds); play: up to playEnd; map: up to mapEnd; team: up to teamEnd (= mapEnd when there is no team window); weather: up to weatherEnd (= teamEnd when there is no weather stage); show: up to showEnd
struct Timeline { float begin, playEnd, mapEnd, teamEnd, weatherEnd, showEnd; };
// the vote starts at max( now, holdUntil ) (holdUntil = the end of the final killcam, 0 = none)
Timeline MakeTimeline( float now, float holdUntil );	// no weather stage (as before P15ck.9)
Timeline MakeTimeline( float now, float holdUntil, bool weatherStage );	// the weather stage (kWeatherSeconds) between the map and the show (no team window)
Timeline MakeTimeline( float now, float holdUntil, bool weatherStage, bool teamStage );	// P15cn.1: the team stage (kTeamSeconds) between the map and the weather stage
Stage StageAt( const Timeline &t, float now );	// None before begin, Finished from showEnd on
float ResultEnd( const Timeline &t );	// begin + kResultSeconds
// P15cn.1: the stage `s` (Team or Weather) does not run: its window becomes empty at its start and every later end moves up by its length. Other stages and an empty window: nothing
void SkipStage( Timeline &t, Stage s );
// closes the stage `s` (Play, Map, Team or Weather) at newEnd when that is earlier than its end; the later stages keep their length and move up with it. Other stages: nothing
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

// ---- P15cr.5: the Zombie type row of the Play stage ----
// when Zombie is offered the Play options are the plays followed by the kinds (Classic, Survivor, Nemesis, Mix); the context becomes "<current play name>|<number of plays>"
// (no '|' = an older context: every option is a play). A pick n <= playCount is the play pick, n > playCount the kind pick (index n - playCount - 1); the wire packs both like the Weather stage (PackWeatherVote( playPick, kindPick ))
// P15cs.5 (D5.4): the number of kind tiles of a Play stage: optionCount - playCount when that is 1..kZombieKinds, else 0 (no kind row; an older or newer server)
int PlayKindCount( int playCount, int optionCount );
std::string PlayContext( const std::string &currentPlayName, int playCount );
bool ParsePlayContext( const std::string &ctx, std::string &currentPlayName, int &playCount );	// false only for a bad count after the '|' (a count above kMaxPlayOptions or not a number); no '|': name = ctx, playCount = -1
// a voter has voted for the early close: a play pick, and a kind pick too when the play pick is the Zombie option (0-based picks, -1 none; zombieOption -1 = Zombie is not offered)
bool PlayVoterDone( int playPick, int kindPick, int zombieOption );
enum class ZombieKindWhy : unsigned char { Votes = 0, TieRandom, None };
// voted = false when nobody voted for Zombie (the host's setting then decides); counts = the votes per kind, a Zombie voter with no kind counting for Mix
struct ZombieKindTally { bool voted; tf_zombie_type::ZombieType type; ZombieKindWhy why; int counts[kZombieKinds]; };
// playVotes[i] / kindVotes[i] = the 0-based pick of voter i (-1 none); only the voters whose play pick is zombieOption count; the most votes wins, a tie at random among the tied kinds (roll in [0, 1))
ZombieKindTally TallyZombieKind( const int *playVotes, const int *kindVotes, int voters, int zombieOption, float roll );
const char *ZombieKindWhyName( ZombieKindWhy w );	// "votes", "tie-random", "none"

// ---- P15cz.3: the kind rows of the Play stage (Zombie, Team Deathmatch, Free For All), D3.5 ----
// the options of the Play stage are the plays, then one kind row per offered play that has kinds, in this order: Zombie (4 kinds), Team Deathmatch (3), Free For All (3). A pick n <= playCount is the
// play pick, n > playCount the kind pick at the global kind position n - playCount - 1. The context is "<current play name>|<playCount>|<rows>", <rows> = "<play option index>:<kind count>" per row
// in kind order (Zombie, Team Deathmatch, Free For All), comma separated ("Default|5|4:4,1:3,2:3"); no row: the plain play name.
struct PlayRow { int playOption; int kindCount; int firstKind; };	// firstKind: the global kind position of the row's first tile (0-based, after the plays)
// P15dc.2 (D2.3): after the kind rows come the order rows (one per offered Team Deathmatch / Free For All play, 2 tiles: Sequential, Random); an order row's firstKind is counted after every kind tile,
// so the option index of any tile after the plays is playCount + firstKind + k
struct PlayRows { int playCount = -1; int n = 0; PlayRow row[kMaxKindRows] = { { -1, 0, 0 }, { -1, 0, 0 }, { -1, 0, 0 } };
	int orderN = 0; PlayRow order[kMaxOrderRows] = { { -1, 0, 0 }, { -1, 0, 0 } }; };
int KindCountFor( tf_create_server::GamePlay g );	// Zombie 4, Team Deathmatch 3, Free For All 3, else 0
PlayRows MakePlayRows( const std::vector<tf_create_server::GamePlay> &plays );	// the rows of the offered plays, in the order above
std::string PlayContext( const std::string &currentPlayName, const PlayRows &rows );	// the three-part context, a fourth part "<play option>:2,..." (P15dc.2, D2.4) when there are order rows; the plain name when there is no row
// the context of a Play stage with optionCount options (`options` = the option texts, used to find the Zombie tile of an old two-part context): false for a bad context (the outputs are cleared)
// also accepts the P15cr.5 two-part context (one Zombie row, kind count from the option count, as PlayKindCount) and a context with no '|' (no row, playCount -1)
bool ParsePlayRows( const std::string &ctx, int optionCount, const std::vector<std::string> &options, std::string &currentPlayName, PlayRows &rows );
int RowOfPlay( const PlayRows &rows, int playPick );	// the row index of a 0-based play pick, -1 none
int RowOfKind( const PlayRows &rows, int kindPos );	// the row index a global kind position lies in, -1 none
bool PlayVoterDone( int playPick, int kindPos, const PlayRows &rows );	// a play pick, and a kind pick in its row when the play has a row (0-based picks, -1 none; D3.7); the kind rows only (P15cz)
enum class KindWhy : unsigned char { Votes = 0, TieRandom, None };
struct KindTally { bool voted; int kind; KindWhy why; int counts[kZombieKinds]; };	// kind: the index within the row
// the kinds of the voters whose play pick is the row's play; a kind pick outside the row (or none) counts for noPickKind (an index within the row); most votes wins, a tie at random (roll in [0, 1)); voted false with no voter
KindTally TallyKindRow( const PlayRow &row, const int *playVotes, const int *kindPos, int voters, int noPickKind, float roll );
const char *KindWhyName( KindWhy w );	// "votes", "tie-random", "none"
// ---- P15dc.2: the order row (Sequential / Random) under the Team Deathmatch and Free For All tiles ----
int TotalKinds( const PlayRows &rows );	// the kind tiles of every row
int KindInRowOf( const PlayRows &rows, int playPick, int kindPos );	// the kind index within the row of the play's kind pick (0-based), -1 when the pick is none or outside that play's row
int OrderRowOfPlay( const PlayRows &rows, int playPick );	// the order row index of a 0-based play pick, -1 none
int OrderRowOfPos( const PlayRows &rows, int pos );	// the order row a global tile position lies in (firstKind .. firstKind + 1), -1 none
bool OrderRowShown( tf_create_server::GamePlay g, int kindInRow );	// Team Deathmatch / Free For All and the kind (0-based in the row) is Gun game or Random
unsigned char PackPlayVote( int playPick, int kindInRow, int orderPick );	// D2.5: bits 0-2 the play (0 none, 1..5), bits 3-5 the kind within the play's row (0 none, 1..4), bits 6-7 the order (0 none, 1 Sequential, 2 Random); a value out of range packs as none
void UnpackPlayVote( unsigned char v, int &playPick, int &kindInRow, int &orderPick );
// D2.7: a play pick; a kind pick in its row when the play has one; an order pick (a global tile position, -1 none) in its order row when the play has an order row and the kind is Gun game or Random
bool PlayVoterDone( int playPick, int kindPos, int orderPick, const PlayRows &rows );
struct OrderTally { bool voted; tf_gungame_order::Order order; KindWhy why; int counts[kGunGameOrders]; };
// D2.8: the voters whose play pick is the order row's play and whose kind pick is Gun game, Random or none (none counts Random) vote; an order pick that is none or outside the row counts Random;
// the most votes wins, a tie at random (roll in [0, 1)); voted false with no such voter (the host's setting then decides). orderPicks and kindPos are global tile positions (-1 none)
OrderTally TallyOrderRow( const PlayRows &rows, int orderRow, const int *playVotes, const int *kindPos, const int *orderPicks, int voters, float roll );
std::string PlayKindOrderLabel( tf_create_server::GamePlay g, int kind, int order );	// D2.9: "Team Deathmatch (Gun game, Sequential)", "Free For All (Random, Sequential order)"; order -1 or a kind with no order: PlayKindLabel
const char *PlayKindName( tf_create_server::GamePlay g, int kind );	// the tile text of a kind (Zombie: Classic ..., Team Deathmatch / Free For All: Default, Gun game, Random); "" when g has no row or kind is out of range
std::string PlayKindLabel( tf_create_server::GamePlay g, int kind );	// "Team Deathmatch (Gun game)", "Free For All (Random)", "Zombie (Survivor)"; "" when g has no row or kind is out of range
std::string PlayLabel( tf_create_server::GamePlay g, bool typeVoted, tf_zombie_type::ZombieType t );	// "Zombie (Survivor)" for a Zombie result with a voted type, else the game play name
// the Show context of a weather result may carry the game play label: "<context>~<play label>" (only a Zombie label with a type, "Zombie (Survivor)"); an empty label leaves the context alone
std::string WithPlayLabel( const std::string &ctx, const std::string &label );
std::string SplitPlayLabel( const std::string &ctx, std::string &label );	// the context without the suffix; label "" when there is no known Zombie, Team Deathmatch or Free For All label after the last '~'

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

// ---- P15cn.1: the Team stage (after the map): Rebel, Special Force, Random ----
// the context of the Team stage: "<map>|<game play name>" (the screen says "Your team on <map> (<game play>)")
std::string TeamContext( const std::string &map, tf_create_server::GamePlay play );
bool ParseTeamContext( const std::string &ctx, std::string &map, std::string &playName );	// false unless exactly one '|' (the outputs are cleared)
// the Show stage may carry the team decided for the player: "<context>^<team label>" (tf_team_vote::IsTeamLabel); an empty or null label leaves the context alone
std::string WithYourTeam( const std::string &ctx, const char *teamLabel );
std::string SplitYourTeam( const std::string &ctx, std::string &teamLabel );	// the context without the suffix; teamLabel "" when there is no known label after the last '^'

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
