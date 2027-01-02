/*
glock18.h - Tactical Force P15bw.1: the Glock 18 weapon context (CS 1.6 Glock 18, semi-automatic mode only)
Secondary slot (key 2, position 2), semi-automatic, 20 round magazine of 9mm (a tf_ammo type, id 24), no burst, no secondary fire.
Values: [RGD] ReGameDLL_CS 1f16a7f2 wpn_glock18.cpp / weapons.h / weapontype.h (cited per value); [human] 2026-12-16 where noted.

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

#define WEAPON_GLOCK18		27	// the Glock 17 id (P15bw.1 replaces it in place); m_iId is 5 bits
#define GLOCK18_CODE		"glock-18"	// P15bw.1: models/weapons/glock-18/{v,p}_glock-18.mdl; class weapon_glock18
#define GLOCK18_CLASSNAME	weapon_glock18
#define GLOCK18_P_MODEL		TF_WEAPON_MODEL( GLOCK18_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define GLOCK18_HOLD_EXT	"onehanded"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define GLOCK18_MAX_CLIP	20	// [human] 2026-12-16 = [RGD] weapontype.h:191
#define GLOCK18_CHAMBER		true	// a reload with a round loaded gives 20 + 1
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define GLOCK18_MAX_ACCURACY	99.0f
#define GLOCK18_MIN_ACCURACY	85.0f
#define GLOCK18_ACCURACY_DROP	1.0f
#define GLOCK18_ACCURACY_RESTORE_TIME	0.10f
#define GLOCK18_EJECTS_SHELLS	true
#define GLOCK18_DEFAULT_GIVE	20	// a new weapon is loaded
#define GLOCK18_DEFAULT_CARRY	90	// [human] 2026-12-16: "make 90 for all": the reserve a new Glock 18 brings, as the MP5 / TMP; = the 9mm carry limit 90
#define GLOCK18_AMMO		"9mm"	// a tf_ammo name; the carry limit comes from the ammo table
#define GLOCK18_WEIGHT		5	// [RGD] weapontype.h:219
#define GLOCK18_WEIGHT_KG	0.9f	// the Glock 18 loaded, about 0.9 kg (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define GLOCK18_DAMAGE		28	// [human] 2026-12-16: 28 like the Glock 17 (CS 25 + 10 % = 27.5 -> 28; [RGD] weapons.h:1061)
#define GLOCK18_RANGE_MODIFIER	0.75f	// [RGD] weapons.h:1062
#define GLOCK18_DISTANCE	8192.0f	// [RGD] wpn_glock18.cpp FireBullets3
#define GLOCK18_CYCLE_TIME	0.15f	// [RGD] wpn_glock18.cpp semi fire: 0.2 - 0.05
#define GLOCK18_DRY_DELAY	0.2f	// [RGD] wpn_glock18.cpp:197
#define GLOCK18_RELOAD_TIME	2.2f	// [RGD] weapons.h:1063
#define GLOCK18_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp:1509 (CS DefaultDeploy)
#define GLOCK18_TRIGGER_MODES	tf_trigger::kSemiOnly	// semi only, no burst
static_assert( tf_trigger::IsValidDef( GLOCK18_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
// P12i A6 / P15p: used only when the model cannot be read (the named set reads every length from the v_ model)
#define GLOCK18_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 30.0f )	// shoot
#define GLOCK18_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 31, 30.0f )	// shoot_empty (last round)

// P15q: the Glock 18 runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in its right-handed v_ model (the human's skins folder). The index enum of the old pack model is gone.
#define GLOCK18_NAMED_ANIMS	true
#define GLOCK18_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index
// P11h / P15q: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), tuned by eye on the right-handed model
#define GLOCK18_SHELL_UP	-1.5f
#define GLOCK18_SHELL_FORWARD	16.0f
#define GLOCK18_SHELL_RIGHT	3.6f

class CGlock18WeaponContext : public CBasePlayerGun
{
public:
	CGlock18WeaponContext() = delete;
	CGlock18WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CGlock18WeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index (as the USP); the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return GLOCK18_P_MODEL; }
	float WeightKg() const override { return GLOCK18_WEIGHT_KG; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// no burst, no secondary fire
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15q: used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireGlock18;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CGlock18WeaponContext> {
	static constexpr int32_t value = WEAPON_GLOCK18;
};
