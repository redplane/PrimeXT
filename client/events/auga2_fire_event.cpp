/*
auga2_fire_event.cpp - Tactical Force P12r: the AUG A2 fire event (events/auga2.sc)
The shoot animation is chosen by the weapon context and passed in iparam1, so the server and the client agree.
Every round is its own event and plays the fire sound, [CSC] cs16-client event_aug.cpp:50-66 (volume 1.0, ATTN_NORM, pitch 94 + rand(0..15)).
The view model's muzzle flash comes from the model's own event 5001, so no extra flash is spawned for the local player.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "auga2_fire_event.h"
#include "game_event_utils.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/aug_a2.h"
#include "weapons/tf_weapon_assets.h"

CAugA2FireEvent::CAugA2FireEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CAugA2FireEvent::Execute()
{
	if (IsEventLocal())
		gEngfuncs.pEventAPI->EV_WeaponAnimation( m_arguments->iparam1, 2 );

	matrix3x3 cameraMatrix(GetAngles());
	Vector up = cameraMatrix.GetUp();
	// matrix3x3::GetRight() is the Quake +Y axis = the shooter's left; the shell goes to the true right (TF P11g)
	Vector right = -cameraMatrix.GetRight();
	Vector forward = cameraMatrix.GetForward();
	Vector shellVelocity = GetVelocity() + right * gEngfuncs.pfnRandomFloat(50, 70) + up * gEngfuncs.pfnRandomFloat(100, 150) + forward * 25.0f;
	// a bullpup ejects next to the cheek (attachment 1 of the v_ model, above the magazine): CS right-handed start offsets forward 17, up -8, right 14
	// ([CSC] event_aug.cpp:50-66); the view model is always mirrored (P11g) and the offsets are tuned by eye against attachment 1 (design R-R5)
	Vector shellOrigin = GetOrigin() + up * -8.0f + forward * 4.0f + right * 6.0f;

	EjectShell(shellOrigin, GetAngles(), shellVelocity, TF_AMMO_SHELL( "556nato" ), TE_BOUNCE_SHELL);	// P11h: skipped when the weapon ejects no shells
	GameEventUtils::FireBullet(m_arguments->entindex, IsEventLocal(), cameraMatrix, GetOrigin(), GetShootDirection(cameraMatrix), 1);
	ALERT( at_aiconsole, "TFSOUND %s ent=%d\n", TF_WEAPON_FIRE_SOUND( AUGA2_CODE ), m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_WEAPON, TF_WEAPON_FIRE_SOUND( AUGA2_CODE ), VOL_NORM, ATTN_NORM, 0, 94 + gEngfuncs.pfnRandomLong(0, 15));
}

Vector CAugA2FireEvent::GetShootDirection(const matrix3x3 &camera) const
{
	return camera.GetForward() + m_arguments->fparam1 * camera.GetRight() + m_arguments->fparam2 * camera.GetUp();
}
