/*
tf_nemesis_rules.h - Tactical Force P15cs.1: the pure rules of the Nemesis round
Compiled into the client DLL (the self-test, the HUD) and the server DLL. No engine calls. See TACTICAL_FORCE.md "Nemesis round (P15cs.1)".

In a Nemesis round the pick at the end of the countdown makes a few players (the first-zombie count) nemeses: super zombies on the Zombie side with 10000 HP, a hand that never infects but does
double knife damage, a half shove and no stagger. Every other living player stays a human with his own loadout and the normal magazines. There is no ordinary zombie: a killed human or nemesis
stays dead until the next round.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_round_rules.h"
#include "tf_zombie_rules.h"

namespace tf_nemesis_rules
{
constexpr int kNemesisHealth = 10000, kNemesisHealPercent = 75;
constexpr float kPickTextSeconds = 3.0f;			// "You are the NEMESIS" / "The Nemesis has appeared"

// 0 below 2 living players, 1 for 2-8, 2 for 9-15, 3 for 16-29, 4 from 30 (the first-zombie rule)
int NemesisCount( int living );
// the PickFirstZombies rule: `count` of the n candidates without repeats, a candidate named in previous[] skipped while enough others remain; rolls[k] in [0, 1); returns how many
int PickNemeses( const int *candidates, int n, int count, const int *previous, int nPrevious, const float *rolls, int *out );
// a nemesis never infects
bool InfectsOnHit( void );
// a zombie (nemesis) on a human may hurt; a human on a nemesis yes; the same side never; self yes; a side that is none: the default (true), all as tf_zombie_rules::SidesMayHurt
bool SidesMayHurt( int attackerTeam, int victimTeam, bool self );
// before the pick exactly tf_zombie_rules::DecideZombie; picked and no human alive -> Zombie / HumansKilled; picked and no nemesis alive -> Human / ZombiesEliminated; the clock out with a
// human alive -> Human / TimeUp. `humans*` count the Human side, `zombies*` the Zombie side (the nemeses).
tf_round_rules::Decision Decide( const tf_zombie_rules::ZombieCounts &c, bool clockExpired );
// wire phase 1 with left >= 1: "Nemesis appears in <left>"; everything else tf_zombie_rules::CentreText. Returns the length.
int CentreText( int wirePhase, int left, char *buf, int size );
// at the pick a living nemesis sees "You are the NEMESIS", a living human "The Nemesis has appeared"; nullptr for a spectator or a dead player
const char *PickText( bool isZombie, bool alive );
// the scoreboard name of a side in a Nemesis round: team 1 "Nemesis", team 2 "Human", anything else ""
const char *SideLabel( int team );
// the overhead tag of a player: "Nemesis <name>" for a nemesis, the name for anybody else; always terminated; returns the length (0 and "" for a bad buffer)
int TagName( const char *name, bool nemesis, char *out, int size );
}
