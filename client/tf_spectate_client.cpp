/*
tf_spectate_client.cpp - Tactical Force P15ca.15: the client's copy of the spectator state (see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "tf_spectate_client.h"
#include "tf_spectate_rules.h"

namespace
{
int g_view = (int)tf_spectate_rules::View::DeathView, g_target = 0, g_setting = 0, g_health = 0;
}

namespace tf_spectate_client
{
void Set( int view, int target, int setting, int health )
{
	g_view = view;
	g_target = target;
	g_setting = setting;
	g_health = health;
}

void Reset( void )
{
	Set( (int)tf_spectate_rules::View::DeathView, 0, 0, 0 );
}

int Target( void ) { return g_target; }
int View( void ) { return g_view; }
int Setting( void ) { return g_setting; }
int Health( void ) { return g_health; }

bool WatchesInEye( int entIndex )
{
	return entIndex > 0 && entIndex == g_target && g_view == (int)tf_spectate_rules::View::InEye
		&& gHUD.m_iObserverMode == tf_spectate_rules::ObsMode( tf_spectate_rules::View::InEye );
}
}
