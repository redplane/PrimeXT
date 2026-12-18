/*
tf_ammo.cpp - Tactical Force P11c: the ammo type table (see tf_ammo.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_ammo.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_grenade.h"
#endif

namespace tf_ammo
{
namespace
{
// .45 ACP: [RGD] weapontype.h MAX_AMMO_45ACP 100 (:256), AMMO_45ACP_BUY 12 (:308); ammo entity ammo_45acp (ammo.cpp:165-178)
const AmmoType kTypes[] = {
	// .357 SIG (P15ca.13): [RGD] weapontype.h:260 MAX_AMMO_357SIG 52, :307 AMMO_357SIG_BUY 13 (one P228 magazine); the CS ammo name is 357SIG ([RGD] wpn_p228.cpp:46). Id 13: the [16, 32) range is full in the test build and 13-15 were never HL ids
	{ 13, "357sig", ".357 SIG", 52, "ammo_357sig", 13, TF_AMMO_MODEL( "357sig" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "357sig" ), "357SIG" },
	{ 16, "45acp", ".45 ACP", 100, "ammo_45acp", 12, TF_AMMO_MODEL( "45acp" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "45acp" ), "45ACP" },
	// .357 Magnum (P11i): box 6 = AMMO_357BOX_GIVE (six full cylinders); no CS ammo name
	// P12m (human 2026-11-29): MaxCarry 60
	{ 17, "357mag", ".357 Magnum", 60, "ammo_357mag", 6, TF_AMMO_MODEL( "357mag" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "357mag" ), "" },
	// .338 Lapua Magnum (P11o): [RGD] weapontype.h MAX_AMMO_338MAGNUM 30, AMMO_338MAG_BUY 10; the CS ammo name is 338Magnum
	// P12m (human 2026-11-29): MaxCarry 60
	{ 18, "338mag", ".338 Lapua Magnum", 60, "ammo_338mag", 10, TF_AMMO_MODEL( "338mag" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "338mag" ), "338Magnum" },
	// 12-gauge (P12d): box 8 = [RGD] AMMO_BUCKSHOT_BUY
	// P12m (human 2026-11-29): MaxCarry 64
	{ 19, "12gauge", "12-gauge", 64, "ammo_12gauge", 8, TF_AMMO_MODEL( "12gauge" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "12gauge" ), "buckshot" },
	// 5.56 NATO (P12o-B): [RGD] weapontype.h:253 MAX_AMMO_556NATO 90, :310 AMMO_556NATO_BUY 30. P12m pattern (human, OQ-3): MaxCarry = 2 x the CS limit
	{ 20, "556nato", "5.56 NATO", 180, "ammo_556nato", 30, TF_AMMO_MODEL( "556nato" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "556nato" ), "556Nato" },
	// 4.6x30 mm (P13b, [human] OQ-M3): the MP7's own cartridge. MaxCarry 120 = [RGD] weapontype.h:252 MAX_AMMO_9MM, box 30 = AMMO_9MM_BUY (:314); no CS ammo name
	{ 21, "46x30", "4.6x30mm", 120, "ammo_46x30", 30, TF_AMMO_MODEL( "46x30" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "46x30" ), "" },
	// 5.7x28 mm (P13c): [RGD] weapontype.h:259 MAX_AMMO_57MM 100, :312 AMMO_57MM_BUY 50; the CS ammo name is 57mm
	{ 22, "57mm", "5.7x28mm", 100, "ammo_57mm", 50, TF_AMMO_MODEL( "57mm" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "57mm" ), "57mm" },
	// 7.62 NATO (P13d): [RGD] weapontype.h:255 MAX_AMMO_762NATO 90 ([human] F-1: keep 90, now 9 magazines of 10); the box is one 10 round magazine (the TF pattern; CS buys 30, :313); the CS ammo name is 762Nato
	{ 23, "762nato", "7.62 NATO", 90, "ammo_762nato", 10, TF_AMMO_MODEL( "762nato" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "762nato" ), "762Nato" },
	// 9x19mm (P14m; P15bw.1 [human] 2026-12-16 "make 90 for all": MaxCarry 90 for every 9 mm weapon, no longer the CS MAX_AMMO_9MM 120), box 30 = AMMO_9MM_BUY (:314); the CS ammo name is 9mm
	{ 24, "9mm", "9x19mm", 90, "ammo_9mm", 30, TF_AMMO_MODEL( "9mm" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "9mm" ), "9mm" },
	// 7.62x39mm (P14v, [human] 2026-12-02): own type, MaxCarry 180, box 30 = AMMO_762NATO_BUY ([RGD] weapontype.h:313); the CS AK shares 762Nato with the G3SG1, TF's 762nato row is the Dragunov's, so the CS ammo name is empty (as the MP7's 4.6x30)
	{ 25, "762x39", "7.62x39mm", 180, "ammo_762x39", 30, TF_AMMO_MODEL( "762x39" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "762x39" ), "" },
	// P15ac: the carried count of a grenade type. No box / ammo_ entity (the grenade is its own pick-up), the HUD icon is the weapon's ammo sprite
	{ 26, M61_AMMO, "M61 grenade", M61_MAX_CARRY, nullptr, 0, nullptr, nullptr, TF_AMMO_SPRITE( "m61" ), "HEGrenade", true },
	// P15ag: the flashbang count (grenade slot 2); the CS ammo name is Flashbang
	{ 27, FLASHBANG_AMMO, "Flashbang", FLASHBANG_MAX_CARRY, nullptr, 0, nullptr, nullptr, TF_AMMO_SPRITE( "flashbang" ), "Flashbang", true },
	// .50 AE (P15ay.1): [RGD] weapontype.h MAX_AMMO_50AE 35, AMMO_50AE_BUY 7 (one Desert Eagle magazine); the CS ammo name is 50AE. Id 28 was the last free id of [16, 32); 14 and 15 are the next free ids (P15ca.13; 29-31 are the test-build dev grenade counts)
	{ 28, "50ae", ".50 AE", 35, "ammo_50ae", 7, TF_AMMO_MODEL( "50ae" ), "items/9mmclip1.wav", TF_AMMO_SPRITE( "50ae" ), "50AE" },
#ifdef TF_DEV_TESTS
	{ 31, TF_DEVGRENADE1_AMMO, "dev grenade 1", 2, nullptr, 0, nullptr, nullptr, TF_AMMO_SPRITE( "m61" ), "", true },
	{ 30, TF_DEVGRENADE2_AMMO, "dev grenade 2", 2, nullptr, 0, nullptr, nullptr, TF_AMMO_SPRITE( "m61" ), "", true },
	{ 29, TF_DEVGRENADE3_AMMO, "dev grenade 3", 2, nullptr, 0, nullptr, nullptr, TF_AMMO_SPRITE( "m61" ), "", true },
#endif
};

char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool EqualNoCase( const char *a, const char *b )
{
	while( *a && *b )
	{
		if( Lower( *a ) != Lower( *b ))
			return false;
		a++;
		b++;
	}
	return *a == *b;
}
}

const AmmoType *ByName( const char *name )
{
	if( !name || !*name )
		return nullptr;
	for( const AmmoType &t : kTypes )
		if( EqualNoCase( t.name, name ))
			return &t;
	return nullptr;
}

const AmmoType *ById( int id )
{
	for( const AmmoType &t : kTypes )
		if( t.id == id )
			return &t;
	return nullptr;
}

int Count( void ) { return (int)( sizeof( kTypes ) / sizeof( kTypes[0] )); }

const AmmoType &At( int index ) { return kTypes[index]; }

}
