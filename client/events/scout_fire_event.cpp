/*
scout_fire_event.cpp - Tactical Force P15ap: the Scout fire event (events/scout.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
Fire sound: the same values as the USP event (volume 1.0, ATTN_NORM, pitch 94 + rand(0..15)), which follow the [CSC] cs16-client
PLAY_EVENT_SOUND macro. The tracer starts at the muzzle (attachment 0, P11e). The shell is NOT ejected here: [RGD] wpn_scout.cpp:153
ejects it 0.56 s after the shot (m_flEjectBrass), so it is queued and spawned later by tf_delayed_shells::Process.
The view model muzzle flash comes from the model event 5001; it is not seen while zoomed (the scope hides the model).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "scout_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "tf_delayed_shells.h"
#include "weapons/scout.h"

CScoutFireEvent::CScoutFireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CScoutFireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	matrix3x3 cameraMatrix(GetAngles());

	// P11h flag: with false nothing is queued
	// P15ap: the human's shoot_empty has no bolt cycle, so the round that empties the magazine (bparam1) leaves its case in the chamber
	const bool lastRound = m_arguments->bparam1 != 0;
	const bool eject = ShouldEjectShell() && scout::QueuesShell( lastRound );
	ALERT(at_aiconsole, "TFSHELL %s ent=%d t=%.3f\n", eject ? "queue" : ( lastRound ? "skip-last" : "skip" ), m_arguments->entindex, gEngfuncs.GetClientTime());
	if (eject)
		tf_delayed_shells::Queue( m_arguments->entindex, gEngfuncs.GetClientTime(), SCOUT_SHELL_DELAY, TF_AMMO_SHELL( SCOUT_AMMO ), TE_BOUNCE_SHELL, tf_delayed_shells::ShooterWeaponKey( gEngfuncs.GetEntityByIndex( m_arguments->entindex )) );

	GameEventUtils::FireBullet(m_arguments->entindex, IsEventLocal(), cameraMatrix, GetOrigin(), GetShootDirection(cameraMatrix), 1);
	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", TF_WEAPON_FIRE_SOUND( SCOUT_CODE ), m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, TF_WEAPON_FIRE_SOUND( SCOUT_CODE ), VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}

Vector CScoutFireEvent::GetShootDirection(const matrix3x3 &camera) const
{
	return camera.GetForward() + m_arguments->fparam1 * camera.GetRight() + m_arguments->fparam2 * camera.GetUp();
}
