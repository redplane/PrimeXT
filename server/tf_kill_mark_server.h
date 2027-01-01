/*
tf_kill_mark_server.h - Tactical Force P15ca.6: the server side of the kill mark image effect
The rules are tf_kill_mark (game_shared). This file turns a kill (a player killed by a player, a monster killed by a player), a bomb plant and a bomb defuse into one
TFKillMark byte for the acting human (never a bot), in single-player and multiplayer alike: the single-player rules class reaches only the NPC kill and the spawn.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_kill_mark.h"

class CBasePlayer;
class CBaseMonster;

namespace tf_kill_mark_server
{
bool KnifeKillOf( CBasePlayer *killer, entvars_t *inflictor );	// P15cz.1: the killer's active item is a melee weapon and the inflictor is the killer himself
void OnPlayerKilled( CBasePlayer *victim, entvars_t *killer, entvars_t *inflictor );	// the end of CHalfLifeMultiplay::PlayerKilled (the scores are updated)
void OnNpcKilled( CBaseMonster *victim, entvars_t *attacker, entvars_t *inflictor );	// CBaseMonster::Killed (single-player and multiplayer NPCs)
void OnBombPlanted( CBasePlayer *planter );
void OnBombDefused( CBasePlayer *defuser );
void OnPlayerSpawn( CBasePlayer *pl );
void OnLevelStart( void );							// the first-kill flag of the match mode is forgotten
void Send( CBasePlayer *to, tf_kill_mark::Mark m, const char *why );	// a human only; logs TFKILLMARK player=%d mark=%s level=%d why=%s
#ifdef TF_DEV_TESTS
int SentTotal( int playerIndex );						// test build: marks sent to that player (1-based) since the level started
tf_kill_mark::Mark LastSent( int playerIndex );
void RegisterTest( void );							// tf_test_killmark
#endif
}
