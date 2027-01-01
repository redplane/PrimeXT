/*
tf_ammo_packs.cpp - Tactical Force P15cu.7: the ammo pack table (see tf_ammo_packs.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_ammo_packs.h"
#include "tf_magazines.h"
#include <string.h>
#include <stdio.h>

namespace tf_ammo_packs
{
namespace
{
// human 2026-12-30: .338 10, 5.56 30, 9 mm 30, .45 ACP 30; Q18: 5.7x28 30; the rest by the pack rule (one magazine of the long gun, two of a pistol-only calibre)
const Row kRows[kTypes] =
{
	{ "338mag",  ".338 Lapua Magnum", 10 },
	{ "762nato", "7.62 NATO",         10 },
	{ "556nato", "5.56 NATO",         30 },
	{ "762x39",  "7.62x39mm",         30 },
	{ "9mm",     "9x19mm",            30 },
	{ "45acp",   ".45 ACP",           30 },
	{ "46x30",   "4.6x30mm",          30 },
	{ "57mm",    "5.7x28mm",          30 },
	{ "357sig",  ".357 SIG",          26 },
	{ "50ae",    ".50 AE",            14 },
	{ "357mag",  ".357 Magnum",       12 },
	{ "12gauge", "12-gauge",           8 },
};
}

int Count( void ) { return kTypes; }

const Row &At( int type ) { return kRows[type]; }

int IndexOf( const char *ammo )
{
	if( !ammo || !*ammo )
		return -1;
	for( int i = 0; i < kTypes; i++ )
		if( !strcmp( kRows[i].ammo, ammo ))
			return i;
	return -1;
}

int TypeOfGun( const char *classname )
{
	const tf_magazines::Row *r = tf_magazines::Find( classname );
	return r ? IndexOf( r->ammo ) : -1;
}

int RoundsFor( int type, int packs )
{
	if( type < 0 || type >= kTypes || packs <= 0 )
		return 0;
	return packs * kRows[type].rounds;
}

int PacksForRounds( int type, int rounds )
{
	if( type < 0 || type >= kTypes || rounds <= 0 )
		return 0;
	const int n = ( rounds + kRows[type].rounds - 1 ) / kRows[type].rounds;
	return n > kMaxPacksPerType ? kMaxPacksPerType : n;
}

int PacksCost( const int packs[kTypes] )
{
	int n = 0;
	for( int i = 0; i < kTypes; i++ )
		if( packs[i] > 0 )
			n += packs[i] * kPackCost;
	return n;
}

bool Compatible( int type, const char *primaryClass, const char *secondaryClass )
{
	if( type < 0 || type >= kTypes )
		return false;
	return TypeOfGun( primaryClass ) == type || TypeOfGun( secondaryClass ) == type;
}

int DisplayOrder( const char *primaryClass, const char *secondaryClass, int out[kTypes] )
{
	bool used[kTypes] = {};
	int n = 0;
	const int first[2] = { TypeOfGun( primaryClass ), TypeOfGun( secondaryClass ) };
	for( int k = 0; k < 2; k++ )
		if( first[k] >= 0 && !used[first[k]] )
		{
			used[first[k]] = true;
			out[n++] = first[k];
		}
	for( int i = 0; i < kTypes; i++ )
		if( !used[i] )
			out[n++] = i;
	return n;
}

int GunRowText( const char *displayName, int spare, int packRounds, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	const char *name = displayName ? displayName : "";
	int n;
	if( packRounds > 0 )
		n = snprintf( out, size, "%s - %d spare magazines + %d rounds", name, spare, packRounds );
	else
		n = snprintf( out, size, "%s - %d spare magazines", name, spare );
	if( n < 0 ) { out[0] = 0; return 0; }
	if( n >= size ) n = size - 1;
	out[n] = 0;
	return n;
}

GunRowSpareInfo GunRowSpare( const char *gunClass, const char *otherGunClass )
{
	GunRowSpareInfo r = { 0, 0, false, false };
	const tf_magazines::Row *g = tf_magazines::Find( gunClass );
	if( !g )
		return r;
	r.magazines = tf_magazines::SpareAtSpawn( g->kind );
	int plain = tf_magazines::SpareRounds( gunClass );
	const tf_magazines::Row *o = tf_magazines::Find( otherGunClass );
	if( o && g->ammo && o->ammo && !strcmp( g->ammo, o->ammo ))
	{
		r.shared = true;
		plain += tf_magazines::SpareRounds( otherGunClass );
	}
	int rounds = plain;
	const int floor = tf_magazines::SpareFloor( g->ammo );
	if( rounds < floor )
		rounds = floor;
	if( rounds > tf_magazines::kMaxReserve )
		rounds = tf_magazines::kMaxReserve;
	r.rounds = rounds;
	r.raised = rounds > plain;
	return r;
}

int GunRowSpareText( const char *displayName, const GunRowSpareInfo &s, int packRounds, char *out, int size )
{
	if( !s.raised )
		return GunRowText( displayName, s.magazines, packRounds, out, size );
	if( !out || size <= 0 )
		return 0;
	const char *name = displayName ? displayName : "";
	const char *sh = s.shared ? " (shared)" : "";
	int n;
	if( packRounds > 0 )
		n = snprintf( out, size, "%s - %d spare rounds%s + %d rounds", name, s.rounds, sh, packRounds );
	else
		n = snprintf( out, size, "%s - %d spare rounds%s", name, s.rounds, sh );
	if( n < 0 ) { out[0] = 0; return 0; }
	if( n >= size ) n = size - 1;
	out[n] = 0;
	return n;
}

bool GivenAtSpawn( bool meleeOnlyMap, bool vip )
{
	( void )meleeOnlyMap;	// human 2026-12-30 "1. Yes": a melee-only map still gives the bought rounds
	( void )vip;		// human 2026-12-30 "2. Yes": the VIP carries his bought rounds on top of his kit
	return true;
}

int EncodeToken( const int packs[kTypes], char *out, int size )
{
	if( !out || size < kTypes + 1 )
		return -1;
	for( int i = 0; i < kTypes; i++ )
	{
		if( packs[i] < 0 || packs[i] > kMaxPacksPerType )
			return -1;
		out[i] = packs[i] == kMaxPacksPerType ? 'a' : (char)( '0' + packs[i] );
	}
	out[kTypes] = 0;
	return kTypes;
}

bool DecodeToken( const char *tok, int len, int packs[kTypes] )
{
	for( int i = 0; i < kTypes; i++ )
		packs[i] = 0;
	if( !tok || len != kTypes )
		return false;
	int tmp[kTypes];
	for( int i = 0; i < kTypes; i++ )
	{
		const char c = tok[i];
		if( c >= '0' && c <= '9' )
			tmp[i] = c - '0';
		else if( c == 'a' )
			tmp[i] = kMaxPacksPerType;
		else
			return false;
	}
	for( int i = 0; i < kTypes; i++ )
		packs[i] = tmp[i];
	return true;
}

int ConvertExtraMags( const char *gunClass, int extraMags, int packs[kTypes] )
{
	const tf_magazines::Row *r = tf_magazines::Find( gunClass );
	const int type = r ? IndexOf( r->ammo ) : -1;
	if( type < 0 || extraMags <= 0 )
		return 0;
	const int add = PacksForRounds( type, extraMags * r->magazine );
	const int before = packs[type] > 0 ? packs[type] : 0;
	int after = before + add;
	if( after > kMaxPacksPerType )
		after = kMaxPacksPerType;
	packs[type] = after;
	return after - before;
}
}
