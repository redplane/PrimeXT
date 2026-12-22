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
#include "weapons/tf_shells.h"
#include "weapons/tf_occlusion.h"

namespace tf_delayed_shells
{
namespace
{
Pending g_queue[kCapacity];
int g_count = 0;
}

void Queue( int entindex, double now, float delay, const char *model, int soundType, int weaponKey )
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
	g_queue[g_count].weaponKey = weaponKey;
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

int ShooterWeaponKey( const cl_entity_t *ent )
{
	return ent ? ent->curstate.weaponmodel : 0;
}

bool RemoteShooterAllowsCasing( const cl_entity_t *ent, int weaponKey, const char **why )
{
	const char *reason = NULL;
	tf_shells::ShooterView v = { false, false, false, true, true };
	if( !ent || !ent->player )
		reason = "gone";
	else
	{
		v.inPacket = ent->curstate.messagenum == r_currentMessageNum;
		v.shadowOnly = ent->curstate.renderfx == tf_occlusion::kRenderFxTfShadowOnly;
		v.alive = weaponKey == 0 || ent->curstate.weaponmodel != 0;	// a killed player's weapon model is cleared (CBasePlayer::Killed holsters it)
		v.sameWeapon = weaponKey == 0 || ent->curstate.weaponmodel == weaponKey;
		if( !tf_shells::CasingAllowed( v ))
			reason = !v.inPacket ? "not-drawn" : v.shadowOnly ? "shadow" : !v.alive ? "dead" : "switched";
	}
	if( why ) *why = reason;
	return reason == NULL;
}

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

		// P15cc.3: only a weapon the client draws firing makes a casing. The local player is always drawn (his view model); a remote shooter
		// must still be in the current packet, not shadow-only, alive and holding the weapon that fired.
		const char *why = NULL;
		if( local )
		{
			if( !ent || !ent->player || CL_IsDead( ))
				why = "gone";
		}
		else
			RemoteShooterAllowsCasing( ent, due[i].weaponKey, &why );
		if( why )
		{
			ALERT( at_aiconsole, "TFSHELL due ent=%d skipped why=%s\n", idx, why );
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
			angles = Vector( tf_shells::RemoteViewPitch( ent->angles[0] ), ent->angles[1], ent->angles[2] );	// networked pitch is -v_angle / 3 (P15cc.3 sign fix)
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
		ALERT( at_aiconsole, "TFSHELL make ent=%d local=%d at=(%.0f %.0f %.0f) shooter=(%.0f %.0f %.0f) dist=%.0f\n", idx, local ? 1 : 0, shellOrigin.x, shellOrigin.y, shellOrigin.z, origin.x, origin.y, origin.z, ( shellOrigin - origin ).Length());
		GameEventUtils::EjectBrass( shellOrigin, angles, shellVelocity, modelIndex, due[i].soundType );
	}
}
}
