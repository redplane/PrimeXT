/*
tf_shells.h - Tactical Force P11h: the per-weapon "ejects shells" flag and its fire-event encoding (pure, no engine calls)
The flag is fixed per weapon (CBaseWeaponContext::EjectsShells). Every fire event carries it in event_args_t.bparam2,
so a client spawns a remote player's shell from the shooter's weapon value, not from its own weapon.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_shells
{

constexpr bool kDefaultEjectsShells = true;	// a weapon that says nothing keeps ejecting shells

// bparam2 value for a fire event: 1 = ejects shells, 0 = no shells
inline int EncodeEventFlag( bool ejectsShells )
{
	return ejectsShells ? 1 : 0;
}

// Any non-zero bparam2 means "ejects shells"
inline bool DecodeEventFlag( int bparam2 )
{
	return bparam2 != 0;
}

}
