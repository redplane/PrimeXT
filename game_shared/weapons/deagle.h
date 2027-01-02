/*
deagle.h - Tactical Force P15ay.1: the Desert Eagle weapon context (CS 1.6 Desert Eagle handling, semi-automatic only)
Secondary slot (key 2, position 3), semi-automatic, 7 round magazine of .50 AE (a tf_ammo type, id 28), a chambered round (a reload with a round left gives 7 + 1, from empty 7),
no secondary fire. It is the weapon of the armoury's CS item 29 (Desert Eagle). Third person: the CS one-handed hold ("onehanded").
It runs on the named 11-animation set (P15p) with the human's right-handed models (build_deagle).
Values: [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_deagle.cpp / weapons.h / weapontype.h (all verified against that commit on 2026-12-10); [human] marks Tactical Force decisions.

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

#define WEAPON_DEAGLE		41	// the next free id of the 6-bit m_iId range after the TMP's 40 (59-63 are test-build dev weapons)
#define DEAGLE_CODE		"deagle"	// class weapon_deagle = weapon_ + code (the CS class name): models/weapons/deagle/{v,p}_deagle.mdl; the skins folder is build_deagle
#define DEAGLE_P_MODEL		TF_WEAPON_MODEL( DEAGLE_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, armoury)
#define DEAGLE_HOLD_EXT		"onehanded"	// [RGD] wpn_deagle.cpp Deploy
#define DEAGLE_CLASSNAME	weapon_deagle
#define DEAGLE_MAX_CLIP		7	// [RGD] weapontype.h DEAGLE_MAX_CLIP
#define DEAGLE_DEFAULT_GIVE	7	// [RGD] weapontype.h DEAGLE_DEFAULT_GIVE
#define DEAGLE_DEFAULT_CARRY	21	// [human] the reserve a new Desert Eagle brings (3 magazines of 7; the .50 AE carry limit is 35)
#define DEAGLE_AMMO		"50ae"	// a tf_ammo name; the carry limit comes from the ammo table
#define DEAGLE_WEIGHT		7	// [RGD] weapontype.h DEAGLE_WEIGHT
#define DEAGLE_WEIGHT_KG	2.2f	// Desert Eagle Mark XIX .50 AE about 2.0 kg + a loaded 7-round magazine about 0.2 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define DEAGLE_CYCLE_TIME	0.225f	// [RGD] wpn_deagle.cpp PrimaryAttack 0.3, DEAGLEFire flCycleTime -= 0.075
#define DEAGLE_RELOAD_TIME	2.2f	// [RGD] weapons.h DEAGLE_RELOAD_TIME (the NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define DEAGLE_DRY_DELAY	0.2f	// [RGD] wpn_deagle.cpp DEAGLEFire GetNextAttackDelay( 0.2 )
#define DEAGLE_DAMAGE		54	// [RGD] weapons.h DEAGLE_DAMAGE
#define DEAGLE_RANGE_MODIFIER	0.81f	// [RGD] weapons.h DEAGLE_RANGE_MODIFER
#define DEAGLE_DISTANCE		4096.0f	// [RGD] wpn_deagle.cpp DEAGLEFire FireBullets3( ..., 4096, 2, ... ) (penetration is not modelled by any TF weapon)
#define DEAGLE_PUNCH_X		-2.0f	// [RGD] wpn_deagle.cpp DEAGLEFire punchangle.x -= 2 (KickBack( 2.0 ) under REGAMEDLL_ADD, the same pitch)
// spread: [RGD] wpn_deagle.cpp PrimaryAttack air 1.5, moving 0.25, ducking 0.115, standing 0.13, each * ( 1 - accuracy ); accuracy 0.9 at rest
#define DEAGLE_ACC_MIN		0.55f	// [RGD] DEAGLEFire clamp
#define DEAGLE_ACC_MAX		0.9f	// [RGD] Spawn / Deploy / Reload m_flAccuracy = 0.9
#define DEAGLE_ACC_WINDOW	0.4f	// [RGD] acc -= ( 0.4 - dt ) * 0.35
#define DEAGLE_ACC_RATE		0.35f
#define DEAGLE_CHAMBER		true	// CLAUDE.md chamber rule: 7 + 1 after a reload with a round left, 7 from empty
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define DEAGLE_MAX_ACCURACY	99.0f
#define DEAGLE_MIN_ACCURACY	80.0f
#define DEAGLE_ACCURACY_DROP	1.5f
#define DEAGLE_ACCURACY_RESTORE_TIME	0.12f
#define DEAGLE_EJECTS_SHELLS	true
#define DEAGLE_TRIGGER_MODES	tf_trigger::kSemiOnly	// [RGD] ++m_iShotsFired > 1 -> return: one round per pull
static_assert( tf_trigger::IsValidDef( DEAGLE_TRIGGER_MODES ), "P15ay.1: the Desert Eagle mode table is valid" );
// sustained-fire accuracy: the defaults (no override named, so no SustainedFor row)
// used only when the model cannot be read: frame counts and fps of the human's v_deagle.qc
#define DEAGLE_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 33, 30.0f )	// shoot, shoot_empty: 1.0667 s
#define DEAGLE_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 33, 30.0f )	// draw, draw_empty: 1.0667 s
#define DEAGLE_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 42, 30.0f )	// draw_initial (slide forward): 1.3667 s
#define DEAGLE_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 82, 42.0f )	// reload: 1.9286 s
#define DEAGLE_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 95, 42.0f )	// reload_empty: 2.2381 s
#define DEAGLE_HOLSTER_ANIM_TIME	tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.4333 s
// the named 11-animation set (tf_weapon_anim.h), found by name in the right-handed v_ model; the model plays weapons/deagle_draw, deagle_slideforward, deagle_clipout, deagle_clipthrow, deagle_clipin (baked flat paths)
#define DEAGLE_NAMED_ANIMS	true
#define DEAGLE_LAST_SHOT_ANIM	-1	// the named set owns the last shot (shoot_empty); -1 = the registry names no index
// the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes); start values (the Glock 18's), tuned by eye
#define DEAGLE_SHELL_UP		-10.0f
#define DEAGLE_SHELL_FORWARD	13.0f
#define DEAGLE_SHELL_RIGHT	5.0f

class CDeagleWeaponContext : public CBasePlayerGun
{
public:
	CDeagleWeaponContext() = delete;
	CDeagleWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CDeagleWeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index (as the USP / Glock 18); the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return DEAGLE_P_MODEL; }
	float WeightKg() const override { return DEAGLE_WEIGHT_KG; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// no shield, no secondary fire
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireDeagle;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CDeagleWeaponContext> {
	static constexpr int32_t value = WEAPON_DEAGLE;
};
