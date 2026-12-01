/*
npc_base.cpp - Tactical Force P14c: CNpcBase (see npc_base.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_base.h"
#include "npc/tf_npc_spawner.h"
#include <stdlib.h>

BEGIN_DATADESC( CNpcBase )
	DEFINE_FIELD( m_iTfTeam, FIELD_INTEGER ),
END_DATADESC()

void CNpcBase::SetMaxHealth( float value )
{
	if( !( value > 0.0f ))
		return;
	pev->max_health = value;
	if( pev->health > value )
		pev->health = value;
}

void CNpcBase::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "team" ))
	{
		SetTeam( atoi( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "max_health" ))
	{
		const float v = (float)atof( pkvd->szValue );
		if( v > 0.0f )
			pev->max_health = v;
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

BOOL CNpcBase::TF_MonsterAllowed( void )
{
	return tf_npc_spawner::Enabled() ? TRUE : FALSE;
}
