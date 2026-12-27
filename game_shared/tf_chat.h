/*
tf_chat.h - Tactical Force P15co.1: the pure rules of the in-game text chat (no engine calls, compiled into the server, the client and the menu)
Channels (Everyone, Teammates), the text rule (Latin only, 127 characters), who receives a line, the flood gate (10 lines in 5 s), the TFChat wire, the floating-line fade,
the name colours, the chat id of a bot and the one-time key change (Enter, y and u). The server chooses the receivers (tf_chat_server); the client draws (client/hud_chat.cpp)
and the menu box (menu/tf_chat_menu.cpp) only types.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_teams.h"
#include <string>
#include <vector>

namespace tf_chat
{
constexpr int kMaxText = 127, kMaxNoteText = 150, kMaxName = 31;
constexpr int kFloodCount = 10;
constexpr float kFloodWindow = 5.0f, kFloodNoteGap = 1.0f;
constexpr int kFloatLines = 6;
constexpr float kFloatSeconds = 12.0f, kFloatFadeSeconds = 1.0f, kTickVolume = 0.4f;
constexpr int kWireMaxBytes = 170;

struct Rgb { unsigned char r, g, b; };
constexpr Rgb kNoteRgb = { 150, 200, 150 };	// server notes: grey-green
constexpr Rgb kTagRgb = { 211, 215, 221 };	// "(TEAM)" and "BOT"
constexpr Rgb kTextRgb = { 235, 235, 235 };	// the text of a line

extern const char *const kFloodNote;	// "You are sending messages too fast (at most 10 in 5 s). Wait a moment."
extern const char *const kNoTeamNote;	// "You have no team: your message was not sent. Use Everyone."

enum class Channel : unsigned char { Everyone = 0, Team = 1 };
enum class LineKind : unsigned char { Player = 0, Note = 1 };

bool AcceptChar( int c );	// 32..126: English letters, digits, punctuation, space
// the text a player may send: bytes outside 32..126 dropped (never replaced), a double quote becomes ', both ends trimmed, cut at 127 (and trimmed again); null / empty -> ""
std::string Sanitize( const char *text );

bool TeamChannelAllowed( bool modeHasTeams, tf_teams::Team own );	// the mode has teams and the reader is on Rebel / Special Force
bool Receives( Channel c, bool modeHasTeams, tf_teams::Team sender, tf_teams::Team reader );	// Everyone: every reader; Team: the same team only (never an Unassigned reader or sender)

// who reads a server note (the server never sends a team-only note to an enemy)
struct Audience
{
	enum class Kind : unsigned char { All, One, Team } kind;
	int slot;			// One: the reader
	tf_teams::Team team;		// Team: the readers' team
	int exceptSlot;			// Team: not this slot (0 = nobody excepted)
	static Audience All() { return { Kind::All, 0, tf_teams::Team::Unassigned, 0 }; }
	static Audience One( int s ) { return { Kind::One, s, tf_teams::Team::Unassigned, 0 }; }
	static Audience OfTeam( tf_teams::Team t, int except ) { return { Kind::Team, 0, t, except }; }
};
bool NoteReaches( const Audience &a, int readerSlot, tf_teams::Team readerTeam );

// the flood gate: at most kFloodCount accepted lines inside kFloodWindow seconds (a refused line is not counted)
class FloodGate
{
public:
	FloodGate() { Reset(); }
	bool Allow( float now );	// true = the line may go; the line is then counted
	bool NoteDue( float now );	// true at most once per kFloodNoteGap: the refusal note may be sent
	void Reset();
private:
	float m_t[kFloodCount];
	int m_n;
	float m_lastNote;
	bool m_noteSent;
};

// one chat line or server note on the wire (user message TFChat)
struct Line
{
	LineKind kind = LineKind::Player;
	bool team = false;		// the Teammates channel
	bool bot = false;
	int senderSlot = 0;		// 0 = none (a note)
	unsigned chatId = 0;		// sender (or note subject), 0 = none
	int teamId = 0;			// 0 none, 1 Rebel, 2 Special Force: the sender's team for the name colour
	std::string name;		// <= 31
	std::string text;		// <= 127 (a player line), <= 150 (a note)
};
int EncodeLine( const Line &l, unsigned char *buf, int cap );	// bytes written; 0 on overflow or a field too long
bool DecodeLine( const unsigned char *buf, int len, Line &out );	// false = truncated, unknown kind, team byte > 2, over-long field

// P15co.3: the roster of the chat (user message TFChatRoster): who is connected, by chat id. Op Full (0) opens a map load: the session, the receiver's own slot and chat id, no entries (the players follow as Put
// messages, at most kRosterChunk per message: a user message holds 192 bytes); op Put (1): entries added or replaced; op Remove (2): the entries' slots are gone (their chat ids are carried too).
enum class RosterOp : unsigned char { Full = 0, Put = 1, Remove = 2 };
struct RosterEntry { int slot = 0; unsigned chatId = 0; bool bot = false; };
struct RosterMsg
{
	RosterOp op = RosterOp::Full;
	unsigned session = 0;
	int yourSlot = 0;
	unsigned yourChatId = 0;
	std::vector<RosterEntry> entries;
};
constexpr int kRosterChunk = 24, kRosterMaxBytes = 11 + kRosterChunk * 6;
int EncodeRoster( const RosterMsg &m, unsigned char *buf, int cap );	// bytes written; 0 on overflow, too many entries or a bad slot
bool DecodeRoster( const unsigned char *buf, int len, RosterMsg &out );	// false = truncated, unknown op, too many entries

float FloatAlpha( float ageSeconds );	// 1 until kFloatSeconds - kFloatFadeSeconds, linear to 0 at kFloatSeconds
Rgb NameColour( int teamId, Rgb noTeam );	// Rebel 255 110 90, Special Force 110 165 255 (tf_tdm_rules::HudColour); else noTeam
unsigned BotChatId( const char *name );	// bit 31 set, FNV-1a of the name in the low bits; never 0

// the one-time key change of an existing config (D1.2): the current bindings in, what to change out
struct KeyFacts { const char *enter, *y, *u; bool chatBoundElsewhere; };	// a binding is null or "" when unbound
struct KeyChange { bool enterToChat, unbindY, unbindU; };
KeyChange MigrateKeys( const KeyFacts &f );
}
