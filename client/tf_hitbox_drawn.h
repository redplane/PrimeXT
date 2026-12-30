/*
tf_hitbox_drawn.h - Tactical Force P15ct.9: the client half of the hit box measurement (test build only).
tf_dev_hitbox_shotlog 1: after the renderer posed a remote player (StudioSetupBones), the world centres of his hit boxes are kept; for every command with (random_seed & 7) == 0 or the fire button down
the boxes of the first frame drawn at or after that command are printed (TFHITBOX drawn ...), the server prints the boxes it traces for the same seed (TFHITBOX served ...), scripts\hitbox_gap.py compares.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifdef TF_DEV_TESTS
#include <studio.h>
class matrix3x4;

namespace tf_hitbox_drawn
{
void Register( void );	// the cvars tf_dev_hitbox_shotlog and tf_dev_hitbox_drawncheck
bool ShotLogOn( void );
bool DrawnCheckOn( void );
// after the renderer's bones of remote player `ent` were set up: his bones in world space, the stair smoothing that was applied to his origin (u)
void Note( int ent, const studiohdr_t *hdr, const matrix3x4 *bones, float stair );
// HUD_PostRunCmd (first run of a command)
void Command( unsigned int seed, bool attack );
// tf_dev_hitbox_aim <hit group>: turns the view onto the centre of the first drawn hit box of that group (1 head, 4 / 5 arms, 6 / 7 legs) of the remote player drawn last, with the weapon's eye; evidence only
void Aim( float viewangles[3] );
// the drawn pose of a remote player against tf_drawn_pose::Build from the renderer's own inputs: prints TFHITBOX drawncheck about once a second
void ReportCheck( int ent, const char *model, float maxDiff );
}
#endif
