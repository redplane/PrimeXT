/*
tf_magazines.cpp - Tactical Force P15cr.2: the magazine table (see tf_magazines.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_magazines.h"
#include <string.h>
#include <stdio.h>

namespace tf_magazines
{
namespace
{
const Row kRows[] =
{
	{ "weapon_ak47",       Kind::Rifle,            30, "762x39" },
	{ "weapon_famasg2",    Kind::Rifle,            30, "556nato" },
	{ "weapon_galil",      Kind::Rifle,            35, "556nato" },
	{ "weapon_m4a1",       Kind::Rifle,            30, "556nato" },
	{ "weapon_sg552",      Kind::Rifle,            30, "556nato" },
	{ "weapon_aug",        Kind::Marksman,         30, "556nato" },
	{ "weapon_awp",        Kind::Sniper,           10, "338mag" },
	{ "weapon_scout",      Kind::Sniper,           10, "762nato" },
	{ "weapon_ar10",       Kind::Sniper,           30, "556nato" },
	{ "weapon_dragunov",   Kind::Sniper,           10, "762nato" },
	{ "weapon_mac10",      Kind::Smg,              30, "45acp" },
	{ "weapon_mp5navy",    Kind::Smg,              30, "9mm" },
	{ "weapon_mp7",        Kind::Smg,              30, "46x30" },
	{ "weapon_p90",        Kind::Smg,              50, "57mm" },
	{ "weapon_ump45",      Kind::Smg,              25, "45acp" },
	{ "weapon_tmp",        Kind::Smg,              30, "9mm" },
	{ "weapon_hkusp",      Kind::Pistol,           12, "45acp" },
	{ "weapon_coltpython", Kind::Pistol,            6, "357mag" },
	{ "weapon_glock18",    Kind::Pistol,           20, "9mm" },
	{ "weapon_deagle",     Kind::Pistol,            7, "50ae" },
	{ "weapon_fiveseven",  Kind::Pistol,           20, "57mm" },
	{ "weapon_elite",      Kind::Pistol,           15, "9mm" },
	{ "weapon_p228",       Kind::Pistol,           13, "357sig" },
	{ "weapon_m3",         Kind::Shotgun,           8, "12gauge" },
	{ "weapon_xm1014",     Kind::Shotgun,           7, "12gauge" },
	{ "weapon_serbu",      Kind::SecondaryShotgun,  3, "12gauge" },
};
}

const char *KindName( Kind k )
{
	switch( k )
	{
	case Kind::None: return "none";
	case Kind::Pistol: return "pistol";
	case Kind::Smg: return "smg";
	case Kind::Rifle: return "rifle";
	case Kind::Marksman: return "marksman";
	case Kind::Sniper: return "sniper";
	case Kind::Shotgun: return "shotgun";
	case Kind::SecondaryShotgun: return "secondary-shotgun";
	default: return "";
	}
}

int RowCount( void ) { return (int)( sizeof( kRows ) / sizeof( kRows[0] )); }
const Row &RowAt( int i ) { return kRows[i]; }

const Row *Find( const char *classname )
{
	if( !classname )
		return nullptr;
	for( int i = 0; i < RowCount(); i++ )
		if( !strcmp( kRows[i].classname, classname ))
			return &kRows[i];
	return nullptr;
}

int SpareAtSpawn( Kind k )
{
	switch( k )
	{
	case Kind::Rifle: case Kind::Marksman: case Kind::Sniper: return 2;
	case Kind::Smg: case Kind::Shotgun: return 3;
	case Kind::Pistol: case Kind::SecondaryShotgun: return 5;
	default: return 0;
	}
}

int SpareRounds( const char *classname )
{
	const Row *r = Find( classname );
	return r ? SpareAtSpawn( r->kind ) * r->magazine : 0;
}

int SpareFloor( Context c, const char *ammo )
{
	if( c != Context::Zombie || !ammo )
		return 0;
	if( !strcmp( ammo, "556nato" ) || !strcmp( ammo, "762x39" ) || !strcmp( ammo, "762nato" ))
		return kZombieRifleAmmoSpare;
	if( !strcmp( ammo, "9mm" ))
		return kZombie9mmSpare;
	if( !strcmp( ammo, "12gauge" ))
		return kZombie12GaugeSpare;
	return 0;
}

int TypeSpareAfter( Context c, int fromGunsSoFar, const char *classname )
{
	const Row *r = Find( classname );
	if( !r )
		return fromGunsSoFar;
	int spare = fromGunsSoFar + SpareAtSpawn( r->kind ) * r->magazine;
	const int floor = SpareFloor( c, r->ammo );
	if( spare < floor )
		spare = floor;
	return spare > kMaxReserve ? kMaxReserve : spare;
}

int CapFor( int playerLimit, int typeMax )
{
	return playerLimit >= 0 ? playerLimit : typeMax;
}
}
