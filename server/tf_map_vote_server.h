/*
tf_map_vote_server.h - Tactical Force P15ca.17: the end-of-match vote on the server (game play, then map)
CHalfLifeMultiplay::GoToIntermission calls Begin; Think calls Frame while the match is over and changes the level when the vote has finished. The pure rules (stages, options,
tally, wire) are game_shared/tf_map_vote.h. Log lines (both builds): TFVOTE begin / skip / stage / vote / refuse / close / result.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_team_vote_server.h"
#include <string>

class CBasePlayer;
struct edict_s;

namespace tf_map_vote_server
{
void RegisterCvars( void );	// tf_map_vote (FCVAR_SERVER, "1"; 0 = today's random next map)
// The match has ended. holdUntil = the end of the final killcam (P15ca.14), 0 = none: the vote's result stage starts at max( now, holdUntil ).
// false = skipped (tf_map_vote 0, no human, no installed map to offer): the caller keeps the mp_chattime path
bool Begin( float now, float holdUntil );
bool Running( void );

struct Outcome
{
	std::string map;	// the voted map (valid)
	bool setMode;		// the voted game play differs from the current one: set tf_mode to tfMode before the level changes
	std::string tfMode;	// "", "tdm", "ffa"
	tf_team_vote_server::Plan teamPlan;	// P15cn.2: the team placement of the humans for the voted map (empty = no Team stage ran)
	std::string gungameOrderVote;	// P15dc.2: the weapon order voted (sequential, random) for the next map only; empty = none (the host's tf_gungame_order); used only when that map plays Gun game
	std::string deathmatchTypeVote;	// P15cz.3: the Team Deathmatch / Free For All kind voted (default, gungame, random) for the next map only; empty = none (the host's tf_deathmatch_type)
	std::string zombieTypeVote;	// P15cr.5: the Zombie type voted (classic, survivor, mix) for the next map only; empty = none (the host's tf_zombie_type)
	std::string weatherVote;	// P15ck.9: "<time word> <kind word>" for the next map only (a word may be "random"); "" = no weather stage ran (skipped when the host's weather is Off)
};
enum class FrameResult : unsigned char { Running = 0, Finished };
FrameResult Frame( float now, Outcome &out );

bool ClientCommand( CBasePlayer *pl, const char *cmd );	// "tf_vote <n>"; true when the command is ours
void SendState( CBasePlayer *pl );	// InitHUD of a client that arrives during the vote: the full current state
void OnDisconnect( CBasePlayer *pl );
void Reset( void );	// level start

#ifdef TF_DEV_TESTS
void RegisterDevCommands( void );	// tf_test_mapvote <start|on_connect s|vote n|vote_as slot n|your_team label|check team slot pick|check play|map winner|check weather <time> <kind>|options <play> <map>|timeline|ties|status>, tf_dev_mapvote_bots_vote <n>
void DevFrame( void );	// StartFrame: tf_test_mapvote on_connect (the match ends s seconds after the next human connects: a late joiner during the vote)
void DevOnConnect( edict_s *ent );	// ClientConnect
#endif
}
