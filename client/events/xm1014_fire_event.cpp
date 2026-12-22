/*
xm1014_fire_event.cpp - Tactical Force P14l: the XM1014 fire event (events/xm1014.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
Fire sound: the same values as the USP and AWP events (volume 1.0, ATTN_NORM, pitch 94 + rand(0..15)), following the [CSC]
cs16-client PLAY_EVENT_SOUND macro (event_xm1014.cpp:55). There is NO tracer: CS draws none for the XM1014 and p_xm1014 has no muzzle
attachment for other players (design R3); impact decals and sounds come from the server. The shell is queued with a negative delay,
so it is spawned at once from the shooter pose (D6: semi-automatic, no pump delay).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "xm1014_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "tf_delayed_shells.h"
#include "weapons/xm1014.h"

CXM1014FireEvent::CXM1014FireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CXM1014FireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	// P11h flag: with false nothing is queued
	const bool eject = ShouldEjectShell();
	ALERT(at_aiconsole, "TFSHELL %s ent=%d t=%.3f\n", eject ? "queue" : "skip", m_arguments->entindex, gEngfuncs.GetClientTime());
	if (eject)
		tf_delayed_shells::Queue( m_arguments->entindex, gEngfuncs.GetClientTime(), -1.0f, TF_AMMO_SHELL( "12gauge" ), TE_BOUNCE_SHOTSHELL, tf_delayed_shells::ShooterWeaponKey( gEngfuncs.GetEntityByIndex( m_arguments->entindex )) );

	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", TF_WEAPON_FIRE_SOUND( XM1014_CODE ), m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, TF_WEAPON_FIRE_SOUND( XM1014_CODE ), VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}
