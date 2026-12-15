/*
tf_bot_roam_run.cpp - Tactical Force P15bc.2: see tf_bot_roam_run.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_roam_run.h"
#include "bot/tf_bot_roam.h"
#include "nav/tf_nav_world.h"

#ifdef TF_DEV_TESTS
cvar_t tf_dev_bot_roam_legacy_cvar = { "tf_dev_bot_roam_legacy", "0", 0 };		// D9: 1 = today's behaviour (the evidence baseline)
#endif

bool tf_bot_roam_server::Active( void )
{
#ifdef TF_DEV_TESTS
	if( tf_dev_bot_roam_legacy_cvar.value != 0.0f )
		return false;
#endif
	ITfGameMode *mode = tf_mode::Active();
	return mode && tf_bot::RoamsFreely( mode->Kind());
}

int tf_bot_roam_server::TakenFor( const CBasePlayer *self, tf_bot::Vec3 *out, int max )
{
	ITfGameMode *mode = tf_mode::Active();
	const bool teams = mode && mode->HasTeams();
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < max; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !o || o == self || !o->IsPlayer() || !o->IsAlive())
			continue;
		if( teams && self && o->m_tfTeam != self->m_tfTeam )
			continue;
		const CTfBot *b = tf_bot_manager::Find( i );
		if( !b )
			continue;
		const int node = b->RoamGoal();
		if( node < 0 || !tf_nav_world::Graph().Valid( node ))
			continue;
		out[n++] = tf_nav_world::Graph().At( node ).floor;
	}
	return n;
}

void tf_bot_roam_server::RegisterCvars( void )
{
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_bot_roam_legacy_cvar );
#endif
}
