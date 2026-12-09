/*
glock17.h - Tactical Force P14m: the Glock 17 weapon context (CS 1.6 Glock 18, semi-automatic mode only)
Secondary slot (key 2, position 2), semi-automatic, 17 round magazine of 9mm (a tf_ammo type, id 24), no burst, no secondary fire.
Values: [RGD] ReGameDLL_CS 1f16a7f2 wpn_glock18.cpp / weapons.h / weapontype.h (cited per value); [human] 2026-12-01 where noted.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapons/tf_gun_weapon.h"
#include "weapon_layer.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_shoot_anim.h"
#include <memory>

#define WEAPON_GLOCK17		27	// the lowest free id after the XM1014 (25) and the Colt Python (26); m_iId is 5 bits
#define GLOCK17_CODE		"glock-17"	// P15q (human, 2026-12-04): the asset code, models/weapons/glock-17/{v,p}_glock-17.mdl (was "glock17"); the class stays weapon_glock17
#define GLOCK17_CLASSNAME	weapon_glock17
#define GLOCK17_P_MODEL		TF_WEAPON_MODEL( GLOCK17_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define GLOCK17_HOLD_EXT	"onehanded"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define GLOCK17_MAX_CLIP	17	// [human] 2026-12-01 (CS Glock 18: 20, weapontype.h:191)
#define GLOCK17_CHAMBER		true	// [human] 2026-12-01: a reload with a round loaded gives 17 + 1 (as the USP)
#define GLOCK17_EJECTS_SHELLS	true
#define GLOCK17_DEFAULT_GIVE	17	// [human] a new weapon is loaded
#define GLOCK17_DEFAULT_CARRY	51	// [human] 2026-12-01: reserve a new Glock brings (3 magazines of 17); the 9mm carry limit is 120
#define GLOCK17_AMMO		"9mm"	// a tf_ammo name; the carry limit comes from the ammo table
#define GLOCK17_WEIGHT		5	// [RGD] weapontype.h:219
#define GLOCK17_WEIGHT_KG	0.9f	// the Glock 17 loaded, about 0.905 kg (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define GLOCK17_DAMAGE		28	// [human] 2026-12-01: the CS 25 + 10 % = 27.5, set to the whole number 28 (base damage stays an integer)
#define GLOCK17_RANGE_MODIFIER	0.75f	// [RGD] weapons.h:1062
#define GLOCK17_DISTANCE	8192.0f	// [RGD] wpn_glock18.cpp FireBullets3
#define GLOCK17_CYCLE_TIME	0.15f	// [RGD] wpn_glock18.cpp semi fire: 0.2 - 0.05
#define GLOCK17_RELOAD_TIME	2.2f	// [RGD] weapons.h:1063
#define GLOCK17_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp:1509 (CS DefaultDeploy)
#define GLOCK17_TRIGGER_MODES	tf_trigger::kSemiOnly	// semi only, no burst
static_assert( tf_trigger::IsValidDef( GLOCK17_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
// P12i A6 / P15p: used only when the model cannot be read (the named set reads every length from the v_ model)
#define GLOCK17_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 40.0f )	// shoot
#define GLOCK17_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 21, 35.0f )	// shoot_empty (last round)

// P15q: the Glock 17 runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in its right-handed v_ model (the human's skins folder). The index enum of the old pack model is gone.
#define GLOCK17_NAMED_ANIMS	true
#define GLOCK17_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index
// P11h / P15q: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), tuned by eye on the right-handed model
#define GLOCK17_SHELL_UP	-10.0f
#define GLOCK17_SHELL_FORWARD	13.0f
#define GLOCK17_SHELL_RIGHT	5.0f

class CGlock17WeaponContext : public CBasePlayerGun
{
public:
	CGlock17WeaponContext() = delete;
	CGlock17WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CGlock17WeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index (as the USP); the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return GLOCK17_P_MODEL; }
	float WeightKg() const override { return GLOCK17_WEIGHT_KG; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// no burst, no secondary fire
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15q: used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireGlock17;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CGlock17WeaponContext> {
	static constexpr int32_t value = WEAPON_GLOCK17;
};
