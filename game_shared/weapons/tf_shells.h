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

// P15cc.3: a casing is only made by a weapon the client draws firing. A shooter the client does not draw (absent from the current packet,
// sent shadow-only by P13q, dead, or no longer holding the weapon that fired) makes none; his sound and muzzle flash are unchanged.
struct ShooterView
{
	bool local;		// the local player's own shot (his view model)
	bool inPacket;		// remote: the shooter's entity is in the current packet (curstate.messagenum == r_currentMessageNum)
	bool shadowOnly;	// remote: sent shadow-only by P13q (renderfx kRenderFxTfShadowOnly)
	bool alive;		// the shooter is alive
	bool sameWeapon;	// delayed casing only: the weapon he holds is the one that fired (true for an immediate casing)
};

inline bool CasingAllowed( const ShooterView &v )
{
	if( !v.alive || !v.sameWeapon )
		return false;
	return v.local || ( v.inPacket && !v.shadowOnly );
}

// The view pitch (positive = looking down) of a remote player from his networked entity angle: the engine stores -v_angle.x / 3 (sv_pmove.c)
inline float RemoteViewPitch( float entityPitch )
{
	return -3.0f * entityPitch;
}

}
