/*
tf_zombie_hud.cpp - Tactical Force P15ci.2: the client side of the zombie HUD (see tf_zombie_hud.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_zombie_hud.h"
#include "tf_zombie_rules.h"

namespace tf_zombie_hud
{
namespace
{
int g_health = -1;
}

int MsgTFZombie( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	READ_BYTE();	// kind
	READ_BYTE();	// phase (P15ci.3)
	READ_BYTE();	// countdown (P15ci.3)
	const int health = READ_SHORT();
	READ_BYTE();	// skill state (P15ci.4)
	READ_BYTE();	// skill tenths (P15ci.4)
	END_READ();
	g_health = health < 0 ? -1 : ( health > tf_zombie_rules::kMaxWireHealth ? tf_zombie_rules::kMaxWireHealth : health );
	return 1;
}

void Reset( void )
{
	g_health = -1;
}

bool IsZombie( void )
{
	return g_health >= 0;
}

int Health( void )
{
	return g_health;
}

int DisplayHealth( int stockHealth )
{
	return g_health >= 0 ? g_health : stockHealth;
}

int DisplayArmour( int stockArmour )
{
	return g_health >= 0 ? 0 : stockArmour;
}
}
