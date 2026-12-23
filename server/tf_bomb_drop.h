/*
tf_bomb_drop.h - Tactical Force P15cf.1: the drop of the C4 as one event (bomb defuse rounds)
When the C4 lies on the ground (its carrier died, or he dropped it) this module starts a "drop": the Rebel humans get the centre text, the Special Force team
learns the place the first moment a Special Force player (bot or human) sees the bomb, and the bot team board (tf_bot_team) picks the fetcher and the guards.
Every Rebel bot knows the place at once (Q-B12); a Special Force bot only after the latch (no cheating knowledge for them).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "vector.h"

namespace tf_bomb_drop
{
constexpr float kDropMovedU = 64.0f;		// a resting dropped C4 that lies farther than this from where the drop began is a new drop

struct Drop
{
	int seq;		// the number of the drop this map (1 = the first)
	bool active;		// the C4 lies on the ground now
	Vector pos;		// where it lies (follows the entity while it falls)
	float since;		// gpGlobals->time of the start
	bool sfKnows;		// the Special Force team saw it (the latch lasts as long as the drop)
	int seenBy;		// the entity index of the first Special Force player who saw it (0 = none yet; bots and humans alike)
	bool gaveUp;		// the Rebel fetch was abandoned (GiveUp) until the bomb moves or is picked up
};

void Reset( void );				// map start and every round reset: no drop, no latch, no give-up
void Think( void );				// CBombDefuseMode::Think, every frame: drop / end detection, the Rebel text, the Special Force latch
const Drop &Current( void );			// active false when the bomb is not lying on the ground
bool SpecialForceKnows( void );			// active && sfKnows
void GiveUp( const char *why );			// tf_bot_team: the fetch is abandoned until the bomb moves (a new drop) or is picked up
}
