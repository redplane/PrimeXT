/*
colt_python.h - Tactical Force P11i: the Colt Python weapon context (CS 1.6 Desert Eagle handling, six-round revolver)
Recoil, spread and fire interval are Half-Life weapon_357 values (human requirement 2026-11-28); the rest follows the CS Desert Eagle.
P15av: the human's right-handed v_ / p_ models (build_colt-python) on the named 11-animation set; handling unchanged.
Secondary slot (key 2), semi-automatic, 6 round cylinder of .357 Magnum (a tf_ammo type), no secondary fire,
no chambered round (P11f flag false) and no shell ejection (P11h flag false).
Values: [RGD] ReGameDLL_CS 1f16a7f2 wpn_deagle.cpp / weapontype.h (cited per value in colt_python.cpp).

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

#define WEAPON_COLTPYTHON		26	// CS 1.6 WEAPON_DEAGLE id
#define COLTPYTHON_CODE			"colt-python"
#define COLTPYTHON_WEIGHT_KG	1.2f	// P14c: loaded weight, Colt Python 6 in, about 1.2 kg loaded (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define COLTPYTHON_P_MODEL	TF_WEAPON_MODEL( COLTPYTHON_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define COLTPYTHON_HOLD_EXT	"onehanded"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define COLTPYTHON_CLASSNAME		weapon_coltpython
#define COLTPYTHON_MAX_CLIP		6	// six-round cylinder (CS Deagle: 7), OQ-I2
#define COLTPYTHON_DEFAULT_GIVE		6
#define COLTPYTHON_DEFAULT_CARRY	30	// P12m (human 2026-11-29): reserve a new Colt Python brings
#define COLTPYTHON_AMMO			"357mag"	// a tf_ammo name; the carry limit comes from the ammo table
#define COLTPYTHON_WEIGHT		7	// [RGD] weapontype.h DEAGLE_WEIGHT
#define COLTPYTHON_CYCLE_TIME		0.75f	// Half-Life weapon_357: python.cpp PrimaryAttack m_flNextPrimaryAttack + 0.75 (human requirement, 2026-11-28; CS Deagle 0.225)
#define COLTPYTHON_CONE			0.00873f	// Half-Life weapon_357: VECTOR_CONE_1DEGREES (item_info.h). P11m: the REST cone, i.e. the first shot after full recovery
// P11m (human, 2026-11-29): a real per-shot accuracy penalty on the P10a Pistol model. A shot at the fastest rate (0.75 s) is 2x the rest
// cone, the next 3x (the cap); full recovery takes 1.0 s after one shot and at most 1.5 s after rapid fire. No movement/jump term.
#define COLTPYTHON_ACC_MAX		0.875f	// P11m: rest accuracy; 1 - 0.875 = 1/8 keeps the rest cone exact in float
#define COLTPYTHON_ACC_MIN		0.625f	// P11m: floor, which caps the spread at 3 x COLTPYTHON_CONE
#define COLTPYTHON_RECOVERY_RATE	0.5f	// P11m: accuracy recovered per second
#define COLTPYTHON_RECOVERY_TIME	1.0f	// P11m: Pistol window; one shot costs window * rate = 0.5, recovered in 1.0 s
#define COLTPYTHON_PUNCH_X		-10.0f	// Half-Life weapon_357: m_pPlayer->pev->punchangle.x -= 10 (EV_FirePython V_PunchAxis( 0, -10.0 ) is the client half)
#define COLTPYTHON_RELOAD_TIME		2.7f	// the NPC / third-person reload; the named set reads reload / reload_empty from the model (P15av)
#define COLTPYTHON_CHAMBER		false	// revolver: no round in a chamber (P11f); one of the three exceptions to the chamber rule (M3, XM1014, Colt Python; 2026-12-04)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define COLTPYTHON_MAX_ACCURACY	100.0f
#define COLTPYTHON_MIN_ACCURACY	80.0f
#define COLTPYTHON_ACCURACY_DROP	1.5f
#define COLTPYTHON_ACCURACY_RESTORE_TIME	0.12f
#define COLTPYTHON_EJECTS_SHELLS	false	// revolver: no shell ejection (P11h)
#define COLTPYTHON_TRIGGER_MODES	tf_trigger::kSemiOnly	// P12i A4: supported Semi, default Semi
static_assert( tf_trigger::IsValidDef( COLTPYTHON_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
// P15av: used only when the model cannot be read (the named set reads every length from the v_ model); the human's model (build_colt-python)
#define COLTPYTHON_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 27, 35.0f )	// shoot (0.7429 s)
#define COLTPYTHON_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 27, 35.0f )	// shoot_empty (was 27 at 40 fps on the Deagle model)
#define COLTPYTHON_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 18, 30.0f )	// draw, draw_empty: 0.5667 s
#define COLTPYTHON_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 49, 30.0f )	// draw_initial: 1.6 s
#define COLTPYTHON_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 98, 34.0f )	// reload, reload_empty: 2.8529 s
#define COLTPYTHON_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.4333 s
// P15av: the Colt Python runs on the named 11-animation set (tf_weapon_anim.h), found by name in the human's right-handed v_ model (build_colt-python).
// The index enum of the old CS Deagle model is gone. The model plays weapons/bull_draw.wav and weapons/bull_reload.wav from baked paths.
#define COLTPYTHON_NAMED_ANIMS	true
#define COLTPYTHON_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); no weapon keeps a held last-shot pose any more

namespace coltpython
{
constexpr int kFireSoundCount = 2;

// 0 -> the main fire sound, 1 -> the second fire sound, any other value -> the main sound
inline const char *FireSoundForRoll( int roll )
{
	return ( roll == 1 ) ? TF_WEAPON_SOUND( COLTPYTHON_CODE, "fire2" ) : TF_WEAPON_FIRE_SOUND( COLTPYTHON_CODE );
}
}

// P14c: the speed penalty comes from the weight (WeightKg)
class CColtPythonWeaponContext : public CBasePlayerGun
{
public:
	CColtPythonWeaponContext() = delete;
	CColtPythonWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CColtPythonWeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index, as the USP; the HUD slot is ItemInfo::iSlot = 1 (key 2)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return COLTPYTHON_P_MODEL; }
	float WeightKg() const override { return COLTPYTHON_WEIGHT_KG; }	// P14c	// P13m
	void PrimaryAttack() override;
	void SecondaryAttack() override {}
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15av: used when the model cannot be read
	const char *EmptySound() const override;

	uint16_t m_usFireColtPython;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CColtPythonWeaponContext> {
	static constexpr int32_t value = WEAPON_COLTPYTHON;
};
