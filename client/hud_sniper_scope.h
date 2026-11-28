/*
hud_sniper_scope.h - Tactical Force P11o: the scope overlay, the scope state and the overlay-only movement blur

CHudSniperScope is a HUD element for Think() (it runs from UpdateClientData whatever hud_draw says). The overlay is drawn by
CHud::Redraw BEFORE the hud_draw check, so hiding the HUD never gives a clear scoped view (OQ-W17). Only the overlay blurs (human 2026-11-29).
Nothing here reads a display cvar: the state depends only on the weapon, the zoom and the player movement.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "hud.h"
#include "texture_handle.h"


// the scope state: the local player is alive, not observing, not in the intermission, the zoomed FOV is shown
// and the current weapon has a tf_scope row
bool TF_ScopeOverlayActive( void );
// active and the weapon hides its view model while zoomed (the v_ model is not drawn)
bool TF_ScopeHidesViewModel( void );

