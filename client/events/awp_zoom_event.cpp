/*
awp_zoom_event.cpp - Tactical Force P11o: the AWP zoom click (events/awpzoom.sc)
[RGD] wpn_awp.cpp SecondaryAttack: EMIT_SOUND( CHAN_ITEM, "weapons/zoom.wav", 0.2, 2.4 ). Not a fire event: no animation,
no shell, no bullet.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "awp_zoom_event.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/awp.h"

CAWPZoomEvent::CAWPZoomEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CAWPZoomEvent::Execute()
{
	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", TF_WEAPON_SOUND( AWP_CODE, "zoom" ), m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_ITEM, TF_WEAPON_SOUND( AWP_CODE, "zoom" ), 0.2f, 2.4f, 0, PITCH_NORM );
}
