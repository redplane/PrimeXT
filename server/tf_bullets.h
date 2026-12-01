/*
tf_bullets.h - Tactical Force P14d: the shared bullet loop (server)
The body of CServerWeaponLayerImpl::FireBullets, callable for any shooter: a player's weapon (no filter) or an NPC (a team filter, so a
bullet that meets an NPC of the shooter's own team does no damage). Seeded gaussian spread, tf_ballistics damage falloff, TraceAttack,
texture sound, decal, bubble trail and the P13o item push come with it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "matrix.h"

// Decides whether a bullet that reached `hit` damages it. A hit that is refused still stops the bullet (decal and sound as usual).
class IBulletDamageFilter
{
public:
	virtual ~IBulletDamageFilter() {}
	virtual bool ApplyDamage( CBaseEntity *shooter, CBaseEntity *hit ) const = 0;
};

// Returns the last pellet's offset (x * spread, y * spread, 0) like the weapon layer's FireBullets.
Vector TF_FireBullets( CBaseEntity *shooter, int bullets, const Vector &origin, const matrix3x3 &orientation, float distance, float spread,
	int bulletType, uint32_t seed, int damage, const IBulletDamageFilter *filter = nullptr );
