/*
tf_loadout_gate.h - Tactical Force P15bv.5: the menu checks the selected loadout profile before a game is started or joined

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

// true = the selected profile may play (no profile, or every one of its 3 loadouts passes the server's rule: tf_loadout_choice::Validate).
// false = it has an invalid loadout; why gets "Your profile <name> has an invalid loadout (Loadout <n>: <reason>). Fix it in Loadouts." (the file is read fresh, so the answer is
// the one of the last save). Used by Create server (Start) and Join server (before connecting). Single-player New Game is mainui's own screen and is not gated here (the
// server refuses the local client at connect with the same reason, human 2026-12-16).
bool LoadoutGateOk( char *why, int size );
