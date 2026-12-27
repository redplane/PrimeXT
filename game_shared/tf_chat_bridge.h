/*
tf_chat_bridge.h - Tactical Force P15co.1: the text the client hands to the chat box through the cvar tf_chat_state (the menu cannot read user messages)
"<seq> <channel> <teamAllowed> <filter> <mutedCount> <ownChatId>": the menu rebuilds when seq changes (as the vote screen does). filter and mutedCount are 0 until P15co.2 / P15co.3.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <string>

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
}
