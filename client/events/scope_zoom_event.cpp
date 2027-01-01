/*
scope_zoom_event.cpp - Tactical Force P12q: the zoom click of every scoped weapon (events/scopezoom.sc)
Replaces the P11o AWP-only event. iparam1 = the weapon id; the sound path is the zoomSound of its tf_scope row.
[RGD] wpn_awp.cpp SecondaryAttack: EMIT_SOUND( CHAN_ITEM, "weapons/zoom.wav", 0.2, 2.4 ). Not a fire event: no animation,
no shell, no bullet.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "scope_zoom_event.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/tf_scope.h"

CScopeZoomEvent::CScopeZoomEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CScopeZoomEvent::Execute()
{
	const tf_scope::ScopeDef *row = tf_scope::ScopeFor( m_arguments->iparam1, (tf_weapon_attach::ItemId)m_arguments->iparam2 );	// P15db.5: iparam2 = the Scope item code (0 for a scoped weapon)
	if( !row )
	{
		ALERT( at_aiconsole, "TFSOUND scopezoom unknown id=%d\n", m_arguments->iparam1 );
		return;
	}
	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", row->zoomSound, m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_ITEM, row->zoomSound, 0.2f, 2.4f, 0, PITCH_NORM );
}
