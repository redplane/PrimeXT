/*
tf_armour_penetration.cpp - Tactical Force P15ct.2: see tf_armour_penetration.h
Values: [RGD] ReGameDLL_CS 1f16a7f2 player.cpp, CBasePlayer::TakeDamage, the armour ratio chosen by the attacker's weapon id (a weapon absent
from the CS switch keeps 1.0: USP, TMP, M3, XM1014, MP5 Navy, UMP45). The six TF-only guns take the row of their nearest CS twin.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_armour_penetration.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/deagle.h"
#include "weapons/galil.h"
#include "weapons/ump45.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "item_info.h"

namespace tf_armour_penetration
{
namespace
{
const Source W = Source::CsWeapon, T = Source::CsTwin;
const Row g_rows[] =
{
	{ WEAPON_HKUSP, 1.00f, "usp", W },
	{ WEAPON_GLOCK18, 1.05f, "glock18", W },
	{ WEAPON_P228, 1.25f, "p228", W },
	{ WEAPON_FIVESEVEN, 1.50f, "fiveseven", W },
	{ WEAPON_DEAGLE, 1.50f, "deagle", W },
	{ WEAPON_COLTPYTHON, 1.50f, "deagle", T },	// twin: a magnum handgun, handled like the Desert Eagle
	{ WEAPON_BERETTAM9, 1.05f, "elite", T },	// twin: the Dual Elites (9x19 mm), TF built it on them
	{ WEAPON_SERBU, 1.00f, "m3", T },		// twin: the M3 (12 gauge pump)
	{ WEAPON_TMP, 1.00f, "tmp", W },
	{ WEAPON_M3, 1.00f, "m3", W },
	{ WEAPON_XM1014, 1.00f, "xm1014", W },
	{ WEAPON_MAC10, 0.95f, "mac10", W },
	{ WEAPON_MP5NAVY, 1.00f, "mp5navy", W },
	{ WEAPON_UMP45, 1.00f, "ump45", W },
	{ WEAPON_P90, 1.50f, "p90", W },
	{ WEAPON_MP7, 1.50f, "p90", T },		// twin: the P90, the other armour-piercing personal defence round (4.6x30 vs 5.7x28)
	{ WEAPON_FAMASG2, 1.40f, "famas", W },
	{ WEAPON_GALIL, 1.55f, "galil", W },
	{ WEAPON_AK47, 1.55f, "ak47", W },
	{ WEAPON_SG552, 1.40f, "sg552", W },
	{ WEAPON_M4A1, 1.40f, "m4a1", W },
	{ WEAPON_AUGA3, 1.40f, "aug", W },
	{ WEAPON_AR10, 1.45f, "sg550", T },		// twin: the SG550 (TF's AR-10 has its damage and 5.56 ammo)
	{ WEAPON_DRAGUNOV, 1.65f, "g3sg1", T },		// twin: the G3SG1 (7.62 NATO semi-auto sniper)
	{ WEAPON_SCOUT, 1.70f, "scout", W },
	{ WEAPON_AWP, 1.95f, "awp", W },
};
}

int Count( void ) { return (int)( sizeof( g_rows ) / sizeof( g_rows[0] )); }
const Row &At( int i ) { return g_rows[i]; }

const Row *Find( int weaponId )
{
	for( const Row &r : g_rows )
		if( r.weaponId == weaponId )
			return &r;
	return nullptr;
}

float RatioFor( int weaponId )
{
	const Row *r = Find( weaponId );
	return r ? r->ratio : 1.0f;
}
}
