/*
tf_survivor_rules.h - Tactical Force P15cr.4: the pure rules of the Survivor round
Compiled into the client DLL (the self-test, the HUD) and the server DLL. No engine calls. See TACTICAL_FORCE.md "Survivor round (P15cr.4)".

In a Survivor round the pick at the end of the countdown is turned around: a few players (the first-zombie count) become survivors on the Human side, every other living player becomes a
zombie in place. A survivor cannot be infected (a zombie's hand damages him like a knife), never runs out of spare ammunition and, killed, stays dead until the next round.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_round_rules.h"
#include "tf_zombie_rules.h"
#include "tf_zombie_type.h"

namespace tf_survivor_rules
{
constexpr const char *kUnlimitedPhysKey = "tfsv";	// "1" for a living survivor of a Live Survivor round, "0" otherwise
constexpr float kPickTextSeconds = 3.0f;			// "You are a SURVIVOR" / "You are a ZOMBIE"

// 0 below 2 living players, 1 for 2-8, 2 for 9-15, 3 for 16-29, 4 from 30 (the first-zombie rule)
int SurvivorCount( int living );
// the PickFirstZombies rule: `count` of the n candidates without repeats, a candidate named in previous[] skipped while enough others remain; rolls[k] in [0, 1); returns how many
int PickSurvivors( const int *candidates, int n, int count, const int *previous, int nPrevious, const float *rolls, int *out );
// Survivor: a hand never infects; Classic: tf_zombie_rules::InfectsOnHit
bool InfectsOnHit( tf_zombie_type::RoundKind k, bool phaseLive, bool attackerZombie, bool targetLivingHuman );
// Survivor: a zombie on a human may hurt (like a knife); everything else as tf_zombie_rules::SidesMayHurt (the same side never, a human on a zombie yes)
bool SidesMayHurt( tf_zombie_type::RoundKind k, int attackerTeam, int victimTeam, bool self );
// D4.6: picked (c.selected) and no survivor alive -> Zombie / SurvivorsKilled; picked and no zombie alive -> Human / ZombiesEliminated; clock out with a survivor alive -> Human / TimeUp;
// before the pick exactly tf_zombie_rules::DecideZombie. `humans*` count the Human side (the survivors), `zombies*` the Zombie side.
tf_round_rules::Decision Decide( const tf_zombie_rules::ZombieCounts &c, bool clockExpired );
// the reserve: true for the physics value "1" only
bool UnlimitedReserve( const char *physValue );
// the reserve a gun keeps: unlimited and wanted < current -> current, else wanted
int KeptReserve( int current, int wanted, bool unlimited );
// the least reserve a survivor's gun may hold so that it can fill a magazine: max( fullLoad, 1 )
int ReserveFloor( int fullLoad );
// the centre text: Survivor and wire phase 1 with left >= 1 -> "Survivors are chosen in <left>"; everything else tf_zombie_rules::CentreText. Returns the length.
int CentreText( int wirePhase, int left, tf_zombie_type::RoundKind k, char *buf, int size );
// the Mix match's second line (P15cr.4 A8): a Mix match and wire phase 1 or 2 -> RoundAnnounce( k ), else nullptr
const char *MixLine( bool mixMatch, int wirePhase, tf_zombie_type::RoundKind k );
// at the pick of a Survivor round a living player sees "You are a ZOMBIE" / "You are a SURVIVOR"; nullptr otherwise
const char *PickText( tf_zombie_type::RoundKind k, bool isZombie, bool alive );
// the scoreboard name of a side: team 1 "Zombie"; team 2 "Survivor" in a Survivor round, "Human" in a Classic one; anything else ""
const char *SideLabel( int team, tf_zombie_type::RoundKind k );
// the kill-feed icon of a kill by a living zombie ("zombie_infect", the hand); nullptr otherwise
const char *KillIcon( bool killerLivingZombie );
}
