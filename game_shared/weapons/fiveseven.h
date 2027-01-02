/*
fiveseven.h - Tactical Force P15bl.1: the FN Five-seveN weapon context (CS 1.6 Five-SeveN handling, semi-automatic only)
Secondary slot (key 2, position 4), semi-automatic, 20 round magazine of 5.7x28 mm (the P90's "57mm" tf_ammo type, id 22), a chambered round (a reload with a round left gives 20 + 1, from empty 20),
no secondary fire. It is the weapon of the armoury's CS item 27 (Five-SeveN). Third person: the CS one-handed hold ("onehanded").
It runs on the named 11-animation set (P15p) with the human's right-handed models (build_five-seven).
Values: [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_fiveseven.cpp / weapons.h / weapontype.h (verified against that commit on 2026-12-16); [human] marks Tactical Force decisions.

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

#define WEAPON_FIVESEVEN		45	// the next free id of the 6-bit m_iId range after the UMP-45's 44 (59-63 are test-build dev weapons)
#define FIVESEVEN_CODE			"five-seven"	// class weapon_fiveseven = weapon_ + code without hyphens (the CS class name): models/weapons/five-seven/{v,p}_five-seven.mdl; the skins folder is build_five-seven
#define FIVESEVEN_P_MODEL		TF_WEAPON_MODEL( FIVESEVEN_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, armoury)
#define FIVESEVEN_HOLD_EXT		"onehanded"	// [RGD] wpn_fiveseven.cpp:70
#define FIVESEVEN_CLASSNAME		weapon_fiveseven
#define FIVESEVEN_MAX_CLIP		20	// [RGD] weapontype.h:197 FIVESEVEN_MAX_CLIP
#define FIVESEVEN_DEFAULT_GIVE		20	// [RGD] weapontype.h:167 FIVESEVEN_DEFAULT_GIVE
#define FIVESEVEN_DEFAULT_CARRY		60	// [human] the reserve a new Five-seveN brings (3 magazines of 20; the 5.7 mm carry limit is 100, shared with the P90)
#define FIVESEVEN_AMMO			"57mm"	// a tf_ammo name; the carry limit comes from the ammo table
#define FIVESEVEN_WEIGHT		5	// [RGD] weapontype.h:228 FIVESEVEN_WEIGHT
#define FIVESEVEN_WEIGHT_KG		0.75f	// FN Five-seveN about 0.61 kg + a loaded 20-round magazine about 0.14 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define FIVESEVEN_CYCLE_TIME		0.15f	// [RGD] wpn_fiveseven.cpp PrimaryAttack 0.2, FiveSevenFire flCycleTime -= 0.05
#define FIVESEVEN_RELOAD_TIME		2.7f	// [RGD] weapons.h:1869 FIVESEVEN_RELOAD_TIME (the NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define FIVESEVEN_DRY_DELAY		0.2f	// [RGD] wpn_fiveseven.cpp:126-132 GetNextAttackDelay( 0.2 )
#define FIVESEVEN_DAMAGE		20	// [RGD] weapons.h:1867 FIVESEVEN_DAMAGE
#define FIVESEVEN_RANGE_MODIFIER	0.885f	// [RGD] weapons.h:1868 FIVESEVEN_RANGE_MODIFER
#define FIVESEVEN_DISTANCE		4096.0f	// [RGD] wpn_fiveseven.cpp:160 FireBullets3( ..., 4096, 1, ... ) (penetration is not modelled by any TF weapon)
#define FIVESEVEN_PUNCH_X		-2.0f	// [RGD] wpn_fiveseven.cpp:179-183 punchangle.x -= 2 (KickBack( 2.0 ) under REGAMEDLL_ADD, the same pitch)
// spread: [RGD] wpn_fiveseven.cpp:75-90 air 1.5, moving 0.255, ducking 0.075, standing 0.15, each * ( 1 - accuracy ); accuracy 0.92 at rest
#define FIVESEVEN_ACC_MIN		0.725f	// [RGD] :110-122 clamp
#define FIVESEVEN_ACC_MAX		0.92f	// [RGD] Spawn / Deploy / Reload m_flAccuracy = 0.92
#define FIVESEVEN_ACC_WINDOW		0.275f	// [RGD] acc -= ( 0.275 - dt ) * 0.25
#define FIVESEVEN_ACC_RATE		0.25f
#define FIVESEVEN_CHAMBER		true	// CLAUDE.md chamber rule: 20 + 1 after a reload with a round left, 20 from empty
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define FIVESEVEN_MAX_ACCURACY	99.0f
#define FIVESEVEN_MIN_ACCURACY	86.0f
#define FIVESEVEN_ACCURACY_DROP	1.0f
#define FIVESEVEN_ACCURACY_RESTORE_TIME	0.10f
#define FIVESEVEN_EJECTS_SHELLS		true
#define FIVESEVEN_TRIGGER_MODES		tf_trigger::kSemiOnly	// [RGD] :105-108 ++m_iShotsFired > 1 -> return: one round per pull
static_assert( tf_trigger::IsValidDef( FIVESEVEN_TRIGGER_MODES ), "P15bl.1: the Five-seveN mode table is valid" );
// sustained-fire accuracy: the defaults (no override named, so no SustainedFor row)
// used only when the model cannot be read: frame counts and fps of the human's v_five-seven.qc
#define FIVESEVEN_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 21, 31.3043f )	// shoot, shoot_empty: 0.6389 s
#define FIVESEVEN_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 26, 25.0f )	// draw, draw_empty: 1.0 s
#define FIVESEVEN_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 41, 30.0f )	// draw_initial (slide release): 1.3333 s
#define FIVESEVEN_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 72, 30.0f )	// reload: 2.3667 s
#define FIVESEVEN_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 97, 30.0f )	// reload_empty: 3.2 s
#define FIVESEVEN_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.4333 s
// the named 11-animation set (tf_weapon_anim.h), found by name in the right-handed v_ model; the model plays weapons/fiveseven/fiveseven_{magout,magin,maghit,sliderelease}.wav (baked paths)
#define FIVESEVEN_NAMED_ANIMS		true
#define FIVESEVEN_LAST_SHOT_ANIM	-1	// the named set owns the last shot (shoot_empty); -1 = the registry names no index
// the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes); start values (the Desert Eagle's), tuned by eye
#define FIVESEVEN_SHELL_UP		-10.0f
#define FIVESEVEN_SHELL_FORWARD		13.0f
#define FIVESEVEN_SHELL_RIGHT		5.0f

class CFiveSevenWeaponContext : public CBasePlayerGun
{
public:
	CFiveSevenWeaponContext() = delete;
	CFiveSevenWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CFiveSevenWeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index (as the USP / Desert Eagle); the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return FIVESEVEN_P_MODEL; }
	float WeightKg() const override { return FIVESEVEN_WEIGHT_KG; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// no shield, no secondary fire
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireFiveSeven;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CFiveSevenWeaponContext> {
	static constexpr int32_t value = WEAPON_FIVESEVEN;
};
