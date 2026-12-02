/*
c4.h - Tactical Force P15d: the C4 weapon context (weapon_c4, as in Counter-Strike; planting is P15e)
HUD slot 5 (iSlot 4, key 5), position 0, no ammo, no clip, no firing: it is carried, deployed, dropped and picked up here.
Values: [RGD] ReGameDLL_CS 1f16a7f2 wpn_shared/wpn_c4.cpp / weapons.h / weapontype.h; [human] 2026-12-03 where noted (P15d design Q-D1 to Q-D3).
Sustained-fire accuracy: exempt by construction. The C4 fires no shot, so the per-shot drop is never applied; it keeps the defaults
(no SetSustainedAccuracy, no tf_accuracy::SustainedFor row) and TestWeaponSustained asserts it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapon_layer.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_trigger_mode.h"
#include <memory>

#define WEAPON_C4		32	// [human] Q-D2: the first id of the 6-bit m_iId (game_dir/delta.lst); ids 1-31 are the 5-bit range
#define C4_CODE			"c4"
#define C4_CLASSNAME		weapon_c4
#define C4_V_MODEL		TF_WEAPON_MODEL( C4_CODE, "v" )
#define C4_P_MODEL		TF_WEAPON_MODEL( C4_CODE, "p" )	// P13m/P13p: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry, the floor)
#define C4_PLANTED_MODEL	C4_P_MODEL	// [human] Q-D1: the planted bomb (P15e) draws the p_ model with the weapon's ground row; there is no w_c4
#define C4_HOLD_EXT		"c4"		// third-person hold extension ([RGD] wpn_c4.cpp:60-74); the registry row's holdExt
#define C4_WEIGHT		3		// [RGD] weapontype.h (HL auto-switch weight)
#define C4_WEIGHT_KG		0.0f		// [RGD] weapons.h: max speed 250 with the C4 in hand = no penalty
#define C4_TRIGGER_MODES	tf_trigger::kSemiOnly	// Primary = start planting (P15e); no mode switch
static_assert( tf_trigger::IsValidDef( C4_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
#define C4_ARMING_TIME		3.0f		// [RGD] weapons.h:860: the keypad animation, used by P15e
#define C4_CLICK_SOUND		"weapons/c4_click.wav"	// the path the pack's v_ model events ask for (not renamed: the model is not edited)
#define C4_NEXT_ATTACK_STUB	1.0f		// [RGD] wpn_c4.cpp:126-131 (the P15d stub: "must be planted at a bomb site" text)
#define C4_IDLE_MIN		10.0f		// [RGD] wpn_c4.cpp:285-320: an idle replay every 10 to 15 s
#define C4_IDLE_MAX		15.0f
#define C4_DEPLOY_DELAY		0.75f		// CS DefaultDeploy, as every weapon

// By sequence index of the pack's v_ model (design 2.1, confirmed by eye): 0 idle (still), 1 draw, 2 drop (place), 3 arm (keypad, clicks).
enum c4_anim_e
{
	C4_IDLE = 0,
	C4_DRAW,
	C4_DROP,
	C4_ARM
};

class CC4WeaponContext : public CBaseWeaponContext
{
public:
	CC4WeaponContext() = delete;
	CC4WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CC4WeaponContext() = default;

	int iItemSlot() override { return 5; }	// server item-list index; the HUD slot is ItemInfo::iSlot = 4 (key 5)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	bool IsUseable() override { return true; }	// no ammo, no clip: never "empty" (the base rule reads m_rgAmmo[-1])
	const char *PlayerWeaponModel() const override { return C4_P_MODEL; }
	float WeightKg() const override { return C4_WEIGHT_KG; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// none
	void Reload() override {}		// none
	void WeaponIdle() override;
	void ItemPostFrameBegin() override;	// P15e: the arming runs every frame while the player holds Fire (the trigger is semi: PrimaryAttack runs once per click)
	void Holster() override;		// P15e: switching away cancels an arming

	// P15e: what the plant step (server/tf_bomb.cpp) asks of the weapon
	void PlayAnim( int anim ) { SendWeaponAnim( anim ); }
	void DelayAttack( float seconds );
	void DelayIdle( float seconds );
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CC4WeaponContext> {
	static constexpr int32_t value = WEAPON_C4;
};
