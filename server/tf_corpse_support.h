/*
tf_corpse_support.h - Tactical Force P15o phase B: a dead body never rests on a support too thin for it
A dead player / bot (MOVETYPE_TOSS) or NPC corpse that lies on a narrow ledge, rail or wall trim is pushed off it, so it ends on a real surface.
The rule and the constants are the pure functions in game_shared/npc/tf_npc_corpse.h (5 footprint samples).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "npc/tf_npc_corpse.h"

namespace tf_corpse_support
{
struct Result
{
	float restZ;						// the floor under the centre sample
	float floorZ[tf_npc::kCorpseSamples];	// floors under the 5 samples (-9999: none within 512 u; the rest height where the sample is inside the world)
	int count;							// supported samples
	bool supported;
	bool hasDir;
	float dx, dy;						// toward the air side
};

void Reset( CBaseEntity *body );				// the body died: forget the tries
bool Check( CBaseEntity *body, Result &out );	// false when no floor could be read under the centre
// A dying player body that came to rest: true = it is unsupported and was pushed off (keep it dynamic, call again when it stops); false = it may freeze.
bool Hold( CBaseEntity *body );
bool Pushed( CBaseEntity *body );
// A dying body that stopped moving close above a support without the engine flagging it on the ground (it hangs on a sloped edge such as an awning):
// true after 0.4 s of rest within 48 u of the floor under it. A body still falling or at the top of its jump is not "stuck".
bool Stuck( CBaseEntity *body );
// Called every PlayerDeathThink, also while the death animation plays (a bot respawns right after it): true = the body is unsupported and is being
// pushed off or is still falling off, the death must wait. A supported body changes nothing (the freeze stays where it was).
bool Early( CBaseEntity *body );
void NoteCopy( CBaseEntity *copy, int playerIndex );	// CopyToBodyQue made a body-queue copy of this player (test build: tf_dev_corpse_cam finds it)				// the body was pushed off a thin support and has not come to rest yet (at most 3 s)
// Move the body at once off the strip to the floor below (the failsafe, and the NPC corpse).
// preferDir (P15cq.2a): a body whose BOX is supported but whose lying bones all hang over a drop (a hostage that fell back off a ledge): the box check is skipped and the body is moved
// off along that direction first (the way its bones lie).
bool Relocate( CBaseEntity *body, const Vector *preferDir = nullptr );		// true when it was moved to a supported floor
#ifdef TF_DEV_TESTS
void RegisterCommands( void );					// tf_dev_corpse_cam
#endif
}
