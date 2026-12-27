/*
tf_chat_client.h - Tactical Force P15co.1: the in-game text chat on the client (multiplayer only)
The user message TFChat becomes a line in the history (game_shared/tf_chat_history.h) that CHudChat draws floating; the chat box is the menu screen menu_tfchat_ingame
(menu/tf_chat_menu.cpp), which reads the client cvars tf_chat_state (the channel to open on, whether Teammates is allowed, ...) and hands the typed line back through tf_chat_input and
the commands tf_chat_send <channel> / tf_chat_closed <channel>. Enter (the default key of the "tf_chat" action) runs tf_chat. Single-player: nothing happens, the stock SayText path stays.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_chat.h"
#include "tf_chat_history.h"

void IN_ReleaseAllButtons( const char *why );	// input.cpp

namespace tf_chat_client
{
void Init( void );	// HUD init: the cvars, the messages, the commands
void Frame( void );	// every redraw: the test build runs the steps of tf_dev_chat_script
void VidInit( void );	// a new level or connection: the history is cleared, the box closes
tf_chat_history::History &History( void );
int Floating( float now, const tf_chat_history::Entry **out, int cap );	// P15co.3: the floating lines without the lines of a muted player
bool InGame( void );	// a multiplayer game is running on this client
tf_teams::Team OwnTeam( void );	// the local player's team (Unassigned for a spectator or no team)
bool TeamsNow( void );	// the mode has teams
bool OnLegacyText( const char *text );	// SayText / HUD_PRINTTALK text: in multiplayer stored as a note and true; in single-player false (the stock element draws it)
void OnLine( const tf_chat::Line &l );	// a decoded TFChat (also used by the test build)
}
