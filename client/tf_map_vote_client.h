/*
tf_map_vote_client.h - Tactical Force P15ca.17: the end-of-match vote on the client
The user message TFVote (game_shared/tf_map_vote.h) is turned into two client cvars the menu screen reads (the menu cannot read user messages, as the loadout screen):
tf_vote_state = "<seq> <stage> <secondsLeft x10> <myVote> <winner> <counts...>", tf_vote_options = "<context>;<option1>;...". A stage start (the message carries the strings)
opens menu_tfvote_ingame. Commands: tf_vote <n> (forwarded to the server), tf_vote_menu (reopens the screen while a vote runs).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

void TF_MapVote_Init( void );		// HUD init: the cvars, the message, the commands
void TF_MapVote_VidInit( void );	// a new level or connection: the vote is over (stage none)
void TF_MapVote_Frame( void );		// every redraw: the test build runs the steps of tf_dev_mapvote_script
