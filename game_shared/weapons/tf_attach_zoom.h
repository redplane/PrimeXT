/*
tf_attach_zoom.h - Tactical Force P15db.5 (V9, V10, R1): what a mounted scope (the ACOG) does to the speed while zoomed (pure, no engine calls)
The ACOG zooms like the AUG A3's scope (tf_scope::ScopeFor gives the AUG A3's row), so its zoomed speed rule is the AUG A3's: the AUG A3 has no zoomed extra
penalty today (its weight alone slows it), so the ACOG adds none either; if the AUG A3 ever gets one, ZoomedExtraPenalty follows it (TestAcogWeight compares it
with a real AUG A3 context).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_attach.h"

namespace tf_attach_zoom
{
float ZoomedExtraPenalty( tf_weapon_attach::ItemId item );	// u/s the zoomed scope takes on top of the gun's weight; 0 for the ACOG today (R1)
}
