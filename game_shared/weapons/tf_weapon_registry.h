/*
tf_weapon_registry.h - Tactical Force P11j: the table of TF weapon codes (pure, no engine calls)
Used by the `give <code>` console command. One row per TF weapon; a new weapon adds its row here. The HUD slot is not stored:
it is read from CBaseWeaponContext::ItemInfoArray[ weaponId ].iSlot, the same value the slot rule uses.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_trigger_mode.h"

namespace tf_weapon_registry
{

// P12q: what a weapon is. Only sniper rifles hide the dynamic crosshair while not zoomed (human 2026-11-29).
enum class WeaponClass : unsigned char { Pistol = 0, Shotgun, Rifle, MarksmanRifle, SniperRifle, SubmachineGun, Equipment, Grenade, Tool, Melee, Shield };	// P15az.5: Shield = a shield carried in the Primary slot (not a gun: no ammo, no accuracy, no NPC use); P15d: Equipment = the C4 (carried, never fires: no crosshair, no flash, no accuracy profile, no NPC use)
constexpr bool HidesHipCrosshair( WeaponClass c ) { return c == WeaponClass::SniperRifle; }
constexpr bool BotMayCarry( WeaponClass c ) { return c != WeaponClass::Shield; }	// P15az.5 (D12): a bot never gets or picks up a shield (it would not fight with only a shield in hand)
constexpr bool HidesCrosshair( WeaponClass c ) { return c == WeaponClass::Equipment || c == WeaponClass::Shield; }	// P15ac: a Grenade shows the crosshair	// P15d: the C4 shows no crosshair at all (the scope table drives HidesHipCrosshair)
const char *WeaponClassName( WeaponClass c );	// "pistol", "shotgun", "rifle", "marksman-rifle", "sniper-rifle", "submachine-gun", "equipment", "grenade", "tool", "melee", "shield"; "" out of range

struct WeaponEntry
{
	const char *code;		// "hk-usp"
	const char *classname;		// "weapon_hkusp"
	int weaponId;			// WEAPON_HKUSP
	const char *hudName;		// short name on the HUD ammo panel (P12f); A-Z 0-9 space only
	tf_trigger::ModeDef triggerModes;	// P12i: the supported firing modes and the default (the same constant the weapon's constructor passes)
	WeaponClass weaponClass;	// P12q
	const char *playerModel;	// P13m: <W>_P_MODEL, the one source of the p_ model path
	float weightKg;			// P14c: <W>_WEIGHT_KG, the loaded weight; the speed penalty is tf_speed::PenaltyFromWeight( weightKg ) (players and NPCs)
	int lastShotAnim;		// P14i: <W>_LAST_SHOT_ANIM, the v_ model's last-shot sequence, -1 = none
	const char *holdExt;		// P14w: <W>_HOLD_EXT, the third-person extension the weapon's Deploy passes (never null); the NPC hold reads it
	bool namedAnims = false;	// P15p: <W>_NAMED_ANIMS, the weapon runs on the named 11-animation set (tf_weapon_anim.h); a row omits it = false
	bool grenadeAnims = false;	// P15ac: <W>_GRENADE_ANIMS, the weapon runs on the 5-animation grenade set; never together with namedAnims
	bool shotgunAnims = false;	// P15ai: <W>_SHOTGUN_ANIMS, the 14-animation shotgun set; never together with namedAnims or grenadeAnims
	bool meleeAnims = false;	// P15as: <W>_MELEE_ANIMS, the 6-animation melee set; never together with another set
	bool shieldAnims = false;	// P15az.5: <W>_SHIELD_ANIMS, the shield set (idle, draw, holster, bash); never together with another set
};

const WeaponEntry *FindByCode( const char *code );		// case-insensitive; nullptr or "" -> nullptr
const WeaponEntry *FindByClassname( const char *classname );	// case-insensitive
const WeaponEntry *FindById( int weaponId );			// P12i: nullptr for an id with no row (log names, self-test)
const WeaponEntry *Resolve( const char *arg );			// FindByCode, then FindByClassname
int Count( void );
const WeaponEntry &At( int index );

}
