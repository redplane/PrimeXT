/*
tf_loadout.cpp - Tactical Force P11c: the default spawn loadout (see tf_loadout.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_loadout.h"

namespace tf_loadout
{
namespace
{
// OQ-P1 (approved): every spawn gives the USP with a full magazine (12, from the weapon) and 24 in reserve
const LoadoutItem kItems[] = {
	{ "weapon_hkusp", "45acp", 24 },
};
}

const LoadoutItem *DefaultLoadout( int &count )
{
	count = (int)( sizeof( kItems ) / sizeof( kItems[0] ));
	return kItems;
}

}
