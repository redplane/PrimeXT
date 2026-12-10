/*
galil_fire_event.cpp - Tactical Force P15ay.2: the Galil fire event (events/galil.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
Every round is its own event and plays the fire sound (the download's galil-1.wav installed as galil.wav; volume 1.0, ATTN_NORM, pitch 94 + rand(0..15), as the other TF weapons).
Not suppressed (design D5): the tracer starts at the muzzle (GALIL_TRACER true; attachment 0 of the v_ model, see tf_tracer_debug) and the server adds the
muzzle light. The shell is ejected unless the weapon is set not to (P11h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "galil_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/galil.h"
#include "weapons/tf_weapon_assets.h"

CGalilFireEvent::CGalilFireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CGalilFireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	matrix3x3 cameraMatrix(GetAngles());
	Vector up = cameraMatrix.GetUp();
	// matrix3x3::GetRight() is the Quake +Y axis = the shooter's left; the shell goes to the true right (TF P11g)
	Vector right = -cameraMatrix.GetRight();
	Vector forward = cameraMatrix.GetForward();
	Vector shellVelocity = GetVelocity() + right * gEngfuncs.pfnRandomFloat(50, 70) + up * gEngfuncs.pfnRandomFloat(100, 150) + forward * 25.0f;
	Vector shellOrigin = GetOrigin() + up * GALIL_SHELL_UP + forward * GALIL_SHELL_FORWARD + right * GALIL_SHELL_RIGHT;	// the offsets are in galil.h (the right-handed model)

	EjectShell(shellOrigin, GetAngles(), shellVelocity, TF_AMMO_SHELL( GALIL_AMMO ), TE_BOUNCE_SHELL);	// P11h: skipped when the weapon ejects no shells
	if (GALIL_TRACER)
		GameEventUtils::FireBullet(m_arguments->entindex, IsEventLocal(), cameraMatrix, GetOrigin(), GetShootDirection(cameraMatrix), 1);
	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", TF_WEAPON_FIRE_SOUND( GALIL_CODE ), m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, TF_WEAPON_FIRE_SOUND( GALIL_CODE ), VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}

Vector CGalilFireEvent::GetShootDirection(const matrix3x3 &camera) const
{
	return camera.GetForward() + m_arguments->fparam1 * camera.GetRight() + m_arguments->fparam2 * camera.GetUp();
}
