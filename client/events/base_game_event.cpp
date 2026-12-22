/*
base_game_event.cpp - base class for game events
Copyright (C) 2024 SNMetamorph

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "base_game_event.h"
#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#include "game_event_utils.h"
#include "weapons/tf_shells.h"
#include "tf_spectate_client.h"
#include "tf_delayed_shells.h"

CBaseGameEvent::CBaseGameEvent(event_args_s *args) :
	m_arguments(args)
{
}

bool CBaseGameEvent::IsEventLocal() const
{
	return gEngfuncs.pEventAPI->EV_IsLocal(m_arguments->entindex - 1) != 0 || tf_spectate_client::WatchesInEye( m_arguments->entindex );	// P15ca.15: the watched player's shots are the first-person ones
}

bool CBaseGameEvent::IsEntityPlayer() const
{
	return (m_arguments->entindex >= 1) && (m_arguments->entindex <= gEngfuncs.GetMaxClients());
}

bool CBaseGameEvent::ShouldEjectShell() const
{
	return tf_shells::DecodeEventFlag(m_arguments->bparam2);
}

void CBaseGameEvent::EjectShell(const Vector &origin, const Vector &angles, const Vector &velocity, const char *modelName, int soundType)
{
	const bool eject = ShouldEjectShell();
	ALERT(at_aiconsole, "TFSHELL %s ent=%d\n", eject ? "eject" : "skip", m_arguments->entindex);
	if (!eject)
		return;
	// P15cc.3: a remote shooter the client does not draw (not in the packet, shadow-only) makes no casing; his sound and flash stay (D3.1).
	// The local player and the watched player (in-eye spectating) shoot from the view model and are always drawn.
	if (IsEntityPlayer() && !IsEventLocal())
	{
		const char *why = NULL;
		if (!tf_delayed_shells::RemoteShooterAllowsCasing(gEngfuncs.GetEntityByIndex(m_arguments->entindex), 0, &why))
		{
			ALERT(at_aiconsole, "TFSHELL skip ent=%d why=%s\n", m_arguments->entindex, why);
			return;
		}
	}
	ALERT(at_aiconsole, "TFSHELL make ent=%d local=%d at=(%.0f %.0f %.0f) shooter=(%.0f %.0f %.0f) dist=%.0f\n", m_arguments->entindex, IsEventLocal() ? 1 : 0,
		origin.x, origin.y, origin.z, GetOrigin().x, GetOrigin().y, GetOrigin().z, (origin - GetOrigin()).Length());
	int modelIndex = gEngfuncs.pEventAPI->EV_FindModelIndex(modelName);
	GameEventUtils::EjectBrass(origin, angles, velocity, modelIndex, soundType);
}
