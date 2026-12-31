/*
tf_hostage_ban.h - Tactical Force P15cm.7b (H48), P15cq.1, P15cv.2 (H54-H56, H131, H133): the weapon rules of a hostage rescue round (pure, client and server)
In a hostage rescue round (Mode::HostageRescue: a cs_ map in Default or Ghost, or tf_mode hostage):
- the LOADOUT of a Rebel holds only secondaries, shotguns, sub machine guns, the knife (melee) and the ballistic shield; no grenade (H131: not the frag any more), no
  rifle, marksman rifle, sniper rifle or machine gun (an allow-list by class, so a weapon of a new class is banned until the human allows it);
- a Rebel may PICK UP any weapon except the frag (explosive) grenade (a picked-up weapon does not come back at the next spawn: the loadout rule applies at every spawn);
- Special Force may carry everything, the frag too (H133 replaces H55); their bots throw a frag only when no hostage is in its blast radius.
Every other team and mode is unchanged. The server applies it through ITfGameMode::WeaponBanned (loadout) and ::PickupBanned (pick-up).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_registry.h"

namespace tf_hostage_ban
{
enum class Team : unsigned char { Rebel, SpecialForce, Other };
enum class Use : unsigned char { Loadout, Pickup };

// the one verdict; explosiveGrenade matters only for WeaponClass::Grenade (the frag shares the class with the flashbang)
inline bool Allowed( Team team, tf_weapon_registry::WeaponClass c, bool explosiveGrenade, Use use )
{
	using WC = tf_weapon_registry::WeaponClass;
	switch( team )
	{
	case Team::Rebel:
		if( use == Use::Pickup )
			return !( c == WC::Grenade && explosiveGrenade );
		return c == WC::Pistol || c == WC::Shotgun || c == WC::SubmachineGun || c == WC::Melee || c == WC::Shield || c == WC::Equipment || c == WC::Tool;
	case Team::SpecialForce:
	default:
		return true;
	}
}
inline bool Banned( Team t, tf_weapon_registry::WeaponClass c, bool explosive, Use u ) { return !Allowed( t, c, explosive, u ); }

// P15cv.2 (D3): the grenades a bot of this side carries in a hostage round: Rebel -> frag banned, flashbang banned unless a ghost (P15cu.3); Special Force -> none banned
inline void BotGrenadeBans( Team t, bool ghost, bool &frag, bool &flash )
{
	frag = t == Team::Rebel;
	flash = t == Team::Rebel && !ghost;
}

// P15cq.1 (D1.2): true for a grenade whose blast is the frag kind (tf_grenade table); false for the flashbang, a gun, an unknown id
bool IsExplosiveGrenade( int weaponId );
}
