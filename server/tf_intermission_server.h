/*
tf_intermission_server.h - the intermission spots on the server (Tactical Force P15be.1)

Every info_intermission is sent to every client as an invisible entity (no model, EF_NODRAW, EFLAG_INTERMISSION) whatever the PVS, so the client can choose its intermission view
(client/tf_intermission_view.h). Nothing is drawn at a spot; only players, items and the bomb go through the anti-wallhack culling (P13q), and the spot branch of AddToFullPack touches only
info_intermission edicts. LogBegin() writes the TFINTERMISSION server line at each intermission start.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

struct entity_state_s;
struct edict_s;
class CBasePlayer;

namespace tf_intermission_server
{
// ent valid, effects == EF_NODRAW, modelindex == 0, class name info_intermission (in that order, the cheap tests first)
bool IsSpot( const edict_s *ent );

// fills the entity state sent for a spot (D5: modelindex 0, EF_NODRAW, EFLAG_INTERMISSION, SOLID_NOT, MOVETYPE_NONE, origin and view angles); returns 1
int FillSpotState( entity_state_s *state, int e, edict_s *ent );

// info_intermission entities in the world
int CountSpots( void );

// "TFINTERMISSION server begin rules=<multiplay|singleplay> mode=<mode name> map=<map> spots=<n>"
void LogBegin( void );

// P15bi.2: a player who spawns while the match is over is held until the map change (tf_intermission_join.h)
bool HoldsNewPlayers( void );			// g_fGameOver
void PlaceHeld( CBasePlayer *pl );		// a spawn point (no occupancy test, no telefrag); sets m_bTfIntermissionHeld and m_vecTfHoldOrigin
void Hold( CBasePlayer *pl );			// no items, not drawn, not solid, no movement; SVC_INTERMISSION to a human; the TFINTERMISSION join line
bool IsHeld( const CBasePlayer *pl );
void JoinerThink( CBasePlayer *pl );	// PreThink of an intermission frame: the deferred HUD start

#ifdef TF_DEV_TESTS
void DevFrame( void );					// StartFrame: the staged part of tf_test_intermission_join
void OnClientConnect( edict_s *ent );	// cvar tf_dev_intermission_on_connect: the next human client's connect ends the match
void RegisterDevCommands( void );	// tf_dev_match_end, tf_dev_intermission_spot, cvar tf_dev_intermission_autospots, tf_test_intermission
void OnServerActivate( void );		// creates the autospots
#endif
}
