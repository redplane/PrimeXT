/*
tf_armoury.cpp - Tactical Force P12e: armoury_entity item mapping, touch rule and summary (see tf_armoury.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_armoury.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/ump45.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/deagle.h"
#include "weapons/galil.h"
#include "weapons/ballistic_shield.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "weapons/tf_loadout.h"
#include "weapons/tf_weapon_registry.h"
#include <stdio.h>
#include <string.h>

namespace tf_armoury
{
namespace
{
const ItemMap kItems[] = {
	{ 10, "weapon_awp",        "AWP" },
	{ 11, "weapon_m3",         "M3" },
	{ 25, "weapon_hkusp",      "USP" },
	{ 29, "weapon_deagle",     "Desert Eagle" },	// P15ay.1: [RGD] weapons.h ARMOURY_DEAGLE = 29 gives the Desert Eagle again (the Colt Python from P11i until P15ay.1, now item 101 at the end of the table)
	{ 20, "weapon_famasg2",    "FAMAS" },	// P12o-B: [RGD] weapons.h:101 ARMOURY_FAMAS (ReGameDLL numbering); appended so At( 0..3 ) keep their indices
	{ 7, "weapon_aug",         "AUG" },	// P12r: [RGD] weapons.h:79-88 ARMOURY_AUG = 7 (a retail CS 1.6 item); appended so At( 0..4 ) keep their indices
	{ 21, "weapon_ar10",       "SG550" },	// P12s: [RGD] weapons.h:102 ARMOURY_SG550 = 21 (a ReGameDLL addition like the FAMAS 20: retail maps never contain it); appended so At( 0..5 ) keep their indices
	{ kTfItemBase, "weapon_mp7", "MP7" },	// P13b; P15au.2: a Tactical Force item (no CS counterpart; the human, 2026-12-10), no longer the CS item 0, which is the MP5 below
	{ 2, "weapon_p90",         "P90" },	// P13c: [RGD] weapons.h:83 ARMOURY_P90 = 2 (a retail CS 1.6 item); appended so At( 0..7 ) keep their indices
	{ 9, "weapon_dragunov",    "G3SG1" },	// P13d: [RGD] weapons.h:90 ARMOURY_G3SG1 = 9 (a retail CS 1.6 item; fy_dust_c11 has none, test with tf_dev_armoury 9); appended so At( 0..8 ) keep their indices
	{ 12, "weapon_xm1014",     "XM1014" },	// P14l: [RGD] weapons.h:93 ARMOURY_XM1014 = 12 (a retail CS 1.6 item); appended so At( 0..9 ) keep their indices
	{ 24, "weapon_glock18",    "Glock 18" },	// P14m, P15bw.1 (Glock 18 replaces the Glock 17): [RGD] weapons.h:105 ARMOURY_GLOCK18 = 24 (a retail CS 1.6 item); appended so At( 0..10 ) keep their indices
	{ 4, "weapon_ak47",        "AK-47" },	// P14v: [RGD] weapons.h:85 ARMOURY_AK47 = 4 (a retail CS 1.6 item); appended so At( 0..11 ) keep their indices
	{ 3, "weapon_mac10",       "MAC-10" },	// P14w: [RGD] weapons.h:84 ARMOURY_MAC10 = 3 (a retail CS 1.6 item); appended so At( 0..12 ) keep their indices
	{ 5, "weapon_sg552",       "SG 552" },	// P15q: [RGD] weapons.h ARMOURY_SG552 = 5 (a retail CS 1.6 item); appended so At( 0..13 ) keep their indices
	{ 14, "weapon_flashbang",  "Flashbang" },	// P15ag: [RGD] weapons.h ARMOURY_FLASHBANG = 14 (a retail CS 1.6 item); appended so At( 0..15 ) keep their indices
	{ 15, "weapon_m61",        "HE Grenade" },	// P15ac: [RGD] weapons.h ARMOURY_HEGRENADE = 15 (a retail CS 1.6 item); appended so At( 0..14 ) keep their indices
	{ 6, "weapon_m4a1",        "M4A1" },	// P15ao: [RGD] weapons.h ARMOURY_M4A1 = 6 (a retail CS 1.6 item); appended so At( 0..16 ) keep their indices
	{ 8, "weapon_scout",       "Scout" },	// P15ap: [RGD] weapons.h:89 ARMOURY_SCOUT = 8 (a retail CS 1.6 item; fy_dust_c11 has none, test with tf_dev_armoury 8); appended so At( 0..17 ) keep their indices
	{ 0, "weapon_mp5navy",     "MP5 Navy" },	// P15au.2: [RGD] weapons.h:81 ARMOURY_MP5NAVY = 0 (a retail CS 1.6 item; an entity with no item key is item 0); appended so At( 0..18 ) keep their indices
	{ 1, "weapon_tmp",         "TMP" },	// P15aw: [RGD] weapons.h ARMOURY_TMP = 1 (a retail CS 1.6 item); appended so At( 0..19 ) keep their indices
	{ kTfItemBase + 1, "weapon_coltpython", "Colt Python" },	// P15ay.1: a Tactical Force item (the human, 2026-12-10: "create another index for colt python"); appended so At( 0..20 ) keep their indices
	{ 22, "weapon_galil",        "Galil" },	// P15ay.2: [RGD] weapons.h ARMOURY_GALIL = 22 (a ReGameDLL item, like the FAMAS 20 and SG550 21); appended so At( 0..21 ) keep their indices
	{ BALLISTICSHIELD_ARMOURY_ITEM, "weapon_ballisticshield", "Tactical Shield" },	// P15az.5: [RGD] weapons.h ARMOURY_SHIELD = 19 (a ReGameDLL item, the Counter-Strike tactical shield); appended so At( 0..22 ) keep their indices
	{ 23, "weapon_ump45",         "UMP45" },	// P15bf.1: [RGD] weapons.h:104 ARMOURY_UMP45 = 23 (a ReGameDLL item, like the FAMAS 20, SG550 21, Galil 22); appended so At( 0..23 ) keep their indices
	{ 27, "weapon_fiveseven",    "Five-SeveN" },	// P15bl.1: [RGD] weapons.h:108 ARMOURY_FIVESEVEN = 27 (a retail CS 1.6 item); appended so At( 0..24 ) keep their indices
	{ 26, "weapon_elite",         "Elites" },	// P15ca.8: [RGD] weapons.h:107 ARMOURY_ELITE = 26 gives the Beretta M9 (human); appended so At( 0..25 ) keep their indices
	{ 28, "weapon_p228",          "P228" },	// P15ca.13: [RGD] weapons.h:109 ARMOURY_P228 = 28 (a retail CS 1.6 item); appended so At( 0..26 ) keep their indices
};
constexpr int kItemCount = (int)( sizeof( kItems ) / sizeof( kItems[0] ));
Tally g_mapTally;
}

// P13p: the one source of the model is the registry row (the weapon header p_ model); the armoury has no path of its own
const char *ModelFor( const ItemMap &m )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( m.classname );
	return e ? e->playerModel : nullptr;
}

const ItemMap *Find( int item )
{
	for( const ItemMap &m : kItems )
		if( m.item == item )
			return &m;
	return nullptr;
}

int Count( void ) { return kItemCount; }
const ItemMap &At( int index ) { return kItems[index]; }


TouchResult Decide( int remaining, int itemSlot, bool sameClassHeld, int otherClassInSlot, bool reserveAtCap )
{
	if( remaining <= 0 )
		return TouchResult::Empty;
	if( sameClassHeld )
		return reserveAtCap ? TouchResult::RefuseAtCap : TouchResult::TakeAmmo;
	if( tf_loadout::CanCarry( itemSlot, otherClassInSlot ) == tf_loadout::PickupDecision::DenySlotFull )
		return TouchResult::RefuseSlotFull;
	return TouchResult::TakeWeapon;
}

const char *TouchResultName( TouchResult r )
{
	switch( r )
	{
	case TouchResult::TakeWeapon: return "take-weapon";
	case TouchResult::TakeAmmo: return "take-ammo";
	case TouchResult::RefuseSlotFull: return "refuse-slot-full";
	case TouchResult::RefuseAtCap: return "refuse-at-cap";
	case TouchResult::Empty: return "empty";
	}
	return "";
}

void Reset( Tally &t )
{
	memset( &t, 0, sizeof( t ));
}

void NoteKept( Tally &t )
{
	t.kept++;
}

void NoteRemoved( Tally &t, int item )
{
	t.removed++;
	if( item >= 0 && item < kTrackedItems )
		t.perItem[item]++;
	else
		t.other++;
}

int Format( const Tally &t, char *out, int outSize )
{
	if( !out || outSize <= 0 )
		return 0;

	char buf[768];
	int n = snprintf( buf, sizeof( buf ), "kept %d of %d armoury_entity; removed %d", t.kept, t.kept + t.removed, t.removed );
	bool first = true;
	for( int i = 0; i < kTrackedItems && n < (int)sizeof( buf ); i++ )
	{
		if( !t.perItem[i] )
			continue;
		n += snprintf( buf + n, sizeof( buf ) - n, "%s%d x%d", first ? ": item " : ", ", i, t.perItem[i] );
		first = false;
	}
	if( t.other > 0 && n < (int)sizeof( buf ))
		n += snprintf( buf + n, sizeof( buf ) - n, "%sother x%d", first ? ": " : ", ", t.other );

	// copy with truncation; the output is always NUL-terminated
	int len = (int)strlen( buf );
	if( len > outSize - 1 )
		len = outSize - 1;
	memcpy( out, buf, len );
	out[len] = '\0';
	return len;
}

Tally &MapTally( void )
{
	return g_mapTally;
}

}
