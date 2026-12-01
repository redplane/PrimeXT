/*
tf_npc_ground_draw.h - Tactical Force P14n: draw-only NPC grounding on stairs and slopes, and the NPC contact shadow (client)
The rules are in game_shared/npc/tf_npc_ground_draw.h; nothing here changes a server position, a hitbox or a shot.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

struct cl_entity_s;

void TF_NpcGround_Init( void );					// cvars (HUD_Init; test build only)
void TF_NpcGroundDraw_Apply( int type, struct cl_entity_s *ent, const char *modelname );	// from HUD_AddEntity: lowers the drawn origin onto the floor
void TF_NpcContactShadow_Draw( void );				// from HUD_DrawTransparentTriangles: one soft dark blob under each NPC seen this frame
float TF_NpcGaitRootWeight( void );				// the root weight of an NPC legs layer (renderer): the constant, a test build may override it with tf_npc_gait_root
