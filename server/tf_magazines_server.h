/*
tf_magazines_server.h - Tactical Force P15cr.2: the server side of the spare magazines: a human's per-ammo-type carry limit, the spare reserve at spawn and the pick-up raise
Rules: game_shared/weapons/tf_magazines.h. A bot keeps today's full reserve and limits (every limit -1 = the ammo type's maxCarry).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "weapons/tf_ammo_packs.h"

class CBasePlayer;

namespace tf_magazines_server
{
void ResetLimits( CBasePlayer *pl );			// Spawn: every limit -1, nothing counted (bots stay so)
void BeginEquip( CBasePlayer *pl );			// Equip of a human: every non-grenade TF ammo type's limit 0, nothing counted; a bot is left alone
void BeginGunGame( CBasePlayer *pl );			// P15cz.1: a Gun game roll: every limit cleared (guns counted, bought, given types), every non-grenade TF ammo type's limit 0, Limited true for humans AND bots; GiveSpare then sets reserve = limit = the new gun's spare
struct EquipScope
{
	explicit EquipScope( CBasePlayer *pl );		// BeforeNewGun and the TFMAG cap log are silent inside
	~EquipScope();
	CBasePlayer *m_pl;
	bool m_was;
};
int GiveSpare( CBasePlayer *pl, const char *classname );	// reserve and limit += spare * magazine (clamped to kMaxReserve), class counted; returns the rounds added
int GivePacks( CBasePlayer *pl, const int packs[tf_ammo_packs::kTypes] );	// P15cu.7: reserve, limit and the bought count += packs x pack rounds per type (clamped to kMaxReserve), whatever his guns; the type is NOT marked as given by the loadout, so the first gun of it picked up later still raises the limit; humans only (Limited); returns the rounds added; logs TFMAG packs
int BoughtRounds( const CBasePlayer *pl, int ammoIndex );	// the pack rounds of that ammo type bought this life (0 for a bot)
void BeforeNewGun( CBasePlayer *pl, int weaponId );	// D2.6: a gun of a type his loadout did not give raises that type's limit by its spare rounds, once per class
void OnGunRemoved( CBasePlayer *pl, const char *classname );	// a loadout gun removed by a rule (hostage penalty): its spare leaves the limit and the reserve is clamped to it (the bought pack rounds stay, P15cu.7)
void ClampToLimit( CBasePlayer *pl, int ammoIndex );	// a limited human: the reserve of that ammo type never above his limit
int CapFor( const CBasePlayer *pl, int ammoIndex, int typeMax );
void NoteCapRefusal( CBasePlayer *pl, int ammoIndex, int have );	// "TFMAG cap" at most once a second per player
void LogSpawn( CBasePlayer *pl );			// the TFMAG spawn lines (end of Equip)
bool Limited( const CBasePlayer *pl );			// a human whose limits were set by Equip
}
