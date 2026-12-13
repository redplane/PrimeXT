/*
tf_vip_ban.h - Tactical Force P15ba.4: the registry view of the weapon ban of a VIP round (client and server; the menu uses tf_vip_rules.h BannedChoice)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_registry.h"

namespace tf_vip_rules
{
// by kind, not by name: every shield, every sniper rifle (AWP, AR-10, Dragunov, Scout; the AUG A1 is a marksman rifle and the SG552 a rifle: allowed)
// and every explosive grenade (blastKind Frag; the flashbang is not one)
inline bool BannedWeapon( tf_weapon_registry::WeaponClass c, bool fragGrenade )
{
	using WC = tf_weapon_registry::WeaponClass;
	return c == WC::Shield || c == WC::SniperRifle || ( c == WC::Grenade && fragGrenade );
}
}
