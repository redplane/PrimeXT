/*
tf_back_weapon_draw.h - Tactical Force P13e: the client side of the back weapon (see game_shared/weapons/tf_back_weapon.h)
One persistent cl_entity_t per player slot is added every frame as a MOVETYPE_FOLLOW entity with the weapon's p_ model (P13h; the w_ stays the floor and armoury model); the renderer's follow branch
(gl_studio_draw.cpp, AddStudioModelToDrawList) places it on the parent's anchor bone through TF_BackWeapon_GetPlacement.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

struct cl_entity_s;
#include "studio.h"
#include "weapons/tf_back_weapon.h"
#include "tf_back_fit.h"


void TF_BackWeapon_Init( void );		// cvars (HUD_Init)
void TF_BackWeapon_VidInit( void );		// clear the slots and the model cache (HUD_VidInit, after R_VidInit)
void TF_BackWeapon_CreateEntities( void );	// from HUD_CreateEntities
bool TF_BackWeapon_IsBackEntity( const struct cl_entity_s *e );
void TF_BackWeapon_GetPlacement( const struct cl_entity_s *e, float origin[3], float angles[3] );	// the row of the entity's weapon (a dev override when set)
int TF_BackWeapon_FindAnchorBone( const studiohdr_t *hdr, const char **foundName );		// index of the first anchor bone in the model, -1 when none

// P13h: the sling rows. ApplyRowOverride: a row just solved by tf_dev_backweapon_solve replaces the table row for this session (TF_DEV_TESTS builds; a no-op otherwise).
void TF_BackWeapon_ApplyRowOverride( int weaponId, tf_back_weapon::SlingRow2 &row );
#ifdef TF_DEV_TESTS
bool TF_BackWeapon_SolveRequested( int weaponId );	// tf_dev_backweapon_solve [all|<code>] is pending for this weapon id
void TF_BackWeapon_SolveDone( int weaponId, const tf_back_weapon::SlingRow2 &row, const tf_back_fit::SolveReport &rep );	// logs and appends the row to <mod>/backweapon_rows.txt
#endif
