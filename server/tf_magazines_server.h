/*
tf_magazines_server.h - Tactical Force P15cr.2: the server side of the spare magazines: a human's per-ammo-type carry limit, the spare reserve at spawn and the pick-up raise
Rules: game_shared/weapons/tf_magazines.h. A bot keeps today's full reserve and limits (every limit -1 = the ammo type's maxCarry).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBasePlayer;

namespace tf_magazines_server
{
void ResetLimits( CBasePlayer *pl );			// Spawn: every limit -1, nothing counted (bots stay so)
void BeginEquip( CBasePlayer *pl );			// Equip of a human: every non-grenade TF ammo type's limit 0, nothing counted; a bot is left alone
struct EquipScope
{
	explicit EquipScope( CBasePlayer *pl );		// BeforeNewGun and the TFMAG cap log are silent inside
	~EquipScope();
	CBasePlayer *m_pl;
	bool m_was;
};
int GiveSpare( CBasePlayer *pl, const char *classname, int extraMags );	// reserve and limit += ( spare + extraMags ) * magazine (clamped to kMaxReserve), class counted; returns the rounds added (task 29 passes extraMags)
void BeforeNewGun( CBasePlayer *pl, int weaponId );	// D2.6: a gun of a type his loadout did not give raises that type's limit by its spare rounds, once per class
void OnGunRemoved( CBasePlayer *pl, const char *classname, int extraMags = 0 );	// a loadout gun removed by a rule (hostage penalty): its spare leaves the limit and the reserve is clamped to it
int CapFor( const CBasePlayer *pl, int ammoIndex, int typeMax );
void NoteCapRefusal( CBasePlayer *pl, int ammoIndex, int have );	// "TFMAG cap" at most once a second per player
void LogSpawn( CBasePlayer *pl );			// the TFMAG spawn lines (end of Equip)
bool Limited( const CBasePlayer *pl );			// a human whose limits were set by Equip
}
