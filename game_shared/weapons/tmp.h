/*
tmp.h - Tactical Force P15aw: the TMP weapon context (CS 1.6 TMP handling; Semi and Full-Auto)
Secondary slot (key 2, position 5; a machine pistol, P15bn.1: was a Primary SMG), 30 round magazine of 9 mm (the Glock 18 / MP5 tf_ammo type, one shared reserve), a chambered round (a reload with a round left gives 30 + 1, from empty 30),
no secondary fire, Semi and Full-Auto (T), born in Full-Auto. NOT suppressed (human's model has its suppressor removed into a separate model and fires the loud CS mp5-1 sound): normal report, bright flash, tracer.
It is the weapon of the armoury's CS item 1 (TMP). Third person: the CS one-handed TMP / MAC-10 hold ("onehanded").
It runs on the named 11-animation set (P15p) with the human's right-handed models (build_tmp).
Values: [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_tmp.cpp / weapons.h / weapontype.h (all verified against that commit on 2026-12-10); [human] marks Tactical Force decisions.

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
#include "weapons/tf_recoil.h"
#include <memory>

#define WEAPON_TMP		40	// the next free id of the 6-bit m_iId range after the MP5's 39 (59-63 are test-build dev weapons)
#define TMP_CODE		"tmp"	// class weapon_tmp = weapon_ + code (the CS class name): models/weapons/tmp/{v,p}_tmp.mdl; the skins folder is build_tmp
#define TMP_P_MODEL		TF_WEAPON_MODEL( TMP_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, back, armoury)
#define TMP_HOLD_EXT		"onehanded"	// [RGD] wpn_tmp.cpp Deploy: the CS TMP / MAC-10 one-handed hold; terror.mdl has the six *_onehanded sequences
#define TMP_CLASSNAME		weapon_tmp
#define TMP_MAX_CLIP		30	// [RGD] weapontype.h TMP_MAX_CLIP
#define TMP_DEFAULT_GIVE	30	// [RGD] weapontype.h TMP_DEFAULT_GIVE
#define TMP_DEFAULT_CARRY	90	// the reserve a new TMP brings (3 magazines of 30; the 9 mm carry limit is 90, shared with the Glock 18 and the MP5)
#define TMP_AMMO		"9mm"	// a tf_ammo name; the carry limit comes from the ammo table
#define TMP_WEIGHT		7	// [architect] P15bn.1: below every primary (20-30) so the primary stays the spawn / next-best weapon, above the knife 4 and the grenades 2 (the Desert Eagle's 7); the CS value 25 is a primary's weight
#define TMP_WEIGHT_KG		1.8f	// Steyr TMP about 1.3 kg + a loaded 30-round magazine about 0.45 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define TMP_CYCLE_TIME		0.07f	// [RGD] wpn_tmp.cpp PrimaryAttack (Semi and Full-Auto)
#define TMP_RELOAD_TIME		2.12f	// [RGD] weapons.h TMP_RELOAD_TIME (the NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define TMP_DRY_DELAY		0.2f	// [RGD] wpn_tmp.cpp TMPFire
#define TMP_DAMAGE		20.0f	// [RGD] weapons.h TMP_DAMAGE
#define TMP_RANGE_MODIFIER	0.85f	// [RGD] weapons.h TMP_RANGE_MODIFER
#define TMP_DISTANCE		8192.0f	// [RGD] wpn_tmp.cpp FireBullets3 (penetration is not modelled)
#define TMP_CHAMBER		true	// [human] 2026-12-10 "it has a built-in chamber": 30 + 1 after a reload with a round left, 30 from empty (P11f)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define TMP_MAX_ACCURACY	92.0f
#define TMP_MIN_ACCURACY	71.0f
#define TMP_ACCURACY_DROP	3.0f
#define TMP_ACCURACY_RESTORE_TIME	0.15f
#define TMP_EJECTS_SHELLS	true
#define TMP_TRACER		true	// not suppressed
#define TMP_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// [human] Semi and Full-Auto, born in Full-Auto (the CS TMP is automatic)
static_assert( tf_trigger::IsValidDef( TMP_TRIGGER_MODES ), "P15aw: the TMP mode table is valid" );
// sustained-fire accuracy: the defaults (CLAUDE.md: drop 1 % per round, min 70 %, stable 1.5 s); no override was named, so no SustainedFor row. No rate-of-fire range (0 / 0: the 0.07 s cycle).
// used only when the model cannot be read (the named set reads every length from the v_ model); frame counts and fps of the human's v_tmp.qc
#define TMP_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 21, 30.0f )	// shoot, shoot_empty: 0.667 s
#define TMP_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 30.0f )	// draw, draw_empty: 1.0 s
#define TMP_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 68, 30.0f )	// draw_initial (with the charging handle pull): 2.233 s
#define TMP_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 73, 35.0f )	// reload: 2.057 s
#define TMP_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 84, 35.0f )	// reload_empty: 2.371 s
#define TMP_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 15, 30.0f )	// holster, holster_empty: 0.467 s

// the named 11-animation set (tf_weapon_anim.h), found by name in the v_ model: idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty. The model plays weapons/tmp_clipout.wav, tmp_clipin.wav and tmp_slideback.wav from baked flat paths (the model wins).
#define TMP_NAMED_ANIMS		true
#define TMP_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)
// P11h: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes). Start values (the MAC-10's), tuned by eye on a first-person shot screenshot
#define TMP_SHELL_UP		-8.0f
#define TMP_SHELL_FORWARD	4.0f
#define TMP_SHELL_RIGHT		6.0f

namespace tmp
{
// [RGD] wpn_tmp.cpp KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): in the air first, then moving (speed2D > 0), then ducking, else standing
constexpr tf_recoil::CsKickParams kKickAir = { 1.1f, 0.5f, 0.35f, 0.045f, 4.5f, 3.5f, 6 };
constexpr tf_recoil::CsKickParams kKickMove = { 0.8f, 0.4f, 0.2f, 0.03f, 3.0f, 2.5f, 7 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.7f, 0.35f, 0.125f, 0.025f, 2.5f, 2.0f, 10 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.725f, 0.375f, 0.15f, 0.025f, 2.75f, 2.25f, 9 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CTMPWeaponContext : public CBasePlayerGun
{
public:
	CTMPWeaponContext() = delete;
	CTMPWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CTMPWeaponContext() = default;

	int iItemSlot() override { return 2; }	// server item-list index = HUD slot + 1 (Secondary, P15bn.1)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return TMP_P_MODEL; }
	void PrimaryAttack() override;
	void SecondaryAttack() override { MountedScopeSecondary(); }	// P15db.5: an ACOG zooms like the AUG A3's scope; a plain gun does nothing
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return TMP_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireTMP;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CTMPWeaponContext> {
	static constexpr int32_t value = WEAPON_TMP;
};
