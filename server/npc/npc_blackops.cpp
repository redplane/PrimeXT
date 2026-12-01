/*
npc_blackops.cpp - Tactical Force P14c: CNpcBlackOps, the Male Black Ops Assassin (classname npc_blackops)
The Opposing Force model, bare-handed (the weapons body group blank), holding a random SMG or sniper p_ model. Everything else is the
tf_npc type row "blackops" and CNpcHuman. Placed by the test spawner (tf_npc_spawner) or by a map entity.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_human.h"

class CNpcBlackOps : public CNpcHuman
{
	DECLARE_CLASS( CNpcBlackOps, CNpcHuman );
protected:
	const tf_npc::NpcType &Type( void ) const override
	{
		const tf_npc::NpcType *t = tf_npc::FindType( "blackops" );
		return t ? *t : tf_npc::TypeAt( 0 );
	}
};

LINK_ENTITY_TO_CLASS( npc_blackops, CNpcBlackOps );
