/*
tf_zombie_server.h - Tactical Force P15ci.1: the server side of the Zombie game play
Zombie is a mode of its own (tf_game_mode::Mode::Zombie, CZombieMode, `tf_mode zombie`): two sides on the two player team numbers (Human = 2, the Special Force slot; Zombie = 1, the Rebel
slot) and the look a human chose (Rebel or Special Force) kept apart in CBasePlayer::m_tfLookTeam. See TACTICAL_FORCE.md "Zombie game play (P15ci)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_loadout_choice.h"
#include "tf_teams.h"

class CBasePlayer;

namespace tf_zombie_server
{
void BeginMap( const tf_game_mode::Resolution &res );	// InstallGameRules, once per map: remembers the resolution and logs "TFZOMBIE match=on|off map=<map>"
bool MatchOn( void );	// a Zombie match is running (multiplayer, tf_mode zombie, a de_ / cs_ / as_ / zm_ map): the one question every Zombie rule asks
bool IsHuman( const CBasePlayer *pl );	// MatchOn and the player is on the Human side
bool IsZombie( const CBasePlayer *pl );	// MatchOn and the player is on the Zombie side (no zombie exists before P15ci.2)
tf_teams::Team LookTeam( const CBasePlayer *pl );	// the look a player chose (Rebel or Special Force); Unassigned outside a Zombie match or before he chose
const char *GameDescription( void );	// "Tactical Force - Zombie"
// Z25: Equip: a human of a Zombie match gets his loadout without a shield (tf_zombie_rules::FilterHumanLoadout); logs "TFZOMBIE equip player=<n> removed=<classes>". False (loadout untouched, no log) outside a match
// or when nothing was removed.
bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l );
}

#ifdef TF_DEV_TESTS
void TF_Zombie_RegisterTest( void );	// server/tf_zombie_test.cpp: tf_test_zombie
#endif
