/*
tf_zombie_type.h - Tactical Force P15cr.4: the type of a Zombie match (Classic, Survivor, Mix) and the kind of one round
Pure rules, compiled into the server, the client and the menu DLL (the Create Server screen and the vote, P15cr.5). No engine calls.
A Zombie match has a TYPE chosen by the host (cvar tf_zombie_type) or by the end-of-match vote (tf_zombie_type_vote); every round of it has a KIND: Classic (the infection round) or Survivor
(a few survivors who cannot be infected and never run out of spare ammunition, everybody else a zombie). Mix rolls the kind again every round, half and half. See TACTICAL_FORCE.md
"Survivor round (P15cr.4)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_zombie_type
{
enum class ZombieType : unsigned char { Classic = 0, Survivor, Nemesis, Mix, Count };	// P15cs.1: Nemesis is 2, Mix moves to 3
enum class RoundKind : unsigned char { Classic = 0, Survivor, Nemesis };
constexpr ZombieType kDefaultType = ZombieType::Classic;

const char *Word( ZombieType t );		// "classic", "survivor", "nemesis", "mix"; "" for Count
const char *Label( ZombieType t );		// "Classic", "Survivor", "Nemesis", "Mix"; ""
// a word or a label, letter case and spaces ignored ("Survivor", " MIX ", "classic"); false (out = Classic) for anything else, nullptr and ""
bool FromWord( const char *text, ZombieType &out );
ZombieType FromSaved( const char *saved );	// FromWord, else kDefaultType
// Classic -> Classic, Survivor -> Survivor, Nemesis -> Nemesis (P15cs.1), Mix: roll < 0.5 Classic, else Survivor (roll in [0, 1)); a NaN roll and Count give Classic
RoundKind RoundKindFor( ZombieType t, float roll );
const char *RoundKindWord( RoundKind k );	// "classic", "survivor", "nemesis"
const char *RoundAnnounce( RoundKind k );	// "Classic round", "Survivor round", "Nemesis round"
// "Zombie (Classic)", "Zombie (Survivor)", "Zombie (Nemesis)", "Zombie (Mix)" into out (always terminated); returns the length (0 and out "" for Count or a bad buffer)
int DisplayLabel( ZombieType t, char *out, int size );
}
