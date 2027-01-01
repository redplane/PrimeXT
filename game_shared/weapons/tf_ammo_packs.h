/*
tf_ammo_packs.h - Tactical Force P15cu.7: ammunition packs by calibre (pure rules, no engine calls)
A loadout buys packs of the 12 ammo types for 1 point each (human 2026-12-30); a pack holds the rounds of its type. Compiled into the server, the client and the menu DLL.
The rule for every new gun: its ammo type has a row here (TestAmmoPackCoversGuns fails otherwise).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_ammo_packs
{
constexpr int kTypes = 12, kPackCost = 1, kMaxPacksPerType = 10;

struct Row
{
	const char *ammo;		// the tf_ammo name ("556nato")
	const char *displayName;	// the tf_ammo display name ("5.56 NATO"; a self-test checks they agree)
	int rounds;			// rounds in one pack
};

int Count( void );				// kTypes
const Row &At( int type );			// 0 .. kTypes - 1: the wire order (append-only)
int IndexOf( const char *ammo );		// -1 unknown / null / empty
int TypeOfGun( const char *classname );		// through tf_magazines::Find( classname )->ammo; -1 for a class with no gun row
int RoundsFor( int type, int packs );		// packs x rounds; 0 out of range
int PacksForRounds( int type, int rounds );	// ceil( rounds / pack rounds ), 0 for rounds <= 0, capped at kMaxPacksPerType; 0 for an unknown type
int PacksCost( const int packs[kTypes] );	// sum x kPackCost (a negative entry counts 0)
bool Compatible( int type, const char *primaryClass, const char *secondaryClass );	// a gun of the two slots uses this type
int DisplayOrder( const char *primaryClass, const char *secondaryClass, int out[kTypes] );	// the Primary's type, then the Secondary's (if different), then the rest in table order; returns kTypes
int GunRowText( const char *displayName, int spare, int packRounds, char *out, int size );	// "M4A1 - 2 spare magazines + 60 rounds" / "M4A1 - 2 spare magazines" (packRounds 0); length; always terminated
// P15cz.7 (R8): the spare a gun row of the loadout screen shows, given the other gun row (Primary <-> Secondary; null or "" = none)
struct GunRowSpareInfo { int magazines; int rounds; bool raised; bool shared; };
// magazines = SpareAtSpawn( kind ); plain = SpareRounds( gun ) ( + SpareRounds( other ) when it uses the same ammo ); rounds = max( plain, SpareFloor ) clamped;
// raised = rounds > plain; shared = the other gun uses the same ammo. A class not in tf_magazines: all zero.
GunRowSpareInfo GunRowSpare( const char *gunClass, const char *otherGunClass );
// !raised -> GunRowText( name, magazines, packRounds ); raised -> "%s - %d spare rounds[ (shared)][ + %d rounds]". Returns the length; always terminated; null safe.
int GunRowSpareText( const char *displayName, const GunRowSpareInfo &s, int packRounds, char *out, int size );
// D7.8 (human 2026-12-30): are the bought packs given at this spawn? true on a fy_ / aim_ melee-only map and for the VIP (packs are never lost)
bool GivenAtSpawn( bool meleeOnlyMap, bool vip );
// the wire token: one character per type, '0'..'9' then 'a' = 10
int EncodeToken( const int packs[kTypes], char *out, int size );	// 12, or -1 (size < 13 or a value outside 0..10)
bool DecodeToken( const char *tok, int len, int packs[kTypes] );	// false (packs zeroed) when len != 12 or a character is not 0-9 / a
// the old (P15cr.3) extra magazines of one slot's gun -> packs added (capped at kMaxPacksPerType); returns the packs added
int ConvertExtraMags( const char *gunClass, int extraMags, int packs[kTypes] );
}
