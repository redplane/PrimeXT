/*
ump45.h - Tactical Force P15bf.1: the UMP-45 weapon context (CS 1.6 UMP45 handling; Semi and Full-Auto)
Primary slot (key 1, position 20), 25 round magazine of .45 ACP (the HK USP / MAC-10 tf_ammo type, one shared reserve), a chambered round (a reload with a round left gives 25 + 1, from empty 25),
no secondary fire, Semi and Full-Auto (T), born in Full-Auto. Normal report, dim flash (as the MAC-10), tracer. It is the weapon of the armoury's CS item 23 (UMP45).
Third person: the "mp5" hold (the human, 2026-12-15: the UMP45 has no grip as in CS, so it is held like the MP5). It runs on the named 11-animation set (P15p) with the human's right-handed models (build_ump45).
Values: [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_ump45.cpp / weapons.h / weapontype.h (verified against commit 1f16a7f2 on 2026-12-15); [human] marks Tactical Force decisions.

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

#define WEAPON_UMP45		44	// the next free id of the 6-bit m_iId range after the ballistic shield's 43 (59-63 are test-build dev weapons)
#define UMP45_CODE		"ump-45"	// class weapon_ump45 = weapon_ + code without hyphens: models/weapons/ump-45/{v,p}_ump-45.mdl; the skins folder is build_ump45
#define UMP45_P_MODEL		TF_WEAPON_MODEL( UMP45_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, back, armoury)
#define UMP45_HOLD_EXT		"mp5"	// the human, 2026-12-15: no CS grip, held like the MP5 (was the CS "carbine", [RGD] wpn_ump45.cpp:68)
#define UMP45_CLASSNAME		weapon_ump45
#define UMP45_MAX_CLIP		25	// [RGD] weapontype.h:198
#define UMP45_DEFAULT_GIVE	25	// [RGD] weapontype.h:168
#define UMP45_DEFAULT_CARRY	75	// the reserve a new UMP-45 brings (3 magazines of 25; the .45 ACP carry limit is 100, shared with the HK USP and the MAC-10)
#define UMP45_AMMO		"45acp"	// a tf_ammo name; the carry limit comes from the ammo table
#define UMP45_WEIGHT		25	// [RGD] weapontype.h:229
#define UMP45_WEIGHT_KG		3.0f	// about 2.3 kg empty + a loaded 25-round magazine about 0.7 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define UMP45_CYCLE_TIME	0.1f	// [RGD] wpn_ump45.cpp:75,79 (Semi and Full-Auto)
#define UMP45_RELOAD_TIME	3.5f	// [RGD] weapons.h:1933 (the NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define UMP45_DRY_DELAY		0.2f	// [RGD] wpn_ump45.cpp:101
#define UMP45_DAMAGE		30.0f	// [RGD] weapons.h:1931
#define UMP45_RANGE_MODIFIER	0.82f	// [RGD] weapons.h:1932 UMP45_RANGE_MODIFER
#define UMP45_DISTANCE		8192.0f	// [RGD] wpn_ump45.cpp:126 FireBullets3 (penetration is not modelled)
#define UMP45_CHAMBER		true	// CLAUDE.md chamber rule: 25 + 1 after a reload with a round left, 25 from empty (P11f)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define UMP45_MAX_ACCURACY	92.0f
#define UMP45_MIN_ACCURACY	72.0f
#define UMP45_ACCURACY_DROP	3.0f
#define UMP45_ACCURACY_RESTORE_TIME	0.15f
#define UMP45_EJECTS_SHELLS	true
#define UMP45_TRACER		true
#define UMP45_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// [human] Semi and Full-Auto, born in Full-Auto (the CS UMP45 is automatic)
static_assert( tf_trigger::IsValidDef( UMP45_TRIGGER_MODES ), "P15bf.1: the UMP-45 mode table is valid" );
// sustained-fire accuracy: the defaults (CLAUDE.md: drop 1 % per round, min 70 %, stable 1.5 s); no override was named, so no SustainedFor row. No rate-of-fire range (0 / 0: the 0.1 s cycle).
// used only when the model cannot be read (the named set reads every length from the v_ model); frame counts and fps of the human's v_ump45.qc
#define UMP45_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 22, 30.0f )	// shoot, shoot_empty: 0.7 s
#define UMP45_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 32, 30.0f )	// draw, draw_empty: 1.0333 s
#define UMP45_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 46, 30.0f )	// draw_initial (charging handle): 1.5 s
#define UMP45_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 83, 32.0f )	// reload: 2.5625 s
#define UMP45_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 110, 32.0f )	// reload_empty: 3.4063 s
#define UMP45_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.4333 s

// the named 11-animation set (tf_weapon_anim.h), found by name in the v_ model. The model plays weapons/ump45_boltpull.wav, ump45_boltslap.wav, ump45_clipout.wav and ump45_clipin.wav from baked flat paths (the model wins).
#define UMP45_NAMED_ANIMS	true
#define UMP45_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)
// P11h: the shell leaves the ejection port at this offset from the eye (up, forward, right). Start values (the MP5's), tuned by eye on a first-person shot screenshot
#define UMP45_SHELL_UP		-8.0f
#define UMP45_SHELL_FORWARD	10.0f
#define UMP45_SHELL_RIGHT	6.0f

namespace ump45
{
// [RGD] wpn_ump45.cpp:150-165 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): in the air first, then moving (speed2D > 0), then ducking, else standing
constexpr tf_recoil::CsKickParams kKickAir = { 0.125f, 0.65f, 0.55f, 0.0475f, 5.5f, 4.0f, 10 };
constexpr tf_recoil::CsKickParams kKickMove = { 0.55f, 0.3f, 0.225f, 0.03f, 3.5f, 2.5f, 10 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.25f, 0.175f, 0.125f, 0.02f, 2.25f, 1.25f, 10 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.275f, 0.2f, 0.15f, 0.0225f, 2.5f, 1.5f, 10 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CUMP45WeaponContext : public CBasePlayerGun
{
public:
	CUMP45WeaponContext() = delete;
	CUMP45WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CUMP45WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return UMP45_P_MODEL; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// none; the mode is switched with T
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return UMP45_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireUMP45;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CUMP45WeaponContext> {
	static constexpr int32_t value = WEAPON_UMP45;
};
