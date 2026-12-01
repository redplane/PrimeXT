/*
tf_npc_weapon.h - Tactical Force P14d: the weapons an NPC can fire, and how (pure, no engine calls)
One row per NPC-usable weapon, built from the weapon header constants (no duplicated numbers), and two combat styles (submachine gun,
sniper) holding the tactics numbers. A weapon without a row is never given to an NPC (tf_npc_loadout). The reserve ammunition rules
(unlimited = -1) live here too.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_npc_types.h"

namespace tf_npc_weapon
{
using tf_npc::WeaponPose;
constexpr int kUnlimitedReserve = -1;

struct CombatStyle
{
	float engageRange;		// u: fires only within this distance
	float sightRange;		// u: sees an enemy up to this distance
	float reactionMin, reactionMax;	// s from the first sight (and every re-acquisition) to the first shot
	float burstPauseMin, burstPauseMax;	// s between bursts
	float aimInTime;		// s of sight to rise from the minimum to the maximum accuracy (Q16)
	int burstMin, burstMax;		// rounds per burst
	bool crouchToFire;		// fires crouched
	bool zoomed;			// fires with the scoped spread of the weapon
};

struct Spec
{
	int weaponId;
	int bulletType;			// the BULLET_PLAYER_* row the fire code of the weapon passes
	int pellets;
	float cycleTime;		// s between shots
	int clip;
	float reloadTime;		// s
	float distance;			// u
	bool tracer;
	WeaponPose pose;
	const char *fireSound;		// weapons/<code>/<code>.wav
};

const Spec *SpecFor( int weaponId );			// nullptr = not NPC-usable
const CombatStyle &StyleFor( WeaponPose pose );
int Count( void );
const Spec &At( int index );

// Fills the magazine from the reserve; returns the rounds loaded. Reserve -1 = unlimited (unchanged); a negative reserve other than -1 counts as 0.
int Reload( int clipSize, int &clip, int &reserve );
bool OutOfAmmo( int clip, int reserve );		// the magazine is empty and the reserve is 0 (a limited reserve that ran dry)
}
