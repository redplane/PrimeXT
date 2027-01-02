/*
tf_shotgun_test.cpp - tf_test_shotgun <client#> <m3|xm1014|serbu> <metres> [runs] [armour] (Tactical Force P15dg.5)
Test build only. The victim (the first bot, or the client himself in single-player where no bot exists) gets health 1000 and the given armour (0 = none,
else Kevlar); a helper entity 'metres' away on a clear flat line fires two real pulls of the shotgun (TF_FireBullets: the real pellet spread, falloff,
hit groups and armour) at his chest, the way the weapon does; per run the health lost by the first pull, and by both, is compared with 100 HP. Prints
  TFSHOTGUN weapon=<w> rules=<single-player|multiplayer> victim=<human|bot> metres=<m> armour=<a> runs=<n> kill1=<n> kill2=<n> avg1=<hp> min1=<hp> max1=<hp>
Set developer 2 to see the TFSHOT hit line of every pellet.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_bullets.h"
#include "tf_loadout_choice.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/tf_ballistics.h"
#include <string.h>
#include <stdlib.h>

namespace
{
CBasePlayer *PickVictim( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && FBitSet( p->pev->flags, FL_FAKECLIENT ))
			return p;
	}
	return nullptr;
}

void Cmd_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_shotgun <client#> <m3|xm1014|serbu> <metres> [runs] [armour]\n" );
		return;
	}
	CBasePlayer *human = (CBasePlayer *)CBaseEntity::Instance( INDEXENT( atoi( CMD_ARGV( 1 ))));
	if( !human || !human->IsPlayer() )
	{
		ALERT( at_console, "TFSHOTGUN FAIL not a client\n" );
		return;
	}
	const char *w = CMD_ARGV( 2 );
	int bullet = BULLET_PLAYER_12GAUGE, pellets = M3_PELLETS;
	float cone = M3_CONE, range = M3_DISTANCE;
	if( !strcmp( w, "xm1014" )) { bullet = BULLET_PLAYER_12GAUGE_XM1014; pellets = XM1014_PELLETS; cone = XM1014_CONE; range = XM1014_DISTANCE; }
	else if( !strcmp( w, "serbu" )) { pellets = SERBU_PELLETS; cone = SERBU_CONE; range = SERBU_DISTANCE; }
	else if( strcmp( w, "m3" )) { ALERT( at_console, "TFSHOTGUN FAIL unknown weapon %s\n", w ); return; }
	const float metres = (float)atof( CMD_ARGV( 3 ));
	const int runs = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 20;
	const float armour = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f;

	CBasePlayer *bot = PickVictim();
	CBasePlayer *v = bot ? bot : human;
	const float dist = metres * 39.37f;
	const Vector target = v->pev->origin + Vector( 0, 0, 8.0f );	// the chest of a standing player (origin is the hull centre)

	// a clear flat line of 'dist' to the victim: the first of 16 yaws
	Vector src = g_vecZero;
	bool found = false;
	for( int k = 0; k < 16 && !found; k++ )
	{
		const float yaw = k * 22.5f * M_PI / 180.0f;
		const Vector at = target + Vector( cosf( yaw ) * dist, sinf( yaw ) * dist, 0 );
		TraceResult tr;
		UTIL_TraceLine( at, target, ignore_monsters, v->edict(), &tr );
		if( tr.flFraction >= 0.999f && UTIL_PointContents( at ) == CONTENTS_EMPTY )
		{
			src = at;
			found = true;
		}
	}
	if( !found )
	{
		ALERT( at_console, "TFSHOTGUN FAIL no clear flat line of %.1f m to the victim\n", metres );
		return;
	}
	CBaseEntity *shooter = CBaseEntity::Create( "info_target", src, g_vecZero, nullptr );
	if( !shooter )
	{
		ALERT( at_console, "TFSHOTGUN FAIL no helper entity\n" );
		return;
	}
	const Vector dir = ( target - src ).Normalize();
	const Vector right = CrossProduct( dir, Vector( 0, 0, 1 )).Normalize();
	const Vector up = CrossProduct( right, dir );
	const matrix3x3 orientation( dir.x, dir.y, dir.z, right.x, right.y, right.z, up.x, up.y, up.z );

	const float hp0 = v->pev->health, ar0 = v->pev->armorvalue;
	const int kind0 = v->m_iTfArmorKind;
	const int flags0 = v->pev->flags;
	int kill1 = 0, kill2 = 0, zero2 = 0, sum2 = 0, sum1 = 0, min1 = 100000, max1 = 0;
	for( int r = 0; r < runs; r++ )
	{
		v->pev->health = 1000;
		v->pev->armorvalue = armour;
		v->m_iTfArmorKind = armour > 0 ? (int)tf_loadout_choice::ArmorKind::Kevlar : (int)tf_loadout_choice::ArmorKind::None;
		ClearMultiDamage();
		TF_FireBullets( shooter, pellets, src, orientation, range, cone, bullet, (uint32_t)( 7000 + r * 2 ), 0, nullptr );
		const int loss1 = (int)( 1000.0f - v->pev->health );
		ClearMultiDamage();
		TF_FireBullets( shooter, pellets, src, orientation, range, cone, bullet, (uint32_t)( 7001 + r * 2 ), 0, nullptr );
		const int loss2 = (int)( 1000.0f - v->pev->health );
		if( loss2 == loss1 ) zero2++;
		sum2 += loss2 - loss1;
		if( loss1 >= 100 ) kill1++;
		if( loss2 >= 100 ) kill2++;
		sum1 += loss1;
		if( loss1 < min1 ) min1 = loss1;
		if( loss1 > max1 ) max1 = loss1;
	}
	v->pev->health = hp0;
	v->pev->armorvalue = ar0;
	v->m_iTfArmorKind = kind0;
	v->pev->flags = flags0;
	UTIL_Remove( shooter );
	ALERT( at_console, "TFSHOTGUN weapon=%s rules=%s victim=%s metres=%.1f armour=%.0f runs=%d kill1=%d kill2=%d avg1=%.1f min1=%d max1=%d\n", w,
		g_pGameRules && g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player", bot ? "bot" : "human", metres, armour, runs, kill1, kill2,
		runs ? (float)sum1 / runs : 0.0f, runs ? min1 : 0, max1, runs ? (float)sum2 / runs : 0.0f, zero2 );
}
}

void TF_Shotgun_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_shotgun", Cmd_f );
}

#endif // TF_DEV_TESTS
