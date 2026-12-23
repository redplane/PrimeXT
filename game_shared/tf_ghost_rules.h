/*
tf_ghost_rules.h - Tactical Force P15cf.2: the pure rules of the Ghost game play
Compiled into the client DLL (the self-test) and the server DLL. No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_loadout_choice.h"

namespace tf_ghost_rules
{
// Ghost plays only the missions of de_, cs_ and as_ maps (the same single map rule as Team Deathmatch and Free For All, P15cd.1): the map-name prefix, letter case ignored; nullptr and "" false
bool MapAllowsGhost( const char *map );

// P15cf.6 (decision 17): the ghost equipment. A Rebel of a Ghost match carries only his melee weapon, his flashbangs, the C4 and, where the map allows it, a shield.
constexpr int kGhostBotFlashbangs = 1;	// a Rebel bot: the knife and this many flashbangs, no shield, no gun, no armour
// D6.1: may a Rebel carry a weapon of this class (tf_weapon_registry::WeaponClass as an int)? Melee, a grenade that is not a frag (the flashbang) and the C4 (Equipment) yes; the shield
// only when shieldAllowed; every gun class, the frag and the tools no.
bool GhostMayCarry( int weaponClass, bool isFragGrenade, bool shieldAllowed );
bool ShieldAllowedOn( const char *map );	// the shield is allowed on every map but an as_ map (the VIP ban, P15ba.4): !tf_vip_rules::IsVipMapName( map )
// D6.2: the loadout a Rebel spawns with: keeps the Melee slot, the Flash slot (its count) and a Primary that is the shield when shieldAllowed; clears Secondary, Explosive, any other
// Primary and the Armor slot (the fy_ melee-only rule gives no armour either). Returns how many filled slots it cleared. Nothing is added in the place of a cleared slot.
int FilterLoadout( tf_loadout_choice::Loadout &l, bool shieldAllowed );
}
