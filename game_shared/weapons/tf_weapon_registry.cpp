/*
tf_weapon_registry.cpp - Tactical Force P11j: the table of TF weapon codes

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_weapon_registry.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/deagle.h"
#include "weapons/galil.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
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
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "weapons/c4.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/knife.h"
#include "weapons/ballistic_shield.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_grenade.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/tf_dev_melee.h"
#endif

namespace tf_weapon_registry
{
namespace
{
const WeaponEntry kEntries[] = {
	{ HKUSP_CODE, "weapon_hkusp", WEAPON_HKUSP, "USP", HKUSP_TRIGGER_MODES, WeaponClass::Pistol, HKUSP_P_MODEL, HKUSP_WEIGHT_KG, HKUSP_LAST_SHOT_ANIM, HKUSP_HOLD_EXT, HKUSP_NAMED_ANIMS },
	{ COLTPYTHON_CODE, "weapon_coltpython", WEAPON_COLTPYTHON, "COLT PYTHON", COLTPYTHON_TRIGGER_MODES, WeaponClass::Pistol, COLTPYTHON_P_MODEL, COLTPYTHON_WEIGHT_KG, COLTPYTHON_LAST_SHOT_ANIM, COLTPYTHON_HOLD_EXT, COLTPYTHON_NAMED_ANIMS },	// P15av: the named set
	{ AWP_CODE, "weapon_awp", WEAPON_AWP, "AWP", AWP_TRIGGER_MODES, WeaponClass::SniperRifle, AWP_P_MODEL, AWP_WEIGHT_KG, AWP_LAST_SHOT_ANIM, AWP_HOLD_EXT, AWP_NAMED_ANIMS },	// P15aa: the named set
	{ M3_CODE, "weapon_m3", WEAPON_M3, "M3", M3_TRIGGER_MODES, WeaponClass::Shotgun, M3_P_MODEL, M3_WEIGHT_KG, M3_LAST_SHOT_ANIM, M3_HOLD_EXT, M3_NAMED_ANIMS, false, M3_SHOTGUN_ANIMS },	// P15ai: the shotgun set
	{ FAMASG2_CODE, "weapon_famasg2", WEAPON_FAMASG2, "FAMAS G2", FAMASG2_TRIGGER_MODES, WeaponClass::Rifle, FAMASG2_P_MODEL, FAMASG2_WEIGHT_KG, FAMASG2_LAST_SHOT_ANIM, FAMASG2_HOLD_EXT, FAMASG2_NAMED_ANIMS },	// P15am: the named set
	{ AUGA3_CODE, "weapon_aug", WEAPON_AUGA3, "AUG A3", AUGA3_TRIGGER_MODES, WeaponClass::MarksmanRifle, AUGA3_P_MODEL, AUGA3_WEIGHT_KG, AUGA3_LAST_SHOT_ANIM, AUGA3_HOLD_EXT, AUGA3_NAMED_ANIMS },	// P15ca.1: the AUG A3 (was the AUG A1, before it the AUG A2), the named set,
	{ AR10_CODE, "weapon_ar10", WEAPON_AR10, "AR-10", AR10_TRIGGER_MODES, WeaponClass::SniperRifle, AR10_P_MODEL, AR10_WEIGHT_KG, AR10_LAST_SHOT_ANIM, AR10_HOLD_EXT, AR10_NAMED_ANIMS },	// P15ab: the named set
	{ MP7_CODE, "weapon_mp7", WEAPON_MP7, "MP7", MP7_TRIGGER_MODES, WeaponClass::SubmachineGun, MP7_P_MODEL, MP7_WEIGHT_KG, MP7_LAST_SHOT_ANIM, MP7_HOLD_EXT, MP7_NAMED_ANIMS },	// P15ah: the named set
	{ MP5_CODE, "weapon_mp5navy", WEAPON_MP5NAVY, "MP5", MP5_TRIGGER_MODES, WeaponClass::SubmachineGun, MP5_P_MODEL, MP5_WEIGHT_KG, MP5_LAST_SHOT_ANIM, MP5_HOLD_EXT, MP5_NAMED_ANIMS },	// P15au.2: the CS MP5 Navy, Full-Auto and a 2-round Burst
	{ TMP_CODE, "weapon_tmp", WEAPON_TMP, "TMP", TMP_TRIGGER_MODES, WeaponClass::Pistol, TMP_P_MODEL, TMP_WEIGHT_KG, TMP_LAST_SHOT_ANIM, TMP_HOLD_EXT, TMP_NAMED_ANIMS },	// P15aw: the CS TMP, Semi and Full-Auto, one-handed hold; P15bn.1: a machine pistol in the Secondary slot
	{ P90_CODE, "weapon_p90", WEAPON_P90, "P90", P90_TRIGGER_MODES, WeaponClass::SubmachineGun, P90_P_MODEL, P90_WEIGHT_KG, P90_LAST_SHOT_ANIM, P90_HOLD_EXT, P90_NAMED_ANIMS },	// P15aj: the named set
	{ DRAGUNOV_CODE, "weapon_dragunov", WEAPON_DRAGUNOV, "DRAGUNOV", DRAGUNOV_TRIGGER_MODES, WeaponClass::SniperRifle, DRAGUNOV_P_MODEL, DRAGUNOV_WEIGHT_KG, DRAGUNOV_LAST_SHOT_ANIM, DRAGUNOV_HOLD_EXT, DRAGUNOV_NAMED_ANIMS },	// P15ar: the named set
	{ XM1014_CODE, "weapon_xm1014", WEAPON_XM1014, "XM1014", XM1014_TRIGGER_MODES, WeaponClass::Shotgun, XM1014_P_MODEL, XM1014_WEIGHT_KG, XM1014_LAST_SHOT_ANIM, XM1014_HOLD_EXT, XM1014_NAMED_ANIMS, false, XM1014_SHOTGUN_ANIMS },	// P15ak: the shotgun set
	{ GLOCK18_CODE, "weapon_glock18", WEAPON_GLOCK18, "GLOCK 18", GLOCK18_TRIGGER_MODES, WeaponClass::Pistol, GLOCK18_P_MODEL, GLOCK18_WEIGHT_KG, GLOCK18_LAST_SHOT_ANIM, GLOCK18_HOLD_EXT, GLOCK18_NAMED_ANIMS },
	{ GALIL_CODE, "weapon_galil", WEAPON_GALIL, "GALIL", GALIL_TRIGGER_MODES, WeaponClass::Rifle, GALIL_P_MODEL, GALIL_WEIGHT_KG, GALIL_LAST_SHOT_ANIM, GALIL_HOLD_EXT, GALIL_NAMED_ANIMS },	// P15ay.2: the CS Galil, Full-Auto only, the "ak47" rifle hold
	{ DEAGLE_CODE, "weapon_deagle", WEAPON_DEAGLE, "DESERT EAGLE", DEAGLE_TRIGGER_MODES, WeaponClass::Pistol, DEAGLE_P_MODEL, DEAGLE_WEIGHT_KG, DEAGLE_LAST_SHOT_ANIM, DEAGLE_HOLD_EXT, DEAGLE_NAMED_ANIMS },	// P15ay.1: the CS Desert Eagle, Semi only, one-handed hold
	{ AK47_CODE, "weapon_ak47", WEAPON_AK47, "AK-47", AK47_TRIGGER_MODES, WeaponClass::Rifle, AK47_P_MODEL, AK47_WEIGHT_KG, AK47_LAST_SHOT_ANIM, AK47_HOLD_EXT, AK47_NAMED_ANIMS },	// P15u: the named set
	{ MAC10_CODE, "weapon_mac10", WEAPON_MAC10, "MAC-10", MAC10_TRIGGER_MODES, WeaponClass::SubmachineGun, MAC10_P_MODEL, MAC10_WEIGHT_KG, MAC10_LAST_SHOT_ANIM, MAC10_HOLD_EXT, MAC10_NAMED_ANIMS },	// P15an: the named set, code mac-10
	{ C4_CODE, "weapon_c4", WEAPON_C4, "C4", C4_TRIGGER_MODES, WeaponClass::Equipment, C4_P_MODEL, C4_WEIGHT_KG, -1, C4_HOLD_EXT },	// P15d: no last-shot sequence
	{ SG552_CODE, "weapon_sg552", WEAPON_SG552, "SG 552", SG552_TRIGGER_MODES, WeaponClass::Rifle, SG552_P_MODEL, SG552_WEIGHT_KG, SG552_LAST_SHOT_ANIM, SG552_HOLD_EXT, SG552_NAMED_ANIMS },	// P15q
	{ M4A1_CODE, "weapon_m4a1", WEAPON_M4A1, "M4A1", M4A1_TRIGGER_MODES, WeaponClass::Rifle, M4A1_P_MODEL, M4A1_WEIGHT_KG, M4A1_LAST_SHOT_ANIM, M4A1_HOLD_EXT, M4A1_NAMED_ANIMS },	// P15ao
	{ SCOUT_CODE, "weapon_scout", WEAPON_SCOUT, "SCOUT", SCOUT_TRIGGER_MODES, WeaponClass::SniperRifle, SCOUT_P_MODEL, SCOUT_WEIGHT_KG, SCOUT_LAST_SHOT_ANIM, SCOUT_HOLD_EXT, SCOUT_NAMED_ANIMS },	// P15ap
	{ M61_CODE, "weapon_m61", WEAPON_M61, "M61", M61_TRIGGER_MODES, WeaponClass::Grenade, M61_P_MODEL, M61_WEIGHT_KG, -1, M61_HOLD_EXT, M61_NAMED_ANIMS, M61_GRENADE_ANIMS },	// P15ac
	{ FLASHBANG_CODE, "weapon_flashbang", WEAPON_FLASHBANG, "Flashbang", FLASHBANG_TRIGGER_MODES, WeaponClass::Grenade, FLASHBANG_P_MODEL, FLASHBANG_WEIGHT_KG, -1, FLASHBANG_HOLD_EXT, FLASHBANG_NAMED_ANIMS, FLASHBANG_GRENADE_ANIMS },	// P15ag
	{ KNIFE_CODE, "weapon_knife", WEAPON_KNIFE, "KNIFE", KNIFE_TRIGGER_MODES, WeaponClass::Melee, KNIFE_P_MODEL, KNIFE_WEIGHT_KG, -1, KNIFE_HOLD_EXT, KNIFE_NAMED_ANIMS, KNIFE_GRENADE_ANIMS, KNIFE_SHOTGUN_ANIMS, KNIFE_MELEE_ANIMS },	// P15as: the first melee weapon
	{ BALLISTICSHIELD_CODE, "weapon_ballisticshield", WEAPON_BALLISTICSHIELD, "SHIELD", BALLISTICSHIELD_TRIGGER_MODES, WeaponClass::Shield, BALLISTICSHIELD_P_MODEL, BALLISTICSHIELD_WEIGHT_KG, -1, BALLISTICSHIELD_HOLD_EXT, BALLISTICSHIELD_NAMED_ANIMS, BALLISTICSHIELD_GRENADE_ANIMS, BALLISTICSHIELD_SHOTGUN_ANIMS, BALLISTICSHIELD_MELEE_ANIMS, BALLISTICSHIELD_SHIELD_ANIMS },	// P15az.5: the ballistic shield, the first shield
	{ UMP45_CODE, "weapon_ump45", WEAPON_UMP45, "UMP-45", UMP45_TRIGGER_MODES, WeaponClass::SubmachineGun, UMP45_P_MODEL, UMP45_WEIGHT_KG, UMP45_LAST_SHOT_ANIM, UMP45_HOLD_EXT, UMP45_NAMED_ANIMS },	// P15bf.1: the CS UMP45, Semi and Full-Auto, the "mp5" hold
	{ FIVESEVEN_CODE, "weapon_fiveseven", WEAPON_FIVESEVEN, "FIVE SEVEN", FIVESEVEN_TRIGGER_MODES, WeaponClass::Pistol, FIVESEVEN_P_MODEL, FIVESEVEN_WEIGHT_KG, FIVESEVEN_LAST_SHOT_ANIM, FIVESEVEN_HOLD_EXT, FIVESEVEN_NAMED_ANIMS },	// P15bl.1; P15bq.1 (HUD name FIVE SEVEN): the CS Five-SeveN, Semi only, one-handed hold
	{ BERETTAM9_CODE, "weapon_elite", WEAPON_BERETTAM9, "BERETTA M9", BERETTAM9_TRIGGER_MODES, WeaponClass::Pistol, BERETTAM9_P_MODEL, BERETTAM9_WEIGHT_KG, BERETTAM9_LAST_SHOT_ANIM, BERETTAM9_HOLD_EXT, BERETTAM9_NAMED_ANIMS },	// P15ca.8: the Beretta M9 behind the CS class weapon_elite, one gun, Semi only, one-handed hold
	{ SERBU_CODE, "weapon_serbu", WEAPON_SERBU, "SUPER SHORTY", SERBU_TRIGGER_MODES, WeaponClass::Pistol, SERBU_P_MODEL, SERBU_WEIGHT_KG, SERBU_LAST_SHOT_ANIM, SERBU_HOLD_EXT, SERBU_NAMED_ANIMS, false, SERBU_SHOTGUN_ANIMS },	// P15ca.9: a Secondary shotgun (class Pistol, P15bn.1), the shotgun set
	{ P228_CODE, "weapon_p228", WEAPON_P228, "P228", P228_TRIGGER_MODES, WeaponClass::Pistol, P228_P_MODEL, P228_WEIGHT_KG, P228_LAST_SHOT_ANIM, P228_HOLD_EXT, P228_NAMED_ANIMS },	// P15ca.13: the CS P228, Semi only, one-handed hold
#ifdef TF_DEV_TESTS
	{ TF_DEVMELEE_CODE, "weapon_devmelee", WEAPON_TF_DEVMELEE, "DEV MELEE", KNIFE_TRIGGER_MODES, WeaponClass::Melee, KNIFE_P_MODEL, KNIFE_WEIGHT_KG, -1, KNIFE_HOLD_EXT, false, false, false, true },	// P15as: the droppable dev melee weapon (knife models)
	{ TF_DEVGRENADE1_CODE, "weapon_devgrenade1", WEAPON_TF_DEVGRENADE1, "DEV GREN 1", M61_TRIGGER_MODES, WeaponClass::Grenade, M61_P_MODEL, M61_WEIGHT_KG, -1, M61_HOLD_EXT, false, true },
	{ TF_DEVGRENADE2_CODE, "weapon_devgrenade2", WEAPON_TF_DEVGRENADE2, "DEV GREN 2", M61_TRIGGER_MODES, WeaponClass::Grenade, M61_P_MODEL, M61_WEIGHT_KG, -1, M61_HOLD_EXT, false, true },
	{ TF_DEVGRENADE3_CODE, "weapon_devgrenade3", WEAPON_TF_DEVGRENADE3, "DEV GREN 3", M61_TRIGGER_MODES, WeaponClass::Grenade, M61_P_MODEL, M61_WEIGHT_KG, -1, M61_HOLD_EXT, false, true },
	{ METER_CODE, "weapon_meter", WEAPON_TF_METER, "METER", METER_TRIGGER_MODES, WeaponClass::Tool, METER_P_MODEL, METER_WEIGHT_KG, -1, METER_HOLD_EXT, METER_NAMED_ANIMS },	// P15ae: the dev measuring tool on the AR-10 models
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

const char *WeaponClassName( WeaponClass c )
{
	switch( c )
	{
	case WeaponClass::Pistol: return "pistol";
	case WeaponClass::Shotgun: return "shotgun";
	case WeaponClass::Rifle: return "rifle";
	case WeaponClass::MarksmanRifle: return "marksman-rifle";
	case WeaponClass::SniperRifle: return "sniper-rifle";
	case WeaponClass::SubmachineGun: return "submachine-gun";
	case WeaponClass::Equipment: return "equipment";
	case WeaponClass::Grenade: return "grenade";
	case WeaponClass::Tool: return "tool";
	case WeaponClass::Melee: return "melee";
	case WeaponClass::Shield: return "shield";
	}
	return "";
}

const WeaponEntry *FindByCode( const char *code )
{
	if( !code || !*code )
		return nullptr;
	for( const WeaponEntry &e : kEntries )
		if( EqualNoCase( e.code, code ))
			return &e;
	return nullptr;
}

const WeaponEntry *FindByClassname( const char *classname )
{
	if( !classname || !*classname )
		return nullptr;
	for( const WeaponEntry &e : kEntries )
		if( EqualNoCase( e.classname, classname ))
			return &e;
	return nullptr;
}

const WeaponEntry *FindById( int weaponId )
{
	for( const WeaponEntry &e : kEntries )
		if( e.weaponId == weaponId )
			return &e;
	return nullptr;
}

const WeaponEntry *Resolve( const char *arg )
{
	const WeaponEntry *e = FindByCode( arg );
	return e ? e : FindByClassname( arg );
}

int Count( void ) { return (int)( sizeof( kEntries ) / sizeof( kEntries[0] )); }

const WeaponEntry &At( int index ) { return kEntries[index]; }

}
