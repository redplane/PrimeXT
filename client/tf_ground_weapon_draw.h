/*
tf_ground_weapon_draw.h - Tactical Force P13p: the client side of the weapon lying in the world (see game_shared/weapons/tf_ground_weapon.h)
The server sends a floor item with the weapon's p_ model and the weapon id in entity_state_t::iuser2 (tf_ground_weapon::MakeTag). The renderer (gl_studio_draw.cpp:
StudioSetUpTransform and StudioComputeBBox) multiplies the item's root matrix by the weapon's ground row, so the gun lies on its side on the floor, centred on the item's origin.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

struct cl_entity_s;

void TF_GroundWeapon_Init( void );		// cvars and dev commands (HUD_Init)
void TF_GroundWeapon_VidInit( void );		// clear the automatic-row cache and the once flags (HUD_VidInit, after R_VidInit)
void TF_GroundWeapon_Prepare( struct cl_entity_s *e );	// from HUD_AddEntity: computes and caches the automatic row of a tagged item (never inside the studio draw)
// true when `e` is a tagged floor item with a studio model; fills the row to apply in the entity frame (file, dev override or automatic)
bool TF_GroundWeapon_GetPlacement( struct cl_entity_s *e, float origin[3], float angles[3] );
#ifdef TF_DEV_TESTS
// P15ca.11: how far attachment 0 of a weapon's installed v_ model is from the farthest mesh vertex along +x (the barrel tip) over every frame of its shoot sequences and in the idle
// pose. Returns false when the model is not installed or not posed. `worst` = the largest 3D distance, at `worstSeq` / `worstFrame`; `idle` = the distance in sequence 0 frame 0;
// `ahead` = how far attachment 0 is beyond the tip along +x at the worst frame (negative: behind it).
bool TF_MuzzleAudit( const char *code, float &worst, int &worstSeq, int &worstFrame, float &idle, float &ahead );
#endif
