/*
tf_map_markers.cpp - inert map marker entities for Tactical Force (P9)

func_bomb_target, info_bomb_target, info_tf_objective and func_tf_zone are only data for the client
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
};

LINK_ENTITY_TO_CLASS( func_bomb_target, CTFMapMarker );
LINK_ENTITY_TO_CLASS( info_bomb_target, CTFMapMarker );
LINK_ENTITY_TO_CLASS( info_tf_objective, CTFMapMarker );
LINK_ENTITY_TO_CLASS( func_tf_zone, CTFMapMarker );
