/*
tf_attach_server.h - Tactical Force P15db.1: the server mounts attachments (the ACOG) on a gun instance a player holds
The table is game_shared/weapons/tf_weapon_attach; the instance keeps its items (CBasePlayerGun::m_attach) through a drop and a pick-up (same entity) and a
single-player save. Armoury items, map weapons, the VIP kit, give and bots give a plain gun (bots and Gun game get their draw in a later task).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_attach.h"

class CBasePlayer;
class CBasePlayerItem;

namespace tf_attach_server
{
// mounts the items on the gun instance: refused (logged TFATTACH refuse) when the weapon is not a gun or the table does not let its class take the item.
// Returns true when every item of m is mounted. why: loadout | test (later: bot | gungame). An empty m does nothing and returns true.
bool Mount( CBasePlayer *pl, CBasePlayerItem *item, const tf_weapon_attach::Mounted &m, const char *why );
void LogPickup( CBasePlayer *pl, CBasePlayerItem *item );	// AddToPlayer of a gun that carries an item: "TFATTACH set ... why=pickup"
tf_weapon_attach::Mounted MountedOn( CBasePlayerItem *item );	// what the instance carries (empty for a non-gun)
tf_weapon_attach::ItemId ScopeOf( CBasePlayerItem *item );	// P15db.4: the Scope item the instance carries (None for a non-gun)
void PrecacheModels( void );	// P15db.4: PRECACHE_MODEL of the view and the player model of every attachment item (once per map, single-player too)
}
