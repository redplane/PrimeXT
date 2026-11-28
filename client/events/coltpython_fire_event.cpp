/*
coltpython_fire_event.cpp - Tactical Force P11i: the Colt Python fire event (events/coltpython.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
Fire sound: [CSC] cs16-client event_deagle.cpp picks one of two sounds with the client's random number:
volume 1.0, ATTN_NORM, pitch 94 + rand(0..15). Each client picks its own variant (cosmetic, as in CS).
The shell goes through EjectShell() like every TF fire event; it skips, because the Colt's shell flag is false (P11h).
The view model's muzzle flash comes from the model's own event 5001, so no extra flash is spawned for the local player.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "coltpython_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/colt_python.h"

CColtPythonFireEvent::CColtPythonFireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CColtPythonFireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	matrix3x3 cameraMatrix(GetAngles());
	Vector up = cameraMatrix.GetUp();
	// matrix3x3::GetRight() is the Quake +Y axis = the shooter's left; a shell would go to the true right (TF P11g)
	Vector right = -cameraMatrix.GetRight();
	Vector forward = cameraMatrix.GetForward();
	Vector shellVelocity = GetVelocity() + right * gEngfuncs.pfnRandomFloat(50, 70) + up * gEngfuncs.pfnRandomFloat(100, 150) + forward * 25.0f;
	Vector shellOrigin = GetOrigin() + up * -12.0f + forward * 20.0f + right * 4.0f;

	EjectShell(shellOrigin, GetAngles(), shellVelocity, "models/shell.mdl", TE_BOUNCE_SHELL);	// skipped: the Colt ejects no shells
	GameEventUtils::FireBullet(m_arguments->entindex, IsEventLocal(), cameraMatrix, GetOrigin(), GetShootDirection(cameraMatrix), 1);
	const char *sound = coltpython::FireSoundForRoll( gEngfuncs.pfnRandomLong( 0, coltpython::kFireSoundCount - 1 ));
	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", sound, m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, sound, VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}

Vector CColtPythonFireEvent::GetShootDirection(const matrix3x3 &camera) const
{
	return camera.GetForward() + m_arguments->fparam1 * camera.GetRight() + m_arguments->fparam2 * camera.GetUp();
}
