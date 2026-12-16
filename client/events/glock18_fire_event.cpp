/*
glock18_fire_event.cpp - Tactical Force P14m: the Glock 18 fire event (events/glock18.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
The shell starts at the muzzle point (the model's attachment 1 equals attachment 0, design 2.1; accepted by the human).
The view model's muzzle flash comes from the model's own event 5001, so no extra flash is spawned for the local player.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "glock18_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/glock18.h"

CGlock18FireEvent::CGlock18FireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CGlock18FireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	matrix3x3 cameraMatrix(GetAngles());
	Vector up = cameraMatrix.GetUp();
	// matrix3x3::GetRight() is the Quake +Y axis = the shooter's left; the shell goes to the true right (TF P11g)
	Vector right = -cameraMatrix.GetRight();
	Vector forward = cameraMatrix.GetForward();
	Vector shellVelocity = GetVelocity() + right * gEngfuncs.pfnRandomFloat(50, 70) + up * gEngfuncs.pfnRandomFloat(100, 150) + forward * 25.0f;
	Vector shellOrigin = GetOrigin() + up * GLOCK18_SHELL_UP + forward * GLOCK18_SHELL_FORWARD + right * GLOCK18_SHELL_RIGHT;	// P15q: the offsets are in glock18.h

	EjectShell(shellOrigin, GetAngles(), shellVelocity, TF_AMMO_SHELL( GLOCK18_AMMO ), TE_BOUNCE_SHELL);	// P11h: skipped when the weapon ejects no shells
	GameEventUtils::FireBullet(m_arguments->entindex, IsEventLocal(), cameraMatrix, GetOrigin(), GetShootDirection(cameraMatrix), 1);
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, TF_WEAPON_FIRE_SOUND( GLOCK18_CODE ), VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}

Vector CGlock18FireEvent::GetShootDirection(const matrix3x3 &camera) const
{
	return camera.GetForward() + m_arguments->fparam1 * camera.GetRight() + m_arguments->fparam2 * camera.GetUp();
}
