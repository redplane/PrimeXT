/*
tf_server_list.h - Tactical Force P15ax.6: the pure rules of the Join server list
Compiled into the menu DLL (the screen) and the client DLL (the self-test). No engine calls.

A row is a server found on the LAN or the Internet list (or an address from History / Favorites / Add server). It is Pending until its handshake (tf_handshake.h) ends;
an answered server whose accepted range holds this client's version is Ok, one whose range does not is Greyed (with the reason), one that gives no answer is removed.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_handshake.h"
#include <string>
#include <vector>

namespace tf_server_list
{
enum class RowState : unsigned char { Pending = 0, Ok, Greyed };

struct Row
{
	std::string address, name, map;
	int players, maxPlayers, ping;	// ping in ms
	bool lan, password, favorite, knownAlive;	// knownAlive: it answered an info query (so a timeout of its handshake can be a busy server)
	RowState state;
	tf_handshake::Answer answer;	// valid unless Pending
	tf_version::Verdict verdict;	// this client's version against answer.accepts; valid unless Pending
};

class Model
{
public:
	// info: the engine's "\host\..\map\..\numcl\..\maxcl\..\password\..\gamedir\.." string. A row of another game (gamedir not tactical-force) is not added: false.
	// A known address updates its name, map, players, ping (and keeps its state); a new one is a Pending row.
	bool Found( const char *address, const char *info, bool lan, int ping );
	// the end of a handshake: no answer removes the row (counted in Removed()), an answer sets Ok or Greyed and removes a duplicate server (same sv_tf_id)
	void Handshake( const char *address, bool answered, const tf_handshake::Answer &a, tf_version::Verdict v );
	void Remove( const char *address );
	void SetFavorite( const char *address, bool favorite );
	void MarkUnconfirmed( const char *address );	// an address that was not found by an info query (History, Favorites, Add server): not known alive
	int Count( void ) const { return (int)m_rows.size(); }
	const Row &At( int i ) const { return m_rows[i]; }
	const Row *Find( const char *address ) const;
	int Removed( void ) const { return m_removed; }	// rows removed for no answer (or as duplicates) since the last Clear
	int Pending( void ) const;
	void Clear( void );

	// the mode filter: "" and "All" pass every row; a Pending row always passes; else the row's game play name must equal the filter
	static bool Passes( const Row &r, const char *modeFilter );

private:
	int IndexOf( const char *address ) const;
	std::vector<Row> m_rows;
	int m_removed = 0;
};

// the decision when the player joins: a fresh handshake against the row that was listed
enum class JoinCheck : unsigned char { Join = 0, NoAnswer, NotAccepted, Changed };
JoinCheck CheckJoin( const Row &listed, bool answered, const tf_handshake::Answer &now, tf_version::Verdict v );
// "This server now plays X (was Y) and runs Tactical Force V (was W). Join anyway?" with only the changed parts; returns the length, 0 when nothing changed
int ChangeText( const Row &listed, const tf_handshake::Answer &now, char *out, int size );
// "Your version 2.0.0 is too new for this server (it accepts 1.0.0 to below 2.0.0)." / "... too old ..."; "" for Accepted / Malformed; returns the length
int VersionReason( const char *clientVersion, tf_version::Verdict v, const tf_version::Range &r, char *out, int size );
// Add server: spaces trimmed, ":27015" added when there is no port; false for empty text or a space inside
bool NormalizeAddress( const char *typed, std::string &out );
// the address of a private network or the machine itself (192.168.x.x, 10.x.x.x, 172.16-31.x.x, 127.x.x.x, 169.254.x.x): shown as a LAN server
bool IsLanAddress( const char *address );

constexpr const char *kNoAnswerText = "This is not a Tactical Force server (no answer).";
constexpr const char *kEmptyText = "No Tactical Force servers found";
constexpr const char *kGameDir = "tactical-force";
constexpr int kDefaultPort = 27015;
}
