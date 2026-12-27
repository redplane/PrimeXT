/*
tf_team_vote.h - Tactical Force P15cn.1: the rules of the Team stage of the end-of-match vote (pure, no engine calls)
The Team stage runs between the Map and the Weather stage when the next map is played with teams (Default, Team Deathmatch, Ghost). Three tiles: Rebel, Special Force, Random
(Ghost: "Ghosts (Rebel)", "Special Force", "Random"). Random counts as a pick for the early close but is no vote for the team placement (P15cn.2).
Compiled into the server DLL (the stage), the client DLL (the self-test) and the menu DLL (labels through tf_map_vote.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_teams.h"
#include <string>
#include <vector>

namespace tf_team_vote
{
enum class Pick : unsigned char { None = 0, Rebel = 1, SpecialForce = 2, Random = 3 };	// the tile number on the wire (1..3)
constexpr int kOptions = 3;

// one connected human at the close of the stage; order: a larger number was picked later, 0 = never picked. userId is his engine user id at the vote (it changes at a level change: the
// engine reconnects every client); id is the identity that survives the level change (his auth id, tf_team_vote_server::IdentityOf), "" in the self-test
struct Voter { int slot; int userId; Pick pick; unsigned order; std::string id; };

// does the Team stage run before the match that `next` (tf_game_mode::Resolve of the next map and game play, multiplayer) describes? Modes with Rebel / Special Force
// teams: bomb defuse, team rounds, hostage rescue, VIP, team deathmatch (Ghost is an overlay on the mission modes). Classic, Free For All and Zombie: no
bool StageApplies( const tf_game_mode::Resolution &next );
const char *OptionLabel( Pick p, bool ghost );	// "Rebel" ("Ghosts (Rebel)" for ghost), "Special Force", "Random"; "" for None
const char *TeamLabel( tf_teams::Team t, bool ghost );	// "Rebel" ("Ghosts (Rebel)" for ghost), "Special Force"; "" for Unassigned
bool IsTeamLabel( const std::string &s );	// exactly "Rebel", "Ghosts (Rebel)" or "Special Force"
Pick PickFromOption( int option );	// 1..3; anything else None
const char *PickLogName( Pick p );	// "none", "rebel", "sf", "random"
bool IsVote( Pick p );	// Rebel or Special Force (Random is treated as no vote)

// ---- P15cn.2: the placement of every human when the Team stage closes (pure; the server turns it into a plan for the next map) ----
// the host's bot setting (tf_bot_join_team): the bots of the match join this team, or the smaller one
enum class BotForce : unsigned char { Any = 0, Rebel, SpecialForce };
// how a human got his team: on his pick, by the random placement (no pick or Random), moved because the teams were uneven
enum class Why : unsigned char { Voted = 0, Random, Moved };
struct Placement { int slot; int userId; Pick pick; tf_teams::Team team; Why why; std::string id; };
struct Decision
{
	std::vector<Placement> humans;	// one per input human, in the input order
	int rebels = 0, specialForce = 0;	// the totals of the decision, humans and bots
	int botsRebel = 0, botsSf = 0;
	int moved = 0;			// voters moved to the other team
	bool unbalanced = false;	// the teams still differ by more than 1 (only forced bots on the bigger team left)
};
// 1 voters on their pick; 2 bots (forced team, else one by one on the smaller team, a tie to Rebel: tf_teams::AutoAssign); 3 non-voters (no pick or Random) in a seeded
// shuffle, each on the smaller team, a tie by a seeded coin; 4 while the teams differ by more than 1, the voter of the bigger team with the highest order (the latest final
// pick; a tie by the higher slot) moves to the other team. The same seed gives the same decision
Decision Decide( const std::vector<Voter> &humans, int bots, BotForce force, unsigned seed );
bool Balanced( int rebels, int specialForce );	// the teams differ by at most 1 player (humans and bots together)
// the quota waits this long (tf_bot::kReturnWindow, pinned by the self-test) for the humans of the last level: for that long a placed human who has not spawned yet counts on his team
constexpr float kReserveSeconds = 60.0f;
bool Reserving( float sinceLevelStart );	// sinceLevelStart < kReserveSeconds
BotForce FromBotTeamArg( int teamArg );	// tf_bot::TeamArg as a number: 1 Rebel, 2 Special Force, anything else Any
const char *WhyLogName( Why w );	// "voted", "random", "moved"
const char *AssignWhy( Why w );	// the TFTEAM assign reason: "vote", "vote-random", "vote-moved"
// ---- P15cn.3: telling a moved human why (pure; the server sends it once, when he is first alive on the voted map) ----
constexpr float kNotifyDelay = 0.5f;	// he must have been alive this long (the spawn's HUD reset never swallows the text)
constexpr float kNotifySeconds = 5.0f;	// the centre text holds this long
constexpr int kMovedTextChannel = 2;	// the HUD text channel of the centre text (no other real-game text uses it)
// the state of one planned human on one server frame; aliveSince < 0 = not alive (yet)
struct NotifyState { bool moved, notified, human, hudReady, alive; float aliveSince; };
bool ShouldNotify( const NotifyState &s, float now );
std::string MovedText( tf_teams::Team to, bool ghost );	// "Teams were uneven: you were moved to <TeamLabel>"; "" for Unassigned
}
