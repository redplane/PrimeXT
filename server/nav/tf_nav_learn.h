/*
tf_nav_learn.h - Tactical Force P15cb.5: the server side of runtime learning (danger from deaths and damage)
Records where players and bots die and get hurt (CBasePlayer::Killed / TakeDamage, so single-player and multiplayer alike) in a tf_nav_danger::Store,
keeps it in maps/<map>.tfdanger next to the .tfnav, and answers the path search (an extra cost per link) and the camp pick (a favour per node).
The store is keyed to the world, so it works the same on a waypoint graph and on a mesh graph. Real game: always on. Test build: tf_dev_learn.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "nav/tf_nav_danger.h"
#include "nav/tf_nav_search.h"

class CBasePlayer;

namespace tf_nav_learn
{
void RegisterCvars( void );			// GameDLLInit: test build only
void LevelInit( const char *map );	// loads maps/<map>.tfdanger (a damaged or foreign file is discarded) and logs one TFLEARN line
void LevelShutdown( void );			// saves
void StartFrame( void );			// play time, autosave (every 60 s with news), the node heat arrays
bool Enabled( void );				// recording on (real game: always)
bool CostEnabled( void );			// the path cost and the camp favour on (real game: always; test build: tf_dev_learn 1, 2 = record only)

void OnKilled( CBasePlayer *victim, entvars_t *pevAttacker );
void OnHurt( CBasePlayer *victim, entvars_t *pevAttacker, float damage );

const tf_nav_danger::Store &Data( void );
bool Save( void );					// writes the file now; false when it cannot (no BSP key, no file access)

// team: 0 unassigned, 1 Rebel, 2 Special Force; -1 every team (NPCs and the like)
float NodeRisk( int node, int team );
float LinkExtra( int from, int slot, int team );
// what a camp node is worth to the team: hot cells it sees (line of sight, 800 u) plus the kills made from it. 0 when nothing is learned.
float CampFavour( const Vector &nodeFloor, int team );
// one TFLEARN plan line per route a bot takes: its cost and the heat it passes (mean and peak over its nodes) for the bot's team
void LogPlan( int slot, int team, const tf_nav::Path &path );
void Snapshot( int *cells, int *hotCells, float *hottest );		// debug and tests: cell count, cells at or above 1.0, the hottest risk (any team)
#ifdef TF_DEV_TESTS
void Frame( void );					// the danger overlay (tf_dev_learn_show)
tf_nav_danger::Store &Mutable( void );		// tests: inject events, advance time
void ForceRefresh( void );					// tests: rebuild the node heat now
const char *MapName( void );
void SetCostOverride( int v );				// tests: 0 = the cost is off whatever tf_dev_learn says, 1 = back to the cvar
bool KeyValid( void );
#endif
}
