/*
tf_hostage_ban.cpp - Tactical Force P15cq.1 (D1.2): which grenade is the explosive one (pure, client and server)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_ban.h"
#include "weapons/tf_grenade.h"

bool tf_hostage_ban::IsExplosiveGrenade( int weaponId )
{
	const tf_grenade::Def *d = tf_grenade::DefFor( weaponId );
	return d && d->blastKind == tf_grenade::BlastKind::Frag;
}
