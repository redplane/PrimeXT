/*
tf_delayed_shells.h - Tactical Force P11o: shells that leave the weapon some time after the shot (the AWP bolt, 0.55 s)
The queue and TakeDue are pure (self-tested); Process spawns the shell from the pose of the shooter at the due time, so a
running shooter does not leave it behind.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_delayed_shells
{
constexpr int kCapacity = 16;	// the oldest entry is dropped when full

struct Pending { int entindex; double due; const char *model; int soundType; int weaponKey; };

void Queue( int entindex, double now, float delay, const char *model, int soundType, int weaponKey = 0 );	// weaponKey: the shooter's curstate.weaponmodel at the shot (P15cc.3); a negative delay is due at once
int  TakeDue( double now, Pending *out, int maxOut );	// due entries in queue order, removed from the queue; returns the count
int  Count( void );
// P15cc.3: what the client knows of a remote shooter now (his entity), as the pure rule's input. weaponKey 0 = unknown (no comparison).
// why (optional, static string) names the reason a casing is refused: "gone", "not-drawn", "shadow", "dead", "switched"; NULL when allowed.
bool RemoteShooterAllowsCasing( const struct cl_entity_s *ent, int weaponKey, const char **why );
int  ShooterWeaponKey( const struct cl_entity_s *ent );	// the shooter's curstate.weaponmodel (0 when none)
void Clear( void );					// map change / VidInit
void Process( double now );				// per client frame: spawn the shell of every due entry (TE_BOUNCE_SHELL)
}
