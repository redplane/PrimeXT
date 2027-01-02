/*
p228.h - Tactical Force P15ca.13: the SIG P228 weapon context (class weapon_p228, the CS 1.6 P228 numbers, semi-automatic only)
Secondary slot (key 2, position 8), semi-automatic, 13 round magazine of .357 SIG (its own tf_ammo type "357sig", id 13, carry 52) and a chambered round (a reload with a round left gives 13 + 1,
from empty 13), no secondary fire (the CS shield toggle is out of scope). Class weapon_p228 is the CS name (maps, game_player_equip and armoury item 28 give it).
Third person: "onehanded". Runs on the named 11-animation set (P15p) with the human's right-handed CS:S model (build_p228).
Values: [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_p228.cpp / weapons.h / weapontype.h; [human] marks Tactical Force decisions.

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

#define WEAPON_P228			48	// the next free id of the 6-bit m_iId range after the Serbu's 47 (59-63 are test-build dev weapons)
#define P228_CODE			"p228"	// models/weapons/p228/{v,p}_p228.mdl; the skins folder is build_p228; the class is weapon_p228 (= weapon_ + code)
#define P228_CLASSNAME			weapon_p228
#define P228_P_MODEL			TF_WEAPON_MODEL( P228_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, armoury)
#define P228_HOLD_EXT			"onehanded"	// [RGD] wpn_p228.cpp:70
#define P228_MAX_CLIP			13	// [RGD] weapontype.h:190
#define P228_DEFAULT_GIVE		13	// [RGD] weapontype.h:157
#define P228_DEFAULT_CARRY		39	// 3 magazines of 13 (the DEAGLE / FIVESEVEN rule for a pistol with its own ammo); the .357 SIG carry limit is 52
#define P228_AMMO			"357sig"	// its own tf_ammo type, id 13
#define P228_WEIGHT			5	// [RGD] weapontype.h:218
#define P228_WEIGHT_KG			1.0f	// SIG P228 about 0.83 kg + 13 rounds of .357 SIG about 0.16 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define P228_DAMAGE			32	// [RGD] weapons.h:1499
#define P228_RANGE_MODIFIER		0.8f	// [RGD] weapons.h:1500
#define P228_DISTANCE			4096.0f	// [RGD] wpn_p228.cpp:160 (penetration is not modelled by any TF weapon)
#define P228_CYCLE_TIME			0.15f	// [RGD] wpn_p228.cpp:77-89 0.2, :103 -= 0.05 (the Glock 18 / Five-seveN / Beretta cycle)
#define P228_DRY_DELAY			0.2f	// [RGD] wpn_p228.cpp:131
#define P228_RELOAD_TIME		2.7f	// [RGD] weapons.h:1501 (NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define P228_PUNCH_X			-2.0f	// [RGD] wpn_p228.cpp:182 punchangle.x -= 2
// spread: [RGD] wpn_p228.cpp:75-90 air 1.5, moving 0.255, ducking 0.075, standing 0.15, each * ( 1 - accuracy ); accuracy 0.9 at rest
#define P228_ACC_MIN			0.6f	// [RGD] :118 clamp
#define P228_ACC_MAX			0.9f	// [RGD] Spawn / Deploy / Reload m_flAccuracy = 0.9
#define P228_ACC_WINDOW			0.325f	// [RGD] :112 acc -= ( 0.325 - dt ) * 0.3
#define P228_ACC_RATE			0.3f
#define P228_CHAMBER			true	// [human] 13 + 1: 14 after a reload with a round left, 13 from empty
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define P228_MAX_ACCURACY	99.0f
#define P228_MIN_ACCURACY	84.0f
#define P228_ACCURACY_DROP	1.5f
#define P228_ACCURACY_RESTORE_TIME	0.10f
#define P228_EJECTS_SHELLS		true
#define P228_TRIGGER_MODES		tf_trigger::kSemiOnly	// [RGD] wpn_p228.cpp:105 ++m_iShotsFired > 1 -> return: one round per pull
static_assert( tf_trigger::IsValidDef( P228_TRIGGER_MODES ), "P15ca.13: the P228 mode table is valid" );
// sustained-fire accuracy: the defaults (no override named, so no SustainedFor row)
// used only when the model cannot be read: frame counts and fps of the human's v_p228.qc
#define P228_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 30.0f )	// draw, draw_empty: 1.0 s
#define P228_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 44, 30.0f )	// draw_initial: 1.4333 s
#define P228_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 10, 18.0f )	// shoot: 0.5 s
#define P228_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 10, 23.0f )	// shoot_empty: 0.3913 s
#define P228_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 73, 28.0f )	// reload: 2.5714 s
#define P228_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 96, 28.0f )	// reload_empty: 3.3929 s
#define P228_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.4333 s
// the named 11-animation set (tf_weapon_anim.h), found by name in the right-handed v_ model; the model plays weapons/p228/p228_{slideback,slideforward,clipout,clipin,sliderelease}.wav (baked paths)
#define P228_NAMED_ANIMS		true
#define P228_LAST_SHOT_ANIM		-1	// the named set owns the last shot (shoot_empty); -1 = the registry names no index
// the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes); start values (the Beretta's: the same CS:S rig), tuned by eye
#define P228_SHELL_UP			-8.0f
#define P228_SHELL_FORWARD		10.0f
#define P228_SHELL_RIGHT		6.0f

class CP228WeaponContext : public CBasePlayerGun
{
public:
	CP228WeaponContext() = delete;
	CP228WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CP228WeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index (as the USP / Desert Eagle); the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return P228_P_MODEL; }
	float WeightKg() const override { return P228_WEIGHT_KG; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// no secondary fire
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireP228;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CP228WeaponContext> {
	static constexpr int32_t value = WEAPON_P228;
};
