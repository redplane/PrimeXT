/*
tf_hostage_ban.h - Tactical Force P15cm.7b (H48), P15cq.1 (H54-H56): the weapon rules of a hostage rescue round (pure, client and server)
In a hostage rescue round (Mode::HostageRescue: a cs_ map in Default or Ghost, or tf_mode hostage):
- the LOADOUT of a Rebel holds only secondaries, shotguns, sub machine guns, the knife (melee), the ballistic shield and the frag (explosive) grenade; no flashbang,
  no rifle, marksman rifle, sniper rifle or machine gun (an allow-list by class, so a weapon of a new class is banned until the human allows it);
- a Rebel may PICK UP any weapon (a picked-up weapon does not come back at the next spawn: the loadout rule applies at every spawn);
- Special Force may carry no explosive grenade, as loadout or pick-up (the hostages' safety): their grenade is the flashbang.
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
			return true;
		if( c == WC::Grenade )
			return explosiveGrenade;
		return c == WC::Pistol || c == WC::Shotgun || c == WC::SubmachineGun || c == WC::Melee || c == WC::Shield || c == WC::Equipment || c == WC::Tool;
	case Team::SpecialForce:
		return !( c == WC::Grenade && explosiveGrenade );
	default:
		return true;
	}
}
inline bool Banned( Team t, tf_weapon_registry::WeaponClass c, bool explosive, Use u ) { return !Allowed( t, c, explosive, u ); }

// P15cq.1 (D1.2): true for a grenade whose blast is the frag kind (tf_grenade table); false for the flashbang, a gun, an unknown id
bool IsExplosiveGrenade( int weaponId );
}
