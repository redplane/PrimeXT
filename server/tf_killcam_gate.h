/*
tf_killcam_gate.h - Tactical Force P15ca.18.3: a killcam shows only the past (server side)
While a killcam plays for a client, nothing the live game does reaches him: the engine's sound and temp-entity messages are filtered by the position of each client's
entity (SV_CheckClientVisiblity), and tf_killcam_gate wraps the game's own engine calls (EMIT_SOUND, MESSAGE_BEGIN / END) so that the watcher's entity is parked outside the
world (in no vis cluster) for the length of the call. A temp entity sent to everybody is split into one message per client that does not watch. The watcher's voice
chat listening is switched off. Live entities are dropped from his packets in AddToFullPack. The engine is stock; the wrapping is done on the game's own copy of the
engine function table (g_engfuncs). Pure rules: game_shared/tf_killcam.*.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

struct edict_s;

namespace tf_killcam_gate
{
void Install( void );					// GiveFnptrsToDll: wrap the engine functions in g_engfuncs
bool DropsEntity( const edict_s *ent, const edict_s *host );	// AddToFullPack: true = this live entity is not sent to this client (a killcam is running for him)
void PmMove( struct playermove_s *ppmove, int server );	// pfnPM_Move: PM_Move with the movement sounds held back from a watcher
void Reset( void );					// a new level: the deferred messages are dropped
void Frame( void );
#ifdef TF_DEV_TESTS
void RegisterDev( void );					// tf_dev_killcam_present
#endif					// StartFrame: voice listening, the one-line summary
}
