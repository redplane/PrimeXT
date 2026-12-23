/*
tf_bomb_vis.h - Tactical Force P15e (design 3.9): who may know where the bomb is
Rebels always know. A Special Force client may only know the bomb's position while a living Special Force player sees it (the radar's own spotting test) or
is defusing it. Every path that carries the position follows this answer: the entity in AddToFullPack, the TFBombSnd sounds, the blink, and (P15i) the radar.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBaseEntity;
class CBasePlayer;

namespace tf_bomb_vis
{
enum class Kind : int { Carried = 0, Dropped = 1, Planted = 2 };	// Dropped / Planted = CBaseEntity::TF_BombKind() 1 / 2

void Reset( void );			// map start
void Update( void );			// every frame; the answers are recomputed at most every 0.1 s
bool SpecialForceSees( Kind k );	// a living Special Force player sees a bomb of that kind (the last computed answer)
int SeenBy( Kind k );			// P15cf.1: the entity index of the first living Special Force player who sees it (bot or human), 0 = nobody
// may this client know the position of a bomb of that kind? Classic mode (no teams): always true (the anti-wallhack rule of P13q decides alone)
bool AllowsClient( CBasePlayer *client, Kind k );
// P15i (the radar): the bomb that exists right now, in bomb defuse only. Planted (not yet blown) wins over dropped, dropped over carried.
// ent = the planted bomb or the weaponbox / map C4 (Planted, Dropped), null for Carried; carrier = the living Rebel holding the C4 (Carried), else null.
bool Current( CBaseEntity *&ent, Kind &kind, CBasePlayer *&carrier );
// AddToFullPack: may this client be sent the entity (its TF_BombKind() is 1 or 2)? Other entities: true.
bool AllowsEntity( CBaseEntity *ent, CBasePlayer *client );
// the planted bomb was packed for this client at this time (B4: the blink goes only to clients that were sent the entity)
void NoteSent( int clientIndex, float now );
bool WasSent( int clientIndex, float now );
const char *KindName( Kind k );
}
