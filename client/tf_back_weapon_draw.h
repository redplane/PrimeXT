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


void TF_BackWeapon_Init( void );		// cvars (HUD_Init)
void TF_BackWeapon_VidInit( void );		// clear the slots and the model cache (HUD_VidInit, after R_VidInit)
void TF_BackWeapon_InvalidateModelHandles( void );	// P15cg.8: Mod_PrepareModelInstances: the back-weapon entities forget their renderer instance handles (they survive a map change)
void TF_BackWeapon_CreateEntities( void );	// from HUD_CreateEntities
bool TF_BackWeapon_IsBackEntity( const struct cl_entity_s *e );
void TF_BackWeapon_GetPlacement( const struct cl_entity_s *e, float origin[3], float angles[3] );	// the row of the entity's weapon (a dev override when set)
void TF_NetModel_LogPlayer( const struct cl_entity_s *e );	// P13n: tf_netmodel_debug 1: one TFNET line per change of a player entity's in-hand weaponmodel index
void TF_NetModel_LogView( int viewModelIndex );			// P13n: the same for the local viewmodel index (clientdata_t)
// P15c: the matrix the weapon hangs on, from the model's posed bones: the anchor bone itself, or (a model without Bomb but with Bip01 Spine2, i.e. sas.mdl) the virtual Bomb.
// `how` (optional) gets "bone" / "virtual-bomb". False when the model has no anchor.
class matrix3x4;
bool TF_BackWeapon_ResolveAnchor( const studiohdr_t *hdr, const matrix3x4 *bones, const char *modelName, matrix3x4 &out, const char **how );
bool TF_BackWeapon_PlayerCorrection( const char *modelName, float origin[3], float angles[3] );	// the data/players/<key>.json correction of a "models/player/<key>/<key>.mdl" (a test-build override wins); false = none
bool TF_BackWeapon_TerrorBombLocal( matrix3x4 &out );		// terror.mdl's Bomb relative to its Bip01 Spine2 (rest pose); false when terror.mdl is not installed
int TF_BackWeapon_FindAnchorBone( const studiohdr_t *hdr, const char **foundName );		// index of the first anchor bone in the model, -1 when none
