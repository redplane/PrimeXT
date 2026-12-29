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
	{ "weapon_ak47",       Kind::Rifle,            30 },
	{ "weapon_famasg2",    Kind::Rifle,            30 },
	{ "weapon_galil",      Kind::Rifle,            35 },
	{ "weapon_m4a1",       Kind::Rifle,            30 },
	{ "weapon_sg552",      Kind::Rifle,            30 },
	{ "weapon_aug",        Kind::Marksman,         30 },
	{ "weapon_awp",        Kind::Sniper,           10 },
	{ "weapon_scout",      Kind::Sniper,           10 },
	{ "weapon_ar10",       Kind::Sniper,           30 },
	{ "weapon_dragunov",   Kind::Sniper,           10 },
	{ "weapon_mac10",      Kind::Smg,              30 },
	{ "weapon_mp5navy",    Kind::Smg,              30 },
	{ "weapon_mp7",        Kind::Smg,              30 },
	{ "weapon_p90",        Kind::Smg,              50 },
	{ "weapon_ump45",      Kind::Smg,              25 },
	{ "weapon_tmp",        Kind::Smg,              30 },
	{ "weapon_hkusp",      Kind::Pistol,           12 },
	{ "weapon_coltpython", Kind::Pistol,            6 },
	{ "weapon_glock18",    Kind::Pistol,           20 },
	{ "weapon_deagle",     Kind::Pistol,            7 },
	{ "weapon_fiveseven",  Kind::Pistol,           20 },
	{ "weapon_elite",      Kind::Pistol,           15 },
	{ "weapon_p228",       Kind::Pistol,           13 },
	{ "weapon_m3",         Kind::Shotgun,           8 },
	{ "weapon_xm1014",     Kind::Shotgun,           7 },
	{ "weapon_serbu",      Kind::SecondaryShotgun,  3 },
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

int CapFor( int playerLimit, int typeMax )
{
	return playerLimit >= 0 ? playerLimit : typeMax;
}

int ExtraCost( Kind k )
{
	switch( k )
	{
	case Kind::Pistol: case Kind::SecondaryShotgun: return 1;
	case Kind::Smg: case Kind::Shotgun: return 2;
	case Kind::Rifle: case Kind::Marksman: return 3;
	case Kind::Sniper: return 4;
	default: return 0;
	}
}

int ExtraCostFor( const char *classname )
{
	const Row *r = Find( classname );
	return r ? ExtraCost( r->kind ) : 0;
}

int SpareText( const char *displayName, int spare, int extra, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	const char *name = displayName ? displayName : "";
	int n;
	if( extra > 0 )
		n = snprintf( out, size, "%s - %d + %d spare magazines", name, spare, extra );
	else
		n = snprintf( out, size, "%s - %d spare magazines", name, spare );
	if( n < 0 ) { out[0] = 0; return 0; }
	if( n >= size ) n = size - 1;
	out[n] = 0;
	return n;
}
}
