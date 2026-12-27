/*
tf_hostage_ban.h - Tactical Force P15cm.7b (H48): the weapon ban of a hostage rescue round (pure, client and server)
In a hostage rescue round (Mode::HostageRescue: a cs_ map in Default or Ghost, or tf_mode hostage) a Rebel may carry only secondary weapons, shotguns, sub machine guns,
the knife (melee) and the ballistic shield; no other primary (rifles, marksman rifles, sniper rifles, machine guns) and no grenade of any kind. Special Force and every other mode
are unchanged. By class, with an allow-list, so a weapon of a new class is banned until the human allows it. The server applies it through ITfGameMode::WeaponBanned
(the loadout of a spawn, the pick-up, the bots' pools), like the as_ VIP ban (tf_vip_ban.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_registry.h"

namespace tf_hostage_ban
{
// the weapon classes a Rebel of a hostage round may carry: pistols (the secondaries), shotguns, sub machine guns, melee, the shield; the C4 (Equipment) and the dev tool are not guns
inline bool RebelMayCarry( tf_weapon_registry::WeaponClass c )
{
	using WC = tf_weapon_registry::WeaponClass;
	return c == WC::Pistol || c == WC::Shotgun || c == WC::SubmachineGun || c == WC::Melee || c == WC::Shield || c == WC::Equipment || c == WC::Tool;
}
inline bool RebelBanned( tf_weapon_registry::WeaponClass c ) { return !RebelMayCarry( c ); }
}
