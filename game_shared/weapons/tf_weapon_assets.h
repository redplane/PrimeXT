/*
tf_weapon_assets.h - Tactical Force P11c: the asset path convention (see CLAUDE.md "Weapon assets")
Models: models/weapons/<code>/{v,p,w}_<code>.mdl. Main fire sound: sound/weapons/<code>/<code>.wav, every other
sound <role>_<code>.wav. HUD sprites: sprites/weapons/<code>/<role>_<code>.spr. Ammo types the same under ammo/<ammo>/.
The sound macros omit the "sound/" prefix because the engine adds it. All macros expand to string literals.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#define TF_WEAPON_MODEL( code, prefix )	"models/weapons/" code "/" prefix "_" code ".mdl"
#define TF_WEAPON_FIRE_SOUND( code )	"weapons/" code "/" code ".wav"
#define TF_WEAPON_SOUND( code, role )	"weapons/" code "/" role "_" code ".wav"
#define TF_WEAPON_SPRITE( code, role )	"weapons/" code "/" role "_" code	// as written in sprites/weapon_*.txt
#define TF_SHARED_WEAPON_SOUND( role )	"weapons/" role ".wav"	// P12o: a sound shared by every weapon (no <code>), e.g. select-fire-mode
#define TF_WEAPON_EVENT( classcode )	"events/" classcode ".sc"
#define TF_AMMO_MODEL( ammo )		"models/ammo/" ammo "/w_" ammo ".mdl"
#define TF_AMMO_SPRITE( ammo )		"ammo/" ammo "/hud_" ammo		// as written in sprites/weapon_*.txt
#define TF_AMMO_SHELL( ammo )		"models/ammo/" ammo "/shell_" ammo ".mdl"	// P11o: a shell belongs to its ammo type, like the pick-up model
