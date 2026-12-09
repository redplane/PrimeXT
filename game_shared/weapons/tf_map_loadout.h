/*
tf_map_loadout.h - Tactical Force P15as.5: maps whose name starts with fy_ or aim_ give only the melee weapon of the loadout (the pure rule, no engine calls)
Compiled into both DLLs: the server (humans: tf_loadout_server::Equip; bots: TF_GiveDefaultLoadout, GiveRolledPrimary) and the client self-test call the same functions.
The rule is always on in the real game (no server setting, human 2026-12-09); the test build has the cvar tf_dev_melee_only (-1 auto, 0 full, 1 melee only).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_choice.h"

namespace tf_map_loadout
{
enum class MapRule : unsigned char { FullLoadout = 0, MeleeOnly };

// the map's base name (after the last '/' or '\', without a trailing ".bsp", any case) starts with "fy_" or "aim_" (any letter case): MeleeOnly; nullptr or "": FullLoadout
MapRule RuleForMap( const char *mapName );
// the test-build override: devValue 0 -> FullLoadout, 1 -> MeleeOnly, anything else -> fromName
MapRule Override( MapRule fromName, int devValue );
// MeleeOnly gives only Slot::Melee; FullLoadout gives every slot
bool SlotGiven( MapRule r, tf_loadout_choice::Slot s );
// clears every slot SlotGiven refuses
void Apply( MapRule r, tf_loadout_choice::Loadout &l );
// the bot default loadout: MeleeOnly gives only a melee weapon
bool BotItemGiven( MapRule r, bool isMeleeWeapon );
const char *RuleName( MapRule r );	// "full", "melee-only"; "" out of range
}
