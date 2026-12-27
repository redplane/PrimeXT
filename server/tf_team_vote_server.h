/*
tf_team_vote_server.h - Tactical Force P15cn.2: the team placement the end-of-match vote decided, carried across the level change
When the Team stage closes (tf_map_vote_server::FinishTeam) tf_team_vote::Decide places every connected human. The placement leaves the vote as a Plan in
tf_map_vote_server::Outcome; CHalfLifeMultiplay::Think commits it just before the level changes. The server DLL stays loaded across the change, so the plan lives in
process memory. The next map load (InstallGameRules -> BeginMap) turns the pending plan into the active one only when the map is the voted one, multiplayer and a team mode;
every other map load drops it, and the active plan is always cleared at a map load (the placement holds for the voted map only). At his first spawn a human with an entry
(slot and user id) gets the planned team (CTeamModeBase::AssignTeam). For the first kReserveSeconds the planned humans who are not back yet count on their team in
CTeamModeBase::CountTeams, so a bot or an Auto late joiner who arrives first reproduces the decision. Log lines (both builds): TFTEAMVOTE commit / plan / apply / reserve / notify.
P15cn.3: Frame() tells a human who was Moved why, once, when he is first alive with his HUD ready (centre text and a chat note to him only).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_team_vote.h"
#include <string>
#include <vector>

class CBasePlayer;

namespace tf_team_vote_server
{
struct Entry
{
	int slot;			// the entity index he had at the vote
	int userId;			// his engine user id at the vote (informational: the engine gives every client a new one at the level change)
	std::string id;			// his identity (IdentityOf): the slot and this must match when he spawns on the voted map
	tf_teams::Team team;
	tf_team_vote::Why why;
	tf_team_vote::Pick pick;
	bool applied;			// he spawned and got the team
	bool gone;			// he disconnected, or another player holds his slot
	bool notified = false;		// P15cn.3: a moved human was told why (once)
	int sent = 0;			// P15cn.3: how many times (at most 1; the dev check reads it)
	float aliveSince = -1.0f;	// P15cn.3: since when he has been alive on this map (< 0 = dead / not seen yet)
};
struct Plan
{
	std::string map;		// the voted map
	bool ghost = false;		// the next match is a Ghost match (log and labels)
	std::vector<Entry> entries;
};

std::string IdentityOf( CBasePlayer *pl );	// his engine auth id (the same for one human across the level change; the engine gives every client a new user id and may rename a client whose name is taken). The slot and this identify him
void Commit( const Plan &p );	// the vote chose `p.map`; replaces a pending plan; an empty plan is ignored
void BeginMap( const tf_game_mode::Resolution &res, bool multiplayer );	// a map load: activate or drop the pending plan, clear the old active one
// his planned team (not applied yet, not gone); marks it applied. A bot, a late joiner or a new player has none
bool PlannedTeam( CBasePlayer *pl, tf_teams::Team &team, tf_team_vote::Why &why );
void AddReserved( CBasePlayer *except, int counts[3] );	// the planned humans who are not back yet count on their team (while tf_team_vote::Reserving); `except` is being assigned
void OnDisconnect( CBasePlayer *pl );
void Frame( void );		// CHalfLifeMultiplay::Think: the end of the reservation window, the moved-player message
bool Active( void );

#ifdef TF_DEV_TESTS
void RegisterDevCommands( void );	// tf_test_teamvote <status|check slot team why|notified slot 0|1|counts|balance|plan_fake map slot:team:why ...>
#endif
}
