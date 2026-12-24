/*
tf_teams.h - Tactical Force P15c: the player teams of bomb defuse (pure, no engine calls)
Rebel (the Counter-Strike Terrorists, terror.mdl, spawns on info_player_deathmatch) and Special Force (the Counter-Strike Counter-Terrorists, sas.mdl,
spawns on info_player_start). The numbers are the CS ones. This is the PLAYER team list; tf_team.h is the NPC team list (npc_blackops, npc_zombie).
Compiled into both DLLs so the client self-test (tf_mode_selftest) can check every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_teams
{
enum class Team : int { Unassigned = 0, Rebel = 1, SpecialForce = 2 };

const char *DisplayName( Team t );	// "Rebel", "Special Force"; "" otherwise
const char *ModelKey( Team t );		// "terror", "sas"; nullptr otherwise
const char *ModelPath( Team t );	// "models/player/terror/terror.mdl", "models/player/sas/sas.mdl"; nullptr otherwise
const char *SpawnClass( Team t );	// "info_player_deathmatch", "info_player_start"; nullptr otherwise
Team FromInt( int value );		// 1 / 2 -> the team, anything else -> Unassigned
Team FromDisplayName( const char *name );	// case-insensitive; "" / unknown / nullptr -> Unassigned; P15ci.1: "Zombie" is the Rebel slot, "Human" the Special Force slot (a Zombie match)
Team AutoAssign( int rebels, int specialForce );	// the smaller team; a tie goes to Rebel (negative counts are 0)
bool FromJoinArg( const char *arg, Team &out, bool &autoPick );	// "0" auto, "1" Rebel, "2" Special Force; false = invalid (out untouched)
bool SameTeam( Team a, Team b );	// false when either is Unassigned
// Q-C3: may `attacker` hurt `victim`? Teammates only with friendly fire; self, world (selfOrWorld) and unassigned players always.
bool CanDamage( Team attacker, Team victim, bool friendlyFire, bool selfOrWorld );
bool ShowTeamRow( bool bombDefuse, const char *teamName, int players );	// P15h: a scoreboard team row. Bomb defuse: always for Rebel and Special Force (an empty team still shows its wins), else only with a player; classic: with a player
bool CanCarryC4( Team t );	// P15d: only a Rebel carries the C4 in bomb defuse (CS: a CT never picks up the bomb); Special Force and Unassigned: false
}
