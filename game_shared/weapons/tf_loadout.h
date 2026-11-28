/*
tf_loadout.h - Tactical Force P11c: the default spawn loadout (data). P11d extends it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_loadout
{

struct LoadoutItem
{
	const char *classname;
	const char *ammoName;	// a tf_ammo name
	int reserveAmmo;	// in addition to the weapon's own magazine
};

const LoadoutItem *DefaultLoadout( int &count );

}
