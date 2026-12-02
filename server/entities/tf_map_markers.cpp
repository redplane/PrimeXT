/*
tf_map_markers.cpp - inert map marker entities for Tactical Force (P9)

minimap (it reads them from the BSP entity lump). On the server they are no-op classes: not solid, never
drawn, no game logic (no plant or capture state, there is no game mode yet).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_map_filter.h"

class CTFMapMarker : public CBaseEntity
{
	DECLARE_CLASS( CTFMapMarker, CBaseEntity );
public:
	void Spawn( void )
	{
		pev->solid = SOLID_NOT;
		pev->movetype = MOVETYPE_NONE;
		SetBits( pev->effects, EF_NODRAW );

		// brush markers keep their model so the bounds exist on the server too
		if( !FStringNull( pev->model ) && STRING( pev->model )[0] == '*' )
			SET_MODEL( ENT( pev ), STRING( pev->model ));
	}

	// P15b (design 3.5): a bomb-site marker only exists in bomb defuse. DispatchSpawn already refuses them at map start; this also
	// catches one restored from an old single-player save (no spawn on a restore).
	void Activate( void )
	{
		BaseClass::Activate();
		if( g_pGameRules && tf_map_filter::ShouldRemove( STRING( pev->classname ), g_pGameRules->Mode()->KeepsBombSites(), false ))
		{
			ALERT( at_aiconsole, "TF map filter: removed bomb site %s on activate\n", STRING( pev->classname ));
			UTIL_Remove( this );
		}
	}
};

// P15e: func_bomb_target, info_bomb_target and info_map_parameters are real classes now (server/entities/tf_bomb_target.cpp)
LINK_ENTITY_TO_CLASS( info_tf_objective, CTFMapMarker );
