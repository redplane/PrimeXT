/*
tf_item_push_server.h - Tactical Force P13o: a shot pushes a weapon lying on the ground (server glue)
FireBullets owns the bullet loop, so it tests each pellet segment against the shot box of every pushable item itself (the engine never
clips a trace against a SOLID_TRIGGER entity). Pellets that hit the same item add up to one push per FireBullets call. The slide on
the floor is SV_Physics_TFItemSlide in physic.cpp. Math: game_shared/weapons/tf_item_push.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons/tf_item_push.h"

class CBasePlayer;

namespace tf_item_push_server
{
const int kMaxCandidates = 64;

// One per FireBullets call.
class ShotScan
{
public:
	// No-op when tf_item_push is 0. Collects the pushable items once per call.
	void Begin( CBaseEntity *shooter );
	// One pellet: the nearest item whose shot box the segment start..traceEnd enters. dir is the unit shot direction.
	void TestPellet( const Vector &start, const Vector &traceEnd, const Vector &dir, int bulletType, int legacyDamage );
	// One push per item hit, then sound, sparks, log.
	void Apply( void );

private:
	EHANDLE m_candidates[kMaxCandidates];
	int m_numCandidates = 0;
	tf_item_push::ShotAccumulator m_acc;
	Vector m_firstHit[tf_item_push::kMaxItemsPerShot];
	bool m_enabled = false;
	CBaseEntity *m_shooter = NULL;
};

// Applies one resolved push to an item (also used by the dev command).
void ApplyPush( CBaseEntity *item, const tf_item_push::Push &push, const Vector &hitPoint, bool effects );

// The slide of a grounded pushable item stopped or hit a wall: logs and sounds (called from physic.cpp).
void NoteStop( CBaseEntity *item );
void NoteBump( CBaseEntity *item, float speedBefore );
void NoteFall( CBaseEntity *item );	// the slide left the floor (a ledge): the toss path takes over

#ifdef TF_DEV_TESTS
// tf_dev_itempush: pushes the nearest pushable item in front of the player (within 256 u). yaw < -360 = along the view yaw.
CBaseEntity *DevPush( CBasePlayer *player, float speed, float yawDeg );
// tf_dev_itemaim: turns the player to look at the shot box centre of the nearest pushable item within 256 u (so a test shot hits it)
CBaseEntity *DevAim( CBasePlayer *player );
// tf_dev_itemview (P13p): moves the player (use noclip) to a viewing position around the newest weapon lying in the world with this weapon id and looks at it
CBaseEntity *DevView( CBasePlayer *player, int weaponId, float distance, float elevationDeg, float yawDeg );
#endif
}
