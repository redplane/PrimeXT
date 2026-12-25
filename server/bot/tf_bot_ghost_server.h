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
void OnSfKilledByGhost( const Vector &where, float now );	// P15cl.3: a Special Force player killed by a ghost there (probe evidence for the bots within 15 m for 20 s)
bool SfDeathNear( const Vector &from, float now, Vector &at );	// P15cl.3: the nearest such death within 15 m and 20 s
void ResetDeaths( void );
void OnFlashBurst( const Vector &center, int thrower, float radiusU, float effectTime );	// P15cl.4 (D1): a flashbang burst of a Ghost match: stored (a ring of 4) for the ghost bots to guess from
// P15cl.5: the ghost groups (living ghosts, bots and humans, each within 8 m of another member), rebuilt by Frame twice a second; P15cl.6 reads them too
int GroupOf( int entindex );			// the group id (0..) of a living ghost, -1 none
int GroupSize( int group );			// the living ghosts of the group (0 for an unknown id)
int GroupMembers( int group, int *out, int maxOut );	// the entity indices of the members, returns the count
bool GroupKnows( int group, int sf, float now, Vector &pos );	// a member's fresh memory (Seen / LastSeen / Heard) of this Special Force player: where; the members' memories are only read
bool GroupFlashBusy( int group, float now, int exceptEnt );	// a member other than exceptEnt has a flashbang on the way (asked, in the air)
void RefreshGroups( void );		// rebuild the groups now (Frame does it every 0.5 s; the live checks call it after they place a bot)
void NoteGroupFlash( int entindex, float until );		// this ghost's flashbang is on the way until `until` (0 = no longer)
// P15cl.6: a wounded ghost bot's group orders: every other ghost BOT of his group (humans are counted, never commanded) gets the order at its next 10 Hz step. The member list is taken at the call (a later rebuild cannot lose it)
void OrderGroupFlee( int issuerEnt, float now, const Vector *from, int n );	// the group flees too (each to its own spot), remembering `from` (where the Special Force players were) for the later attack
void OrderGroupAttack( int issuerEnt, float now, int target, int teammates, int enemies );	// the group charges this Special Force player
int SfAwareOf( int ghostIndex );	// D9.10: the Special Force bots that notice this ghost now (D9.3) or are in Attack on him
}
