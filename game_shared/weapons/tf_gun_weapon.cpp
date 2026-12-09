/*
tf_gun_weapon.cpp - Tactical Force P15au.1: CBasePlayerGun (see tf_gun_weapon.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_gun_weapon.h"
#include <utility>

CBasePlayerGun::CBasePlayerGun( std::unique_ptr<IWeaponLayer> &&layer, bool canChamberRound, bool ejectsShells, tf_trigger::ModeDef triggerModes ) :
	CBaseWeaponContext( std::move( layer ), canChamberRound, ejectsShells, triggerModes )
{
}
