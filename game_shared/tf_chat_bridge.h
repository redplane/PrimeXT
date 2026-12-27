/*
tf_chat_bridge.h - Tactical Force P15co.1: the text the client hands to the chat box through the cvar tf_chat_state (the menu cannot read user messages)
"<seq> <channel> <teamAllowed> <filter> <mutedCount> <ownChatId>": the menu rebuilds when seq changes (as the vote screen does). filter (0 All, 1 Team only) is used since P15co.2, mutedCount is 0 until P15co.3.
P15co.2: the cvar tf_chat_history holds the lines the open box shows (the filtered view, oldest first), one record per line, fields separated by a tab.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_chat.h"
#include "tf_chat_history.h"
#include <string>
#include <vector>

namespace tf_chat_bridge
{
struct State
{
	int seq;
	int channel;		// 0 Everyone, 1 Teammates: the channel to open on
	bool teamAllowed;
	int filter;		// P15co.2
	int mutedCount;		// P15co.3
	unsigned ownChatId;
};
std::string EncodeState( const State &s );
bool DecodeState( const char *text, State &out );	// false = malformed (out untouched)

// P15co.2: one line of the open box's history as the menu gets it
struct Record
{
	int seq = 0;
	char clock[6] = "";		// "HH:MM"
	tf_chat::LineKind kind = tf_chat::LineKind::Player;
	bool team = false, bot = false;
	int teamId = 0;
	unsigned chatId = 0;
	int senderSlot = 0;
	std::string name, text;
};
// one record per entry, fields <seq> TAB <clock> TAB <kind> TAB <flags> TAB <teamId> TAB <chatId> TAB <senderSlot> TAB <name> TAB <text> and a LF at the end; (kind 0 line / 1 note, flags bit 0 team, bit 1 bot); a tab, a newline or any byte below 32 inside
// a name or a text is sent as a space. Empty for no entries.
std::string EncodeHistory( const tf_chat_history::Entry *const *view, int n );
int DecodeHistory( const char *text, std::vector<Record> &out );

// P15co.3: the players of the "Players and mute" panel (cvar tf_chat_roster, sorted by team then name by the client)
struct RosterRow
{
	int slot = 0;
	unsigned chatId = 0;
	bool bot = false;
	int teamId = 0;		// 0 none, 1 Rebel, 2 Special Force
	int relation = 0;	// 0 player, 1 teammate, 2 enemy, 3 you
	bool muted = false;
	std::string name;
};
// "<slot> TAB <chatId> TAB <flags> TAB <teamId> TAB <relation> TAB <muted> TAB <name> LF" per player (flags bit 0 bot); control bytes in a name become spaces
std::string EncodeRoster( const std::vector<RosterRow> &rows );
int DecodeRoster( const char *text, std::vector<RosterRow> &out );	// appends; a malformed row is skipped	// appends; returns the records decoded, a malformed record is skipped and the others still decode
}
