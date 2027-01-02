/*
beretta_m9.h - Tactical Force P15ca.8: the Beretta M9 weapon context (class weapon_elite, the CS 1.6 Elites numbers for ONE gun, semi-automatic only)
Secondary slot (key 2, position 6), semi-automatic, 15 round magazine of 9 mm (the shared "9mm" tf_ammo type, carry 90) and a chambered round (a reload with a round left gives 15 + 1, from empty 15),
no secondary fire. Class weapon_elite is kept from Counter-Strike (maps, game_player_equip and armoury item 26 give it); it is ONE pistol (no dual, no left / right alternation).
Damage is the CS Elites damage x 1.1 (human 2026-12-18). Third person: "onehanded". Runs on the named 11-animation set (P15p) with the human's right-handed CS:S model (build_beretta-m9).
Values: [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_elite.cpp / weapons.h / weapontype.h; [human] marks Tactical Force decisions.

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

#define WEAPON_BERETTAM9		46	// the next free id of the 6-bit m_iId range after the Five-seveN's 45 (59-63 are test-build dev weapons)
#define BERETTAM9_CODE			"beretta-m9"	// models/weapons/beretta-m9/{v,p}_beretta-m9.mdl; the skins folder is build_beretta-m9; the class is weapon_elite (human, kept from CS)
#define BERETTAM9_P_MODEL		TF_WEAPON_MODEL( BERETTAM9_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, armoury)
#define BERETTAM9_HOLD_EXT		"onehanded"	// one gun ([RGD] wpn_elite.cpp:71 dualpistols is not used)
#define BERETTAM9_CLASSNAME		weapon_elite
#define BERETTAM9_MAX_CLIP		15	// [human] 2026-12-18 (the CS Elites 30 = two magazines of 15, [RGD] weapontype.h:196)
#define BERETTAM9_DEFAULT_GIVE		15	// [human]
#define BERETTAM9_DEFAULT_CARRY		90	// [human] the 9 mm carry limit 90 (2026-12-16 "make 90 for all"), as GLOCK18_DEFAULT_CARRY
#define BERETTAM9_AMMO			"9mm"	// a tf_ammo name shared with the Glock 18, MP5 and TMP; the carry limit comes from the ammo table
#define BERETTAM9_WEIGHT		5	// [RGD] weapontype.h:227 ELITE_WEIGHT
#define BERETTAM9_WEIGHT_KG		1.1f	// Beretta M9 about 0.95 kg + 15 rounds of 9 mm about 0.18 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define BERETTAM9_DAMAGE		40	// [human] 2026-12-18: CS ELITE_DAMAGE 36 ([RGD] weapons.h:1810) x 1.1 = 39.6, rounded
static_assert( BERETTAM9_DAMAGE == ( 36 * 11 + 5 ) / 10, "P15ca.8: the CS Elites damage x 1.1, rounded" );
#define BERETTAM9_RANGE_MODIFIER	0.75f	// [RGD] weapons.h:1811 ELITE_RANGE_MODIFER
#define BERETTAM9_DISTANCE		8192.0f	// [RGD] wpn_elite.cpp:179 (penetration is not modelled by any TF weapon)
#define BERETTAM9_CYCLE_TIME		0.15f	// one gun of the CS pair fires every 2 x ( 0.2 - 0.125 ) s ([RGD] wpn_elite.cpp:105); the Glock 18 / Five-seveN cycle (human Q1)
#define BERETTAM9_DRY_DELAY		0.2f	// [RGD] wpn_elite.cpp:136
#define BERETTAM9_RELOAD_TIME		4.5f	// [RGD] weapons.h:1809 ELITE_RELOAD_TIME (NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define BERETTAM9_PUNCH_X		-2.0f	// [RGD] wpn_elite.cpp:206 punchangle.x -= 2
// spread: [RGD] wpn_elite.cpp:76-91 air 1.3, moving 0.175, ducking 0.08, standing 0.1, each * ( 1 - accuracy ); accuracy 0.88 at rest
#define BERETTAM9_ACC_MIN		0.55f	// [RGD] :123 clamp
#define BERETTAM9_ACC_MAX		0.88f	// [RGD] Spawn / Deploy / Reload m_flAccuracy = 0.88
#define BERETTAM9_ACC_WINDOW		0.325f	// [RGD] :117 acc -= ( 0.325 - dt ) * 0.275
#define BERETTAM9_ACC_RATE		0.275f
#define BERETTAM9_CHAMBER		true	// [human] 15 + 1: 16 after a reload with a round left, 15 from empty
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define BERETTAM9_MAX_ACCURACY	99.0f
#define BERETTAM9_MIN_ACCURACY	85.0f
#define BERETTAM9_ACCURACY_DROP	1.0f
#define BERETTAM9_ACCURACY_RESTORE_TIME	0.10f
#define BERETTAM9_EJECTS_SHELLS		true
#define BERETTAM9_TRIGGER_MODES		tf_trigger::kSemiOnly	// [RGD] wpn_elite.cpp:108 ++m_iShotsFired > 1 -> return: one round per pull
static_assert( tf_trigger::IsValidDef( BERETTAM9_TRIGGER_MODES ), "P15ca.8: the Beretta M9 mode table is valid" );
// sustained-fire accuracy: the defaults (no override named, so no SustainedFor row)
// used only when the model cannot be read: frame counts and fps of the human's v_beretta-m9.qc
#define BERETTAM9_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 21, 30.0f )	// draw, draw_empty: 0.6667 s
#define BERETTAM9_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 33, 30.0f )	// draw_initial: 1.0667 s
#define BERETTAM9_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 19, 25.0f )	// shoot: 0.72 s
#define BERETTAM9_SHOOT_EMPTY_ANIM_TIME		tf_shoot_anim::FrameLength( 19, 30.0f )	// shoot_empty: 0.6 s
#define BERETTAM9_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 67, 30.0f )	// reload: 2.2 s
#define BERETTAM9_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 79, 30.0f )	// reload_empty: 2.6 s
#define BERETTAM9_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.4333 s
// the named 11-animation set (tf_weapon_anim.h), found by name in the right-handed v_ model; the model plays weapons/beretta-m9/beretta-m9_{slideback,slideforward,magout,magin,sliderelease}.wav (baked paths)
#define BERETTAM9_NAMED_ANIMS		true
#define BERETTAM9_LAST_SHOT_ANIM	-1	// the named set owns the last shot (shoot_empty); -1 = the registry names no index
// the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes); start values (the Glock 18's: the same CS:S rig), tuned by eye
#define BERETTAM9_SHELL_UP		-8.0f
#define BERETTAM9_SHELL_FORWARD		10.0f
#define BERETTAM9_SHELL_RIGHT		6.0f

class CBerettaM9WeaponContext : public CBasePlayerGun
{
public:
	CBerettaM9WeaponContext() = delete;
	CBerettaM9WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CBerettaM9WeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index (as the USP / Desert Eagle); the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return BERETTAM9_P_MODEL; }
	float WeightKg() const override { return BERETTAM9_WEIGHT_KG; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// no secondary fire
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireBerettaM9;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CBerettaM9WeaponContext> {
	static constexpr int32_t value = WEAPON_BERETTAM9;
};
