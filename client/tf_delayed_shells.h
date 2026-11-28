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

struct Pending { int entindex; double due; const char *model; int soundType; };

void Queue( int entindex, double now, float delay, const char *model, int soundType );	// a negative delay is due at once
int  TakeDue( double now, Pending *out, int maxOut );	// due entries in queue order, removed from the queue; returns the count
int  Count( void );
void Clear( void );					// map change / VidInit
void Process( double now );				// per client frame: spawn the shell of every due entry (TE_BOUNCE_SHELL)
}
