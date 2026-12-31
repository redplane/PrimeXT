/*
tf_bot_chat.h - Tactical Force P15co.5: the pure rules of the bot chat (no engine calls; compiled into the server and the client self-test)
The host setting (On / Team plans only / Off), the events a bot reacts to, the rationing of the reactions (a 1 in 4 chance, at most 2 reactions a minute for the whole server,
never in the first 5 s after a spawn), the lines data file (data/bots/chat.json), the line picking (never the same line twice in a row) and the typing delay.
The server side (who is a bot, the hooks, the queue) is server/bot/tf_bot_chat_server.cpp.

Timing and event model after SyPB (CCNHsK-Dev), chatlib.cpp / basecode.cpp / control.cpp @4c364fb; SyPB is GPL-3.0: see licenses/NOTICE.txt.
The lines are our own English lines; SyPB's keyword replies are not ported (the bots never answer what humans type).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <string>
#include <vector>
#include <stddef.h>

namespace tf_bot_chat
{
constexpr float kSpawnQuiet = 5.0f;		// a bot says nothing in the first 5 s after it spawned
constexpr float kReactChance = 0.25f;		// an event makes a bot speak with a chance of 1 in 4
constexpr float kReactWindow = 60.0f;		// ... and at most kReactPerMinute reactions in any 60 s for the whole server
constexpr int kReactPerMinute = 2;
constexpr int kLowPriorityPerMinute = 1;	// of those 2 places at most 1 goes to a frequent event (a kill, being killed, a waiting joke, a zombie taunt): the rarer events (a round result, "gg", a greeting, a weather remark) keep the other one
constexpr int kRecentLines = 3;			// no bot repeats a line any bot said among the last 3 of the same group
constexpr float kTypingDelayMin = 1.0f, kTypingDelayMax = 3.0f;	// SyPB's message queue: the line is typed for 1 to 3 s
constexpr int kMaxLineChars = 100, kVersion = 1;
constexpr float kWaitingCheck = 30.0f;		// a waiting (dead or frozen) bot is offered the Waiting event every 30 s
constexpr float kGreetingDelayMin = 5.0f, kGreetingDelayMax = 10.0f;	// the greeting comes 5 to 10 s after the bot's first spawn
constexpr float kWeatherDelayMin = 10.0f, kWeatherDelayMax = 20.0f;	// the weather remark: 10 to 20 s after the first spawn on the map
constexpr float kTauntDelayMin = 5.0f, kTauntDelayMax = 9.0f;		// the zombie taunt of a first zombie spawn
constexpr int kLuckyHealth = 20;			// a kill with at most this much health (or flashed) is a lucky kill

enum class Setting : unsigned char { On = 0, PlansOnly, Off };
// the host setting word: on / plans / off, letter case and blanks ignored; "", an unknown word and nullptr are On (`known` false then)
Setting ParseSetting( const char *v, bool *known = nullptr );
const char *SettingWord( Setting s );
bool AllowsReactions( Setting s );	// On only
bool AllowsPlans( Setting s );		// On and Team plans only

enum class Event : unsigned char
{
	Kill = 0, LuckyKill, Killed, RoundWon, RoundLost, MatchEnd, Greeting, Waiting, WeatherRain, WeatherSnow, WeatherNight, WeatherStorm, ZombieTaunt,
	// P15co.6: the team plan lines (the "plans" object of the file)
	PlanFlank, PlanRetreat, PlanRetreatBlind, PlanSpotted, PlanReload, PlanBackup, PlanPlanting, PlanPlanted, PlanDefusing, PlanBombPickup, PlanFollowVip, PlanHighGround, PlanRouteClear, PlanRouteHot, PlanZoneAlarm,
	Count
};
const char *EventName( Event e );	// the JSON group name: "kill", "lucky-kill", "killed", "round-won", "round-lost", "match-end", "greeting", "waiting", "weather-rain", ...; "" for Count
bool EventFromName( const char *name, Event &out );	// false for an unknown name
bool IsPlan( Event e );
// the event a bot of this side really reacts with. A zombie-side bot (the Zombie side of a Zombie match) speaks only ZombieTaunt (instead of Kill, LuckyKill, Waiting and ZombieTaunt itself);
// everything else (a human reaction, a plan line) becomes Event::Count = nothing. A bot of any other side keeps the event (and never says ZombieTaunt).
Event ForSide( Event e, bool zombieSide );
// the kill event of a bot with this health: LuckyKill at most kLuckyHealth or flashed, else Kill
Event KillEvent( int health, bool flashed );
// does this setting let a bot say this event (reactions: On; plan lines: On and Team plans only)
bool SettingAllows( Setting s, Event e );
// a frequent event: it may take at most kLowPriorityPerMinute of the kReactPerMinute places
bool IsLowPriority( Event e );

// at most kReactPerMinute reservations in any kReactWindow seconds; a clock that went back resets the gate
class ReactionGate
{
public:
	ReactionGate() { Reset(); }
	bool Reserve( float now, bool lowPriority = false );	// true and the place is kept; false: the window is full (or, for a frequent event, its share of it)
	int InWindow( float now ) const;	// the reservations younger than the window
	void Reset();
private:
	float m_t[kReactPerMinute];
	bool m_low[kReactPerMinute];
	int m_n;
};
bool SpawnQuietOver( float now, float spawnAt );	// now - spawnAt >= kSpawnQuiet
unsigned Hash( unsigned seed );	// a mixing function: the random numbers come from the server's random seeds through it
float Unit( unsigned seed );		// Hash( seed ) as a number in [0, 1)
bool Roll( float chance, unsigned seed );	// Unit( seed ) < chance (0 never, 1 always)
float TypingDelay( unsigned seed );	// kTypingDelayMin..kTypingDelayMax

struct ChatFile
{
	std::vector<std::string> group[(int)Event::Count];
	int dropped = 0;	// lines left out: longer than kMaxLineChars, a character outside 32..126, an unknown placeholder, not a string
	int groups = 0;	// groups with at least one line
	int lines = 0;	// lines kept
};
// version 1; "reactions" (and "plans") hold group name -> array of strings; a group that is not an array of strings is ignored, unknown groups are ignored.
// false with `error` when the text is empty, not JSON, not an object, or the version is missing / not 1.
bool ParseFile( const char *json, size_t len, ChatFile &out, std::string &error );

// ---- P15co.6: the team plan lines ----
constexpr float kPlanBotGap = 20.0f;		// a bot says at most one plan line per 20 s
constexpr float kPlanTeamWindow = 60.0f;	// a team gets at most kPlanTeamPerMinute plan lines in any 60 s
constexpr int kPlanTeamPerMinute = 4;
constexpr float kSpotQuiet = 8.0f;		// "enemy spotted" again only after 8 s without seeing one
constexpr float kLandmarkRadius = 787.0f;	// 20 m: a landmark is named only when the seen enemies are within this of it
constexpr float kInFightSeconds = 3.0f;	// "reloading, cover me" only when the bot saw a target in the last 3 s
constexpr float kBackupMateRadius = 1500.0f;	// the teammates that count for "need backup"
constexpr int kBackupMinEnemies = 2, kBackupMaxHealthPct = 50;
extern const char *const kNearMe;		// "near me": teammates see the bot on the minimap

struct PlanFacts
{
	Setting setting = Setting::On;
	bool multiplayer = true, modeHasTeams = true, onTeam = true, zombieSide = false, alive = true;
	float now = 0.0f, spawnAt = -1000.0f, lastPlanAt = -1000.0f;
	int teamLinesInWindow = 0;
};
enum class PlanRefusal : unsigned char { None = 0, Setting, NoTeam, Zombie, Dead, SpawnQuiet, BotGap, TeamWindow };
PlanRefusal PlanAllowed( const PlanFacts &f );	// the first refusal in the order of the enum, None = allowed (no chance roll: a plan is said whenever it is allowed)
const char *PlanRefusalName( PlanRefusal r );	// "setting", "no-team", "zombie", "dead", "spawn-quiet", "bot-gap", "team-window"; "" for None

// at most kPlanTeamPerMinute reservations in any kPlanTeamWindow seconds (one per team); a clock that went back resets it
class TeamPlanWindow
{
public:
	TeamPlanWindow() { Reset(); }
	bool Reserve( float now );
	int InWindow( float now ) const;
	void Reset();
private:
	float m_t[kPlanTeamPerMinute];
	int m_n;
};

struct Landmark { const char *name; float x, y, z; };
// the name of the nearest landmark within `radius` of the point, else kNearMe (a tie: the first in the list)
const char *NearestLandmark( const Landmark *l, int n, float x, float y, float z, float radius );
// at least kBackupMinEnemies seen, more than the living teammates near, health at most kBackupMaxHealthPct
bool NeedsBackup( int seenEnemies, int matesNear, int healthPercent );
// enemies are in view now and none was seen for kSpotQuiet s
bool SpotEdge( int seenNow, float lastSeenAt, float now );
// a compass word (north, south, east, west) or a relative direction (left, right, behind, ahead, in front) in a text: plan lines never have one
bool HasDirectionWord( const char *text );

// the names a line may carry: {victim} {killer} {me} {place} {site} {count} {them} ({them} = "just 1" / "3 of them" from the count); a null one cannot be filled
struct Fill
{
	const char *victim = nullptr, *killer = nullptr, *me = nullptr, *place = nullptr, *site = nullptr;
	int count = -1;	// -1 = none
};
// the text of a line with its placeholders filled; false when a placeholder in it has no value
bool Expand( const std::string &line, const Fill &f, std::string &out );
// the index of a line of the group, filled into `out`: random among the usable lines (every placeholder fillable), never `lastIndex` (the line this bot said last in this group, -1 = none)
// unless it is the only usable line. -1 = no usable line.
int PickLine( const std::vector<std::string> &g, int lastIndex, const Fill &f, unsigned seed, std::string &out );
// the same, also avoiding the `nAvoid` indices of `avoid` (the lines any bot said last in this group) while another usable line is left; the bot's own last line comes first
int PickLineAvoiding( const std::vector<std::string> &g, int lastIndex, const int *avoid, int nAvoid, const Fill &f, unsigned seed, std::string &out );
}
