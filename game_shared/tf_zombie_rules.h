/*
tf_zombie_rules.h - Tactical Force P15ci.1: the pure rules of the Zombie game play
Compiled into the client DLL (the self-test) and the server DLL. No engine calls. See TACTICAL_FORCE.md "Zombie game play (P15ci)".

A Zombie match has two sides, Human and Zombie, carried on the two player team numbers: Zombie = team 1 (the Rebel slot), Human = team 2 (the Special Force slot). Every team-aware
system (relationship, damage, radar, name tags, scoreboard, spectating, bots) keeps working unchanged. The look a human chose (Rebel or Special Force: his model and spawn points)
is kept apart (CBasePlayer::m_tfLookTeam).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_round_rules.h"
#include "tf_loadout_choice.h"

namespace tf_zombie_rules
{
constexpr int kZombieTeam = 1, kHumanTeam = 2;	// tf_teams::Team numbers

// Z2: de_, cs_, as_ and zm_ maps, the map-name prefix with letter case ignored; nullptr and "" false (the one rule is tf_game_mode::MapAllowsZombie)
bool MapAllowsZombie( const char *map );

const char *SideName( int team );	// 1 "Zombie", 2 "Human", anything else ""

// the players of the match by side; `selected` = the first zombies were picked (false in P15ci.1: nobody is a zombie yet, so only the clock decides)
struct ZombieCounts { int humans, humansAlive, zombies, zombiesAlive; bool selected; };
// D1.9: no player on the Human side and nobody selected -> none; selected and no human alive -> Zombie / HumansInfected; selected and no zombie alive -> Human / ZombiesEliminated;
// the clock expired with a human alive -> Human / TimeUp (a Human win, unlike the team-round draw); the clock expired with nobody picked and no human alive -> Draw / TimeUp (a round never hangs); else none. Winner::Rebel is the Zombie side, Winner::SpecialForce the Human side.
tf_round_rules::Decision DecideZombie( const ZombieCounts &c, bool clockExpired );

// Z25: no shield in a Zombie match. Clears a shield in the Primary slot (slot and count); every other slot is kept. Returns the number of slots cleared (0 or 1).
int FilterHumanLoadout( tf_loadout_choice::Loadout &l );
}
