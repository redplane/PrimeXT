/*
tf_loadout_lock.h - Tactical Force P15da.1: the server keeps the loadout profile of each human for the map and counts his profile changes
Pure rules (no engine calls), compiled into the server, the client and the menu: the decision of a profile message, the comparison of two
profiles by their three loadouts (the name never leaves the player's machine), the identity of a player for a map (engine auth id + address,
the port removed) and the per-map table. Decisions: L1 (one game = one map load), L2 (2 changes, a constant), L3 (the joining profile is free),
L5 (reconnecting keeps the count), L10 (same set = no change, the lock), L11 (no name), L14 (Gun game), L16 (old clients).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_choice.h"
#include <string>
#include <vector>

namespace tf_loadout_lock
{
constexpr int kChangesPerMap = 2;	// L2: changed only by the human
constexpr int kRequestVersion = 1;	// the first argument of tf_loadout_profile
constexpr int kLoadouts = 3;
constexpr int kMaxEntries = 64;		// table cap; when full the oldest unowned entry is dropped
constexpr float kLegacyAfter = 10.0f;	// seconds after the first spawn of a map with no tf_loadout_profile: "legacy" is logged once

struct ProfileSet
{
	char wire[kLoadouts][tf_loadout_choice::kMaxWireLength + 1];
	int selected;	// 0..2
};
void Clear( ProfileSet &s );
bool SameSet( const ProfileSet &a, const ProfileSet &b );	// the three wires byte-equal; the selected tab is ignored (a renamed copy is the same set)
int IndexInSet( const ProfileSet &s, const char *wire );	// 0..2, -1 when it is not one of the three (exact compare; null gives -1)
unsigned SetTag( const ProfileSet &s );				// FNV-1a over the three wires with a separator, folded to 16 bits, never 0

enum class BadRequest : unsigned char { None = 0, Args, Version, TooLong, Selected };
struct Request { ProfileSet set; BadRequest malformed; };
// argv[0] is the command name: tf_loadout_profile <v> "<wire1>" "<wire2>" "<wire3>" <selected 1-3>
Request ParseRequest( int argc, const char *const *argv );
const char *BadRequestName( BadRequest m );

enum class ProfileEvent : unsigned char { Status = 0, Registered, Changed, Same, Refused };
enum class Refusal : unsigned char { None = 0, NoChangesLeft, Invalid, ModeForbids, Malformed };

struct Entry
{
	ProfileSet set;
	bool hasSet = false;
	int changes = 0;
	int owner = -1;		// slot 1..32, -1 = the player left
	unsigned order = 0;	// creation order (the cap drops the oldest unowned entry)
	std::string key;
};
int ChangesLeft( const Entry &e );	// max( 0, kChangesPerMap - changes )

struct DecideIn
{
	const Entry *entry;	// never null
	const Request *req;
	bool modeForbids;	// Gun game
	bool allValid;		// all three wires pass tf_loadout_choice::Validate
	bool lockOff;		// the test build cvar tf_dev_loadout_profile_lock 0
};
struct DecideOut { ProfileEvent event; Refusal refusal; bool counts; };
// order: BadRequest -> no set yet: Registered (free, even in Gun game, even with invalid wires) -> SameSet: Same -> Gun game: ModeForbids
// -> !allValid: Invalid -> 0 left: NoChangesLeft -> Changed (counts). lockOff: a change is free and never refused for the count.
DecideOut Decide( const DecideIn &in );

// identity (L5)
std::string IdentityKey( const char *authId, const char *address );	// "<auth>|<ip>", the port removed; null gives ""

class Table
{
public:
	void Reset( void );					// map load: every entry and slot record gone; the serial goes up
	int Attach( int slot, const char *authId, const char *address, bool *restored = nullptr, bool *clash = nullptr );
	void Detach( int slot );				// the entry stays (owner -1), the slot record clears
	Entry *At( int index );
	int Count( void ) const { return (int)m_entries.size(); }
	unsigned Serial( void ) const { return m_serial; }
	int EntryOf( int slot ) const;				// the entry index this slot is attached to, -1 when none
private:
	std::vector<Entry> m_entries;
	int m_slotEntry[33] = {};
	unsigned m_serial = 1, m_next = 1;
	bool m_init = false;
	void EnsureInit( void );
};

// texts (shared with the menu, task 91)
const char *RefusalText( Refusal r );	// "", "No profile changes left on this map", "That profile has an invalid loadout", "Loadouts are not used in Gun game", "The profile could not be read"
const char *EventName( ProfileEvent e );	// "status", "register", "change", "same", "refuse"
const char *RefusalName( Refusal r );	// "none", "no-changes-left", "invalid", "mode", "malformed"
}
