/*
tf_killcam_client.h - Tactical Force P15ca.14: the killcam (client side)
The server streams a recorded window (TFKillcam message, game_shared/tf_killcam.h); this module keeps it, plays it through the killer's eyes (view, view model, puppets of
the players the killer saw, shot sounds and flashes) and draws the banner. It is active between the server's Play and Stop messages.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

struct ref_params_s;
struct cl_entity_s;

namespace tf_killcam_client
{
void Init( void );					// HOOK the TFKillcam message
void Reset( void );					// a new level / connection
bool Active( void );					// playing now
bool HidesHud( void );					// the normal HUD is replaced by the banner
void CalcRefdef( struct ref_params_s *pparams );	// the eye and the view model of the killer
void CreateEntities( void );				// HUD_CreateEntities: puppets and shot effects
bool SuppressEntity( int type, const struct cl_entity_s *ent );	// HUD_AddEntity: true = do not draw (the live players)
void DrawBanner( void );				// instead of the HUD
#ifdef TF_DEV_TESTS
bool DebugSmooth( void );	// test build: tf_dev_killcam_smooth 1 brings the old stair smoothing back
float DebugSampleZ( int slot );	// P15ca.18.1: the recorded origin z the puppet of this slot was given this frame
#endif
}
