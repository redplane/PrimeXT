/*
berettam9_fire_event.cpp - Tactical Force P15ca.8: the Beretta M9 fire event (events/berettam9.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
The view model's muzzle flash comes from the model's own event 5001, so no extra flash is spawned for the local player.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "berettam9_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/beretta_m9.h"
#include "weapons/tf_weapon_assets.h"

CBerettaM9FireEvent::CBerettaM9FireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CBerettaM9FireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	matrix3x3 cameraMatrix(GetAngles());
	Vector up = cameraMatrix.GetUp();
	// matrix3x3::GetRight() is the Quake +Y axis = the shooter's left; the shell goes to the true right (TF P11g)
	Vector right = -cameraMatrix.GetRight();
	Vector forward = cameraMatrix.GetForward();
	Vector shellVelocity = GetVelocity() + right * gEngfuncs.pfnRandomFloat(50, 70) + up * gEngfuncs.pfnRandomFloat(100, 150) + forward * 25.0f;
	Vector shellOrigin = GetOrigin() + up * BERETTAM9_SHELL_UP + forward * BERETTAM9_SHELL_FORWARD + right * BERETTAM9_SHELL_RIGHT;	// the offsets are in beretta_m9.h

	EjectShell(shellOrigin, GetAngles(), shellVelocity, TF_AMMO_SHELL( BERETTAM9_AMMO ), TE_BOUNCE_SHELL);	// P11h: skipped when the weapon ejects no shells
	GameEventUtils::FireBullet(m_arguments->entindex, IsEventLocal(), cameraMatrix, GetOrigin(), GetShootDirection(cameraMatrix), 1);
	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", TF_WEAPON_FIRE_SOUND( BERETTAM9_CODE ), m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, TF_WEAPON_FIRE_SOUND( BERETTAM9_CODE ), VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}

Vector CBerettaM9FireEvent::GetShootDirection(const matrix3x3 &camera) const
{
	return camera.GetForward() + m_arguments->fparam1 * camera.GetRight() + m_arguments->fparam2 * camera.GetUp();
}
