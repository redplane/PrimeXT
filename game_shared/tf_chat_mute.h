/*
tf_chat_mute.h - Tactical Force P15co.3: the pure rules of muting a player in the chat (no engine calls)
A mute is a client-side filter keyed by the sender's chat id (tf_chat::Line::chatId): the server keeps sending every line, the muter's client hides the lines and notes of a muted id for him only.
The slash commands /mute <name> and /unmute <name> are parsed and resolved here; the texts of the grey-green notes the muter reads are here too.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <string>
#include <vector>

namespace tf_chat_mute
{
class MuteSet
{
public:
	bool Add( unsigned id );		// false = id 0 (nobody) or already muted
	bool Remove( unsigned id );		// false = was not muted
	bool Has( unsigned id ) const;		// id 0 is never muted (a server note about nobody)
	void Clear() { m_ids.clear(); }
	int Count() const { return (int)m_ids.size(); }
	int CountAmong( const unsigned *ids, int n ) const;	// how many of these ids are muted (the connected players)
private:
	std::vector<unsigned> m_ids;
};

enum class Command : unsigned char { None = 0, Mute, Unmute, Usage, Unknown };
struct Parsed
{
	Command cmd = Command::None;
	std::string name;	// Mute / Unmute: the rest of the line, trimmed
	std::string word;	// Unknown: the word after the slash (as typed)
};
// "/mute <name>", "/unmute <name>" (the command word in any letter case); "/mute" or "/unmute" with no name -> Usage; any other text that starts with "/" -> Unknown; anything else -> None (ordinary chat)
Parsed ParseCommand( const char *text );

struct Candidate { int slot; unsigned chatId; std::string name; };
enum class Match : unsigned char { Found, NotFound, Ambiguous, Self, Empty };
// the player a typed name means among the connected players: letter case ignored; an exact name wins over a longer name that contains it; else a unique name containing the query; several -> Ambiguous;
// the muter himself -> Self (his own slot); an empty query -> Empty. foundIndex = the index in roster for Found and Self, else -1.
Match Resolve( const char *query, const std::vector<Candidate> &roster, int ownSlot, int &foundIndex );

// the grey-green notes the muter reads (never sent to anyone)
std::string MutedText( const char *name );
std::string UnmutedText( const char *name );
std::string AlreadyMutedText( const char *name );
std::string NotMutedText( const char *name );
std::string NotFoundText( const char *query );
std::string AmbiguousText( const char *query );
std::string UnknownCommandText( const char *word );
extern const char *const kUsageText;	// "Usage: /mute <name> or /unmute <name>"
extern const char *const kSelfText;	// "You cannot mute yourself."
}
