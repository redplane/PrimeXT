/*
galil.h - Tactical Force P15ay.2: the Galil weapon context (CS 1.6 Galil handling; Semi and Full-Auto)
Primary slot (key 1, position 18), 35 round magazine of 5.56 NATO (the FAMAS G2 / AUG A3 / AR-10 / SG 552 / M4A1 tf_ammo type, one shared reserve), a chambered round (a reload with a round left gives 35 + 1, from empty 35),
no secondary fire, Semi and Full-Auto (T, P15ay.4), born in Full-Auto like the CS Galil (an armoury Galil gives Full-Auto). Not suppressed: normal report, bright flash, tracer.
It is the weapon of the armoury's CS item 22 (Galil). Third person: the CS Galil rifle hold ("ak47", every TF rifle's).
It runs on the named 11-animation set (P15p) with the human's right-handed IWI Galil ACE 23 models (build_galil, 2026-12-16, P15br.1; the CZ Galil AR of P15ay.2 is in old_cz_build).
Values: [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_galil.cpp / weapons.h / weapontype.h (all verified against that commit on 2026-12-11); [human] marks Tactical Force decisions.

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

#define WEAPON_GALIL		42	// the next free id of the 6-bit m_iId range after the Desert Eagle's 41 (59-63 are test-build dev weapons)
#define GALIL_CODE		"galil"	// class weapon_galil = weapon_ + code (the CS class name): models/weapons/galil/{v,p}_galil.mdl; the skins folder is build_galil
#define GALIL_P_MODEL		TF_WEAPON_MODEL( GALIL_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, back, armoury)
#define GALIL_HOLD_EXT		"ak47"	// [RGD] wpn_galil.cpp Deploy: the CS Galil rifle hold (every TF rifle's); terror.mdl has the ref/crouch_{aim,shoot,reload}_ak47 sequences
#define GALIL_CLASSNAME		weapon_galil
#define GALIL_MAX_CLIP		35	// [RGD] weapontype.h GALIL_MAX_CLIP
#define GALIL_DEFAULT_GIVE	35	// [RGD] weapontype.h GALIL_DEFAULT_GIVE
#define GALIL_DEFAULT_CARRY	105	// the reserve a new Galil brings (3 magazines of 35; the 5.56 carry limit is 180, shared with the FAMAS G2, AUG A3, AR-10, SG 552 and M4A1)
#define GALIL_AMMO		"556nato"	// a tf_ammo name; the carry limit comes from the ammo table
#define GALIL_WEIGHT		25	// [RGD] weapontype.h GALIL_WEIGHT
#define GALIL_WEIGHT_KG		4.4f	// IMI Galil AR about 3.95 kg + a loaded 35-round magazine about 0.5 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define GALIL_CYCLE_TIME	0.0875f	// [RGD] wpn_galil.cpp PrimaryAttack (GalilFire( ..., 0.0875 ))
#define GALIL_RELOAD_TIME	2.45f	// [RGD] weapons.h GALIL_RELOAD_TIME (the NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define GALIL_DRY_DELAY		0.2f	// [RGD] wpn_galil.cpp GalilFire
#define GALIL_DAMAGE		30.0f	// [RGD] weapons.h GALIL_DAMAGE
#define GALIL_RANGE_MODIFIER	0.98f	// [RGD] weapons.h GALIL_RANGE_MODIFER
#define GALIL_DISTANCE		8192.0f	// [RGD] wpn_galil.cpp FireBullets3( ..., 8192, 2, ... ) (penetration is not modelled)
#define GALIL_CHAMBER		true	// CLAUDE.md chamber rule: 35 + 1 after a reload with a round left, 35 from empty (P11f)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define GALIL_MAX_ACCURACY	87.0f
#define GALIL_MIN_ACCURACY	70.0f
#define GALIL_ACCURACY_DROP	3.0f
#define GALIL_ACCURACY_RESTORE_TIME	0.15f
#define GALIL_EJECTS_SHELLS	true
#define GALIL_TRACER		true	// not suppressed
#define GALIL_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// [human 2026-12-11, P15ay.4] Semi and Full-Auto, born in Full-Auto (the CS Galil is automatic); supersedes the P15ay.2 Full-Auto-only row
static_assert( tf_trigger::IsValidDef( GALIL_TRIGGER_MODES ), "P15ay.4: the Galil mode table is valid" );
// sustained-fire accuracy: the defaults (CLAUDE.md: drop 1 % per round, min 70 %, stable 1.5 s); no override was named, so no SustainedFor row. No rate-of-fire range (0 / 0: the 0.0875 s cycle).
// used only when the model cannot be read (the named set reads every length from the v_ model); frame counts and fps of the human's ACE 23 v_galil.qc (P15br.1)
#define GALIL_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 35.0f )	// shoot, shoot_empty: 0.8571 s
#define GALIL_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 26, 32.0f )	// draw, draw_empty: 0.7813 s
#define GALIL_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 36, 30.0f )	// draw_initial (with the charging handle pull): 1.1667 s
#define GALIL_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 77, 42.0f )	// reload: 1.8095 s
#define GALIL_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 103, 42.0f )	// reload_empty: 2.4286 s
#define GALIL_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.4333 s

// the named 11-animation set (tf_weapon_anim.h), found by name in the v_ model: idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty. The model plays weapons/galil_boltpull.wav, galil_clipout.wav and galil_clipin.wav from baked flat paths (the model wins).
#define GALIL_NAMED_ANIMS	true
#define GALIL_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)
// P11h: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes). Start values (the AK-47's), tuned by eye on a first-person shot screenshot
#define GALIL_SHELL_UP		-8.0f
#define GALIL_SHELL_FORWARD	10.0f
#define GALIL_SHELL_RIGHT	6.0f

namespace galil
{
// [RGD] wpn_galil.cpp KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): moving first (speed2D > 0), then in the air, then ducking, else standing
constexpr tf_recoil::CsKickParams kKickMove = { 1.0f, 0.45f, 0.28f, 0.045f, 3.75f, 3.0f, 7 };
constexpr tf_recoil::CsKickParams kKickAir = { 1.2f, 0.5f, 0.23f, 0.15f, 5.5f, 3.5f, 6 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.6f, 0.3f, 0.2f, 0.0125f, 3.25f, 2.0f, 7 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.65f, 0.35f, 0.25f, 0.015f, 3.5f, 2.25f, 7 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CGalilWeaponContext : public CBasePlayerGun
{
public:
	CGalilWeaponContext() = delete;
	CGalilWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CGalilWeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return GALIL_P_MODEL; }
	void PrimaryAttack() override;
	void SecondaryAttack() override { MountedScopeSecondary(); }	// P15db.5: an ACOG zooms like the AUG A3's scope; a plain gun does nothing
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return GALIL_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireGalil;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CGalilWeaponContext> {
	static constexpr int32_t value = WEAPON_GALIL;
};
