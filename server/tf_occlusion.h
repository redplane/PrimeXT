/*
tf_occlusion.h - Tactical Force P13q: anti-wallhack, the server side (see game_shared/weapons/tf_occlusion.h)
AddToFullPack asks TF_Occlusion_Decide for every (client, entity) pair of a culled class (players and items lying in the world): Culled = not sent,
ShadowOnly = sent with renderfx 73 (the client draws only his shadow), Full = sent as before. SetupVisibility records each client's view.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "weapons/tf_occlusion.h"

#define TF_HOSTFLAG_MERGE_VISIBILITY	(1<<1)	// = the engine's SVF_MERGE_VISIBILITY (engine/server/server.h): the portal camera pass

struct edict_s;
class CBaseEntity;
class Vector;

void TF_Occlusion_RegisterCvars( void );
void TF_Occlusion_Reset( int maxClients, int maxEntities );	// ServerActivate
void TF_Occlusion_Shutdown( void );				// ServerDeactivate
void TF_Occlusion_StartFrame( void );				// StartFrame: the trace counter, the debug summary
// SetupVisibility: the view of a client for this packet (main pass only, not the portal pass)
void TF_Occlusion_SetView( struct edict_s *pClient, struct edict_s *pViewEntity, const Vector &viewOrigin );
// P15ck.6: the view origin SetView recorded for this client's packet (the fog cull measures from it); false before the first packet
bool TF_Occlusion_ViewOrigin( struct edict_s *host, Vector &out );
tf_occlusion::Decision TF_Occlusion_Decide( struct edict_s *ent, CBaseEntity *pEntity, struct edict_s *host, int hostflags, const unsigned char *pSet );
#ifdef TF_DEV_TESTS
int TF_Occlusion_LastDecision( int hostIdx, int entIdx );	// P15cm.3 test: -1 never decided, else the tf_occlusion::Decision of the last packet
#endif
// P15ca.14: the P13q line test between a recorded eye and a recorded player box, for the killcam build; `traces` (optional) receives the number of traces made
bool TF_Occlusion_ClearLine( const Vector &eye, const Vector &absmin, const Vector &absmax, const Vector &head, edict_t *ignore, int *traces = nullptr );
void TF_Occlusion_StoreLerp( struct edict_s *player, int lerpMsec );	// CmdStart
