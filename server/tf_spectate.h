/*
tf_spectate.h - Tactical Force P15ca.15: the spectator mode of a dead player in a team round (server side)
A dead human who cannot respawn watches the living players the server setting tf_spectate_mode allows (team / all / free), in first person, chase
or (free look only) a free camera. The rules are pure (game_shared/tf_spectate_rules.h); this file applies them to the players.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBasePlayer;
struct clientdata_s;

namespace tf_spectate
{
void RegisterCvars( void );	// tf_spectate_mode (server cvar, "team")
bool MayStart( CBasePlayer *pl, float holdUntil );	// the start rule: a dead human in a team round mode who cannot respawn, StartDue( now, diedAt, holdUntil )
void Start( CBasePlayer *pl );	// the first target by the killer / nearest rule
void Think( CBasePlayer *pl );	// PostThink of a spectator: buttons, target death, follow
void Stop( CBasePlayer *pl, const char *why );	// Spawn, disconnect
bool IsSpectating( const CBasePlayer *pl );
int WatchedPlayer( const CBasePlayer *pl );	// P15cg.2: the target index while spectating in the in-eye or chase view, else 0
void FillClientData( const CBasePlayer *pl, struct clientdata_s *cd );	// UpdateClientData: iuser1 / iuser2 and, in first person, the target's view model, animation and fov
void MirrorWeaponAnim( CBasePlayer *watched, int anim, int body );	// the watched player's view model animation also plays on his first-person spectators
void OnDisconnect( CBasePlayer *pl );
#ifdef TF_DEV_TESTS
void RegisterDevCommands( void );	// tf_test_spectate
#endif
}
