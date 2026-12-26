/*
tf_hostage_server.h - Tactical Force P15cm.1: the hostages of a hostage rescue round (map records, rescue zones, the round reset, the counts the round decision reads)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_round_rules.h"

class CBasePlayer;

namespace tf_hostage_server
{
constexpr int kMaxRecords = 32;
// one per hostage the map places (kept for the whole map; every round puts the hostages back from them)
struct Record { Vector origin, angles; int skin, body; char model[64]; char trait[12]; };

void Clear( void );				// a new map (the hostage mode's constructor): no records, no zones
void BeginMap( void );				// the mode's OnLevelStart: the rescue zones (func / info / the Special Force spawn fallback); logs TFHOSTAGE zones
void NoteMapHostage( const Record &r );		// CNpcHostage::Spawn of a hostage the map places (the first spawn only)
int RecordCount( void );
int ResetRound( void );				// removes the live hostages and their corpses and creates them again from the records; returns the number created
tf_round_rules::HostageCounts Counts( void );	// total = records; alive = living and not rescued; rescued of this round; dead = the rest; lastKiller latched at the kill
void OnKilled( CBaseEntity *hostage, CBaseEntity *attacker );	// latches the killer's team and index; logs TFHOSTAGE killed
void OnRescued( CBaseEntity *hostage, CBasePlayer *leader );	// counts the rescue; logs TFHOSTAGE rescued
bool InRescueZone( const Vector &p );
int LastKillerIndex( void );			// the player index of the last killer this round (0 = the world); P15cm.4 and P15cm.5 read it
int ZoneCount( void );
bool ZoneCentre( int i, Vector &out );		// the middle of zone i (tests)
int HostageEntities( CBaseEntity **out, int max );	// the living hostage_entity entities (not dead, not rescued)

// P15cm.3: the gunfight log (H21): a shot, a bullet impact or an explosion, noted only while the round keeps hostages; one log for the map, cleared at every round start
void NoteShot( const Vector &gunPos );		// tf_bullets: once per trigger pull, at the gun position
void NoteImpact( const Vector &hitPos );	// tf_bullets: the end of a bullet's trace when it hit something
void NoteExplosion( const Vector &pos );	// the frag, the flashbang and the C4 blast
int FightNear( const Vector &at, Vector &markPos, float window = -1.0f );	// the nearest mark within 10 m and 3 s of `at` (its index), -1 for none; markPos is its position
float ZoneDistance( const Vector &p );		// how far p is from the nearest rescue zone box (0 inside); 1e9 with no zone
bool CallFromCrosshair( CBasePlayer *pl );	// CBasePlayer::PlayerUse, Use pressed: a living hostage under the crosshair within 15 m is called (true = handled, the normal Use search is skipped)
#ifdef TF_DEV_TESTS
void SetForcedRoll( float roll );		// tf_dev_hostage_roll: the next call rolls this [0,1) instead of a random number (a negative value = random again)
float ForcedRoll( void );
int FightMarkCount( void );
#endif
}
