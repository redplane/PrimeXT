/*
tf_bot_ghost_server.h - Tactical Force P15cf.9: the server side of the Special Force bots' hunt for ghosts (not tf_bot_ghost.h: "bot/tf_bot_ghost.h" is the pure header)
The footstep cues (D9.5) and the awareness count P15cf.10 reads (D9.10). The per-bot state and the check / attack steps are CTfBot members (tf_bot_ghost_run.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_ghost_bot
{
void Frame( void );		// D9.5: every server frame of a Ghost match, a cue for each Special Force bot that hears a running ghost
int SfSeenBy( int ghostIndex, float now );	// P15cf.10 (D10.8 "seen"): the Special Force bots that notice him now plus the human Special Force players who have him (moving) in view
int SfAware( int ghostIndex, float now );	// P15cf.10 (D10.8 "aware"): SfAwareOf plus the human part
void OnFlashBurst( const Vector &center, int thrower, float radiusU, float effectTime );	// P15cl.4 (D1): a flashbang burst of a Ghost match: stored (a ring of 4) for the ghost bots to guess from
int SfAwareOf( int ghostIndex );	// D9.10: the Special Force bots that notice this ghost now (D9.3) or are in Attack on him
}
