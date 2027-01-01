/*
tf_loadout_lock_server.h - Tactical Force P15da.1: the server keeps each human's loadout profile for the map and counts his profile changes
The rules are in game_shared/tf_loadout_lock; this module wires them to the engine: the table is cleared at every map load (ServerActivate), a
player is attached to his entry the first time he is asked about (identity = engine auth id + address without the port), the client command
tf_loadout_profile <v> "<wire1>" "<wire2>" "<wire3>" <selected 1-3> registers or changes the profile (the name never leaves the client), and a
loadout that is not one of the registered three is ignored (the lock). A connection that never registers (a client built before P15da) keeps
today's behaviour.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_lock.h"

class CBasePlayer;
struct edict_s;

namespace tf_loadout_lock_server
{
void LevelStart( void );						// ServerActivate: the table is cleared (every map load: the vote, changelevel, a restart, a level transition, a loaded save)
void OnConnect( edict_s *e, const char *address );			// ClientConnect: the address of the slot is remembered, its record clears
void OnDisconnect( edict_s *e );					// ClientDisconnect: the entry stays (unowned) for a reconnect
tf_loadout_lock::Entry *EntryFor( CBasePlayer *pl );			// humans only (null for a bot); lazy attach; a restored entry seeds his loadout with the registered selected wire
bool Locked( CBasePlayer *pl );						// an entry with a registered set (and the test-build lock on)
bool Allows( CBasePlayer *pl, const char *wire, const char *src );	// not locked, or one of the three registered wires; a refusal is logged (once per distinct value per source)
void NoteInSetWire( CBasePlayer *pl, const char *wire );		// an accepted in-set wire (apply, userinfo): the entry's selected tab follows it
void Receive( CBasePlayer *pl, int argc, const char *const *argv );	// the tf_loadout_profile command (the test stages call it too)
void SendState( CBasePlayer *pl, tf_loadout_lock::ProfileEvent e, tf_loadout_lock::Refusal r, unsigned flagsExtra );	// TFLoadSet x3 + TFLoadProf, only to a connection that registered this map
void OnSpawn( CBasePlayer *pl );					// PlayerSpawn (humans): the state to a knowing connection; the legacy timer starts
void Think( CBasePlayer *pl );						// from ThinkStatus: "TFLOADOUT profile legacy" once, kLegacyAfter after the first spawn with no registration
bool Knows( CBasePlayer *pl );						// this connection has sent tf_loadout_profile on this map

constexpr unsigned kFlagModeForbids = 1, kFlagHasSet = 2, kFlagAppliedNow = 4, kFlagNextSpawn = 8;	// TFLoadProf byte 3

#ifdef TF_DEV_TESTS
void RegisterDevCvar( void );						// tf_dev_loadout_profile_lock (1 = on; 0 = every registration is free and nothing is ignored)
void TestSuspend( CBasePlayer *pl );					// OnUserInfo( "test" ) calls it: the lock is off for him until his next Receive
void TestReconnect( CBasePlayer *pl );					// Detach + Attach of his slot with the same identity (the reconnect path)
void TestIdentity( CBasePlayer *pl, const char *auth, const char *address );	// the stage overrides the identity of this slot (the next attach uses it)
int TestLines( const char *kind );					// the number of "TFLOADOUT profile <kind>" lines printed so far
int TestSent( void );							// the number of TFLoadProf messages sent so far
void TestModeForbids( bool on );					// the Gun game refusal without a Gun game map
void TestSetFirstSpawn( CBasePlayer *pl, float t );			// the legacy timer starts at t
int TestAttachFake( int slot, const char *auth, const char *address );	// a table slot with no player (the clash check)
void TestDetachFake( int slot );
bool TestEntryInfo( CBasePlayer *pl, int *left, int *selected, bool *hasSet );
int TestEntries( void );						// the number of entries of the table
#endif
}
