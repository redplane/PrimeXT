/*
hkusp_fire_event.cpp - Tactical Force P11c: the HK USP fire event (events/hkusp.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
Fire sound: [CSC] cs16-client event_usp.cpp / events.h:59: volume 1.0, ATTN_NORM, pitch 94 + rand(0..15).
The view model's muzzle flash comes from the model's own event 5001, so no extra flash is spawned for the local player.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hkusp_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/hk_usp.h"

CHKUSPFireEvent::CHKUSPFireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CHKUSPFireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	matrix3x3 cameraMatrix(GetAngles());
	Vector up = cameraMatrix.GetUp();
	// matrix3x3::GetRight() is the Quake +Y axis = the shooter's left; the shell goes to the true right (TF P11g; P15p: the offsets are in hk_usp.h)
	Vector right = -cameraMatrix.GetRight();
	Vector forward = cameraMatrix.GetForward();
	Vector shellVelocity = GetVelocity() + right * gEngfuncs.pfnRandomFloat(50, 70) + up * gEngfuncs.pfnRandomFloat(100, 150) + forward * 25.0f;
	Vector shellOrigin = GetOrigin() + up * HKUSP_SHELL_UP + forward * HKUSP_SHELL_FORWARD + right * HKUSP_SHELL_RIGHT;

	EjectShell(shellOrigin, GetAngles(), shellVelocity, "models/shell.mdl", TE_BOUNCE_SHELL);	// P11h: skipped when the weapon ejects no shells
	GameEventUtils::FireBullet(m_arguments->entindex, IsEventLocal(), cameraMatrix, GetOrigin(), GetShootDirection(cameraMatrix), 1);
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, TF_WEAPON_FIRE_SOUND( HKUSP_CODE ), VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}

Vector CHKUSPFireEvent::GetShootDirection(const matrix3x3 &camera) const
{
	return camera.GetForward() + m_arguments->fparam1 * camera.GetRight() + m_arguments->fparam2 * camera.GetUp();
}
