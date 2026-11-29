/*
firemode_event.cpp - Tactical Force P12o: the click of a firing mode change (events/firemode.sc)
Shared by every weapon: sound/weapons/select-fire-mode.wav on CHAN_ITEM (never cuts a fire-sound tail on CHAN_WEAPON), full volume
(the 8-bit source is quiet), ATTN_IDLE so only players close by hear it. iparam1 = the new mode (log only).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "firemode_event.h"
#include "hud.h"
#include "const.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_trigger_mode.h"

CFireModeEvent::CFireModeEvent(event_args_t *args) :
	CBaseGameEvent(args)
{
}

void CFireModeEvent::Execute()
{
	gEngfuncs.Con_DPrintf( "TFSOUND firemode mode=%s ent=%d\n", tf_trigger::ModeName( m_arguments->iparam1 ), m_arguments->entindex );
	gEngfuncs.pEventAPI->EV_PlaySound( GetEntityIndex(), GetOrigin(), CHAN_ITEM, TF_SHARED_WEAPON_SOUND( "select-fire-mode" ), VOL_NORM, ATTN_IDLE, 0, PITCH_NORM );
}
