/*
tf_delayed_shells.cpp - Tactical Force P11o: delayed shell ejection (see tf_delayed_shells.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_delayed_shells.h"
#include "hud.h"
#include "utils.h"
#include "const.h"
#include "event_api.h"
#include "cl_entity.h"
#include "matrix.h"
#include "events/game_event_utils.h"
#include "weapon_predicting_context.h"

namespace tf_delayed_shells
{
namespace
{
Pending g_queue[kCapacity];
int g_count = 0;
}

void Queue( int entindex, double now, float delay, const char *model, int soundType )
{
	if( g_count == kCapacity )
	{
		for( int i = 1; i < kCapacity; i++ )
			g_queue[i - 1] = g_queue[i];
		g_count--;
	}
	g_queue[g_count].entindex = entindex;
	g_queue[g_count].due = now + ( delay > 0.0f ? (double)delay : 0.0 );
	g_queue[g_count].model = model;
	g_queue[g_count].soundType = soundType;
	g_count++;
}

int TakeDue( double now, Pending *out, int maxOut )
{
	int taken = 0, kept = 0;
	for( int i = 0; i < g_count; i++ )
	{
		if( g_queue[i].due <= now && taken < maxOut )
			out[taken++] = g_queue[i];
		else
			g_queue[kept++] = g_queue[i];
	}
	g_count = kept;
	return taken;
}

int Count( void ) { return g_count; }

void Clear( void ) { g_count = 0; }

void Process( double now )
{
	if( g_count == 0 )
		return;

	Pending due[kCapacity];
	const int n = TakeDue( now, due, kCapacity );
	for( int i = 0; i < n; i++ )
	{
		const int idx = due[i].entindex;
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( idx );
		cl_entity_t *localPlayer = gEngfuncs.GetLocalPlayer();
		const bool local = localPlayer && idx == localPlayer->index;

		// the shooter is gone or dead: no shell
		if( !ent || !ent->player || ( local && CL_IsDead( )))
		{
			ALERT( at_aiconsole, "TFSHELL due ent=%d skipped (gone or dead)\n", idx );
			continue;
		}

		Vector origin, angles, velocity;
		if( local )
		{
			float vh[3] = { 0, 0, 0 };
			gEngfuncs.pEventAPI->EV_LocalPlayerViewheight( vh );
			origin = Vector( ent->origin ) + Vector( vh[0], vh[1], vh[2] );
			float va[3];
			gEngfuncs.GetViewAngles( va );
			angles = Vector( va[0], va[1], va[2] );
			TF_GetViewVelocity( velocity );
		}
		else
		{
			origin = Vector( ent->origin ) + Vector( 0, 0, ent->curstate.usehull == 1 ? 12.0f : 17.0f );
			angles = Vector( ent->angles[0] * 3.0f, ent->angles[1], ent->angles[2] );	// player models store a third of the pitch
			velocity = Vector( ent->curstate.velocity );
		}

		matrix3x3 cameraMatrix( angles );
		Vector up = cameraMatrix.GetUp();
		Vector right = -cameraMatrix.GetRight();	// the true right of the shooter (P11g)
		Vector forward = cameraMatrix.GetForward();
		Vector shellVelocity = velocity + right * gEngfuncs.pfnRandomFloat( 50, 70 ) + up * gEngfuncs.pfnRandomFloat( 100, 150 ) + forward * 25.0f;
		Vector shellOrigin = origin + up * -12.0f + forward * 20.0f + right * 4.0f;

		const int modelIndex = gEngfuncs.pEventAPI->EV_FindModelIndex( due[i].model );
		ALERT( at_aiconsole, "TFSHELL eject ent=%d t=%.3f late=%.3f\n", idx, (float)now, (float)( now - due[i].due ));
		GameEventUtils::EjectBrass( shellOrigin, angles, shellVelocity, modelIndex, due[i].soundType );
	}
}
}
