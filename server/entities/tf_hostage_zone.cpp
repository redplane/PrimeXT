/*
tf_hostage_zone.cpp - Tactical Force P15cm.1: func_hostage_rescue (the rescue zone brush) and info_hostage_rescue (a rescue point)
Neither has touch logic: the hostage asks the zones (tf_hostage_server::InRescueZone, built once per map by tf_hostage_server::BeginMap). Outside hostage rescue the map filter
removes both before they spawn (tf_hostage_rules::ShouldRemove).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "triggers.h"

class CHostageRescueZone : public CBaseTrigger
{
	DECLARE_CLASS( CHostageRescueZone, CBaseTrigger );
public:
	void Spawn( void ) override
	{
		InitTrigger();	// a solid trigger brush, no movement
		SetBits( pev->effects, EF_NODRAW );
	}
};

LINK_ENTITY_TO_CLASS( func_hostage_rescue, CHostageRescueZone );
LINK_ENTITY_TO_CLASS( info_hostage_rescue, CPointEntity );
