/*
tf_chat_server.h - Tactical Force P15co.1: the server side of the in-game text chat (multiplayer only)
The client commands say / say_team arrive here (single-player keeps the stock Host_Say). Say cleans the text (tf_chat::Sanitize), applies the flood gate (10 lines in 5 s), chooses the receivers
(tf_chat::Receives: an enemy is never sent a team line) and sends one TFChat user message to each. Notes (flood, no team, tf_say, later joins and leaves) are TFChat kind 1 to the readers an
Audience picks. Log lines (both builds): TFCHAT say / refuse / note / tfsay. Pure rules: game_shared/tf_chat.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_chat.h"

class CBasePlayer;

namespace tf_chat_server
{
void RegisterCommands( void );	// GameDLLInit: tf_say <text> (the dedicated console, the listen host's console, rcon); the test build adds tf_test_chat
void Say( CBasePlayer *pl, tf_chat::Channel c, const char *rawText, const char *why );	// a human's line ("client" for say / say_team)
void BotSay( CBasePlayer *bot, tf_chat::Channel c, const char *text );	// a bot's line: BOT tag, no flood gate (the bot chat gates ration it)
void Note( const tf_chat::Audience &a, const char *text, int subjectSlot = 0 );	// a server note to the humans the audience picks
void SendIdentity( CBasePlayer *pl );	// TFChatRoster op 0: the session, the receiver's own slot and chat id, then every connected player as op 1 (InitHUD: every map load)
void OnPutInServer( CBasePlayer *pl );	// P15co.3: a player (human or bot) entered the game: TFChatRoster op 1 to every other human
void OnDisconnect( CBasePlayer *pl );	// P15co.3: a player left: TFChatRoster op 2 to every other human
unsigned ChatIdOf( CBasePlayer *pl );	// a human: the engine user id; a bot: tf_chat::BotChatId( name ); 0 = none
}
