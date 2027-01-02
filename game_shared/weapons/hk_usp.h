/*
hk_usp.h - Tactical Force P11c: the HK USP weapon context (CS 1.6 unsilenced USP behaviour)
Secondary slot (key 2), semi-automatic, 12 round magazine of .45 ACP (a tf_ammo type), no secondary fire.
Values: [RGD] ReGameDLL_CS 1f16a7f2 wpn_usp.cpp / weapontype.h (cited per value in hk_usp.cpp).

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

#define WEAPON_HKUSP		16	// CS 1.6 WEAPON_USP id; the Half-Life ids 1-15 are not reused (P11a)
#define HKUSP_CODE		"hk-usp"
#define HKUSP_WEIGHT_KG	0.9f	// P14c: loaded weight, HK USP, about 0.9 kg loaded (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define HKUSP_P_MODEL	TF_WEAPON_MODEL( HKUSP_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define HKUSP_HOLD_EXT	"onehanded"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define HKUSP_CLASSNAME		weapon_hkusp
#define HKUSP_MAX_CLIP		12	// [RGD] weapontype.h:202
#define HKUSP_CHAMBER		true	// a reload with a round loaded gives 12 + 1. TF deviation from CS 1.6 (CS has no chambered round); human request 2026-11-28
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define HKUSP_MAX_ACCURACY	99.0f
#define HKUSP_MIN_ACCURACY	85.0f
#define HKUSP_ACCURACY_DROP	1.0f
#define HKUSP_ACCURACY_RESTORE_TIME	0.10f
#define HKUSP_EJECTS_SHELLS	true	// P11h: the USP ejects a shell on every shot
#define HKUSP_DEFAULT_GIVE	12	// [RGD] weapontype.h:172
#define HKUSP_DEFAULT_CARRY	100	// P12m (human 2026-11-29): reserve a new USP brings
#define HKUSP_AMMO		"45acp"	// a tf_ammo name; the carry limit comes from the ammo table
#define HKUSP_WEIGHT		5	// [RGD] weapontype.h:233
#define HKUSP_CYCLE_TIME	0.15f	// [RGD] wpn_usp.cpp USPFire: 0.225 - 0.075
#define HKUSP_RELOAD_TIME	2.7f	// [RGD] weapons.h:516
#define HKUSP_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp:1509 (CS DefaultDeploy)
#define HKUSP_TRIGGER_MODES	tf_trigger::kSemiOnly	// P12i A4: supported Semi, default Semi
static_assert( tf_trigger::IsValidDef( HKUSP_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
// P12i A6: ( numframes - 1 ) / fps of the shoot animations, measured on the dev v_ model; used only when the model cannot be read.
// The human's v_hk-usp.mdl of 2026-12-04 (build_hk-usp): shoot and shoot_empty are 29 frames at 30 fps (0.9333 s; the earlier model had 12)
#define HKUSP_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 29, 30.0f )	// shoot
#define HKUSP_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 29, 30.0f )	// shoot_empty (last round)

// P15p: the USP runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in its v_ model. The index enum of the old addon model is gone.
#define HKUSP_NAMED_ANIMS	true
#define HKUSP_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index
// P11h / P15p: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), tuned by eye on the right-handed model
#define HKUSP_SHELL_UP		-10.0f
#define HKUSP_SHELL_FORWARD	13.0f
#define HKUSP_SHELL_RIGHT	5.0f

// P14c: the speed penalty comes from the weight (WeightKg)
class CHKUSPWeaponContext : public CBasePlayerGun
{
public:
	CHKUSPWeaponContext() = delete;
	CHKUSPWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CHKUSPWeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index (as the Glock); the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return HKUSP_P_MODEL; }
	float WeightKg() const override { return HKUSP_WEIGHT_KG; }	// P14c	// P13m
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// no silencer, no secondary fire
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15p: used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireHKUSP;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CHKUSPWeaponContext> {
	static constexpr int32_t value = WEAPON_HKUSP;
};
