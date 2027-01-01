/*
tf_attach_zoom.cpp - Tactical Force P15db.5: see tf_attach_zoom.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_attach_zoom.h"

namespace tf_attach_zoom
{
float ZoomedExtraPenalty( tf_weapon_attach::ItemId item )
{
	// the weapon the item zooms like (the AUG A3, tf_weapon_attach::ScopeLikeWeaponId) has no zoomed extra penalty today: tf_speed::kScopeZoomExtraPenalty belongs
	// to the sniper contexts only (R1). When the AUG A3 gets one, it is returned here (TestAcogWeight fails until then).
	(void)item;
	return 0.0f;
}
}
