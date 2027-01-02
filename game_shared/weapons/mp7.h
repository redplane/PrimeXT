/*
mp7.h - Tactical Force P13b: the HK MP7 weapon context (CS 1.6 MP5 Navy handling; Semi and Full-Auto)
Primary slot (key 1), 30 round magazine of 4.6x30 mm (a tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1), no secondary fire
(modes: switch_fire_mode). Suppressed: no tracer and no muzzle light (design D12). It is also the weapon of the armoury's CS item 0 (MP5 Navy).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_mp5navy.cpp / weapons.h / weapontype.h / weapons.cpp
(cited per value); [human] marks Tactical Force decisions (architecture-design.md of P13b).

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

#define WEAPON_MP7		22	// lowest free id >= 16 (16-21, 26 and 30 are taken; m_iId is 5 bits in delta.lst)
// P15au.2: the MP7 is no longer the weapon of the armoury's CS item 0 (that is the MP5): it is armoury item 100 (tf_armoury::kTfItemBase), a Tactical Force item.
#define MP7_CODE		"mp-7"	// [human] 2026-12-10 (P15au.2): the asset code with a hyphen (class weapon_mp7 = weapon_ + code without hyphens): models/weapons/mp-7/{v,p}_mp-7.mdl; the events keep "mp7"
#define MP7_P_MODEL	TF_WEAPON_MODEL( MP7_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define MP7_HOLD_EXT	"mp5"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define MP7_CLASSNAME		weapon_mp7
#define MP7_MAX_CLIP		30	// [RGD] weapontype.h:204
#define MP7_DEFAULT_GIVE	30	// [RGD] weapontype.h:174
#define MP7_DEFAULT_CARRY	90	// [human] OQ-M3: the reserve a new MP7 brings (3 magazines of 30; MaxCarry 120 = 4)
#define MP7_AMMO		"46x30"	// a tf_ammo name; the carry limit comes from the ammo table
#define MP7_WEIGHT		25	// [RGD] weapontype.h MP5NAVY_WEIGHT
#define MP7_CYCLE_TIME		0.075f	// [RGD] wpn_mp5navy.cpp:72,76 (Full-Auto; [human] OQ-M4 the same for Semi)
#define MP7_RELOAD_TIME		2.63f	// [RGD] weapons.h:598; P15ah: the NPC and third-person reload only, the named set reads reload / reload_empty from the model
#define MP7_DRY_DELAY		0.2f	// CS dry-fire delay, as the FAMAS and the AR-10 ([RGD] wpn_famas.cpp:137)
#define MP7_DAMAGE		26.0f	// [RGD] weapons.h:596 MP5N_DAMAGE (the bullet table row is BULLET_PLAYER_46X30_MP7)
#define MP7_RANGE_MODIFIER	0.84f	// [RGD] weapons.h:597 MP5N_RANGE_MODIFER
#define MP7_DISTANCE		8192.0f	// [RGD] wpn_mp5navy.cpp:123
#define MP7_WEIGHT_KG	2.1f	// P14c: loaded weight, HK MP7A1 1.9 kg + 40 rounds (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define MP7_CHAMBER		true	// [human] OQ-M5: a reload with a round loaded gives 30 + 1, from empty 30 (P11f flag)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define MP7_MAX_ACCURACY	93.0f
#define MP7_MIN_ACCURACY	76.0f
#define MP7_ACCURACY_DROP	3.0f
#define MP7_ACCURACY_RESTORE_TIME	0.15f
#define MP7_EJECTS_SHELLS	true
#define MP7_TRACER		false	// [human] OQ-M6: suppressed, no tracer and no muzzle light (the model parks its attachment 0 200 units away)
#define MP7_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// [human] OQ-M4: born in Full-Auto
static_assert( tf_trigger::IsValidDef( MP7_TRIGGER_MODES ), "P13b: the MP7 mode table is valid" );
// P15ah: used only when the model cannot be read (the named set reads every length from the human's v_ model)
#define MP7_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 21, 30.0f )	// shoot, shoot_empty: 0.667 s
#define MP7_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 30.0f )	// draw, draw_empty: 1.0 s
#define MP7_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 68, 30.0f )	// draw_initial (with the charging handle pull): 2.233 s
#define MP7_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 66, 35.0f )	// reload: 1.857 s
#define MP7_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 82, 35.0f )	// reload_empty (with the charging handle pull): 2.314 s

// P15ah: the named 11-animation set (tf_weapon_anim.h), found by name in the human's v_ model: idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty. The model plays weapons/mp5_clipout, mp5_clipin and mp5_slideback from baked paths (installed by the MP7 block).
#define MP7_NAMED_ANIMS		true
#define MP7_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)

namespace mp7
{
// [RGD] wpn_mp5navy.cpp:149-162 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): in the air, else moving, else ducking, else standing
constexpr tf_recoil::CsKickParams kKickAir = { 0.9f, 0.475f, 0.35f, 0.0425f, 5.0f, 3.0f, 6 };
constexpr tf_recoil::CsKickParams kKickMove = { 0.5f, 0.275f, 0.2f, 0.03f, 3.0f, 2.0f, 10 };	// speed2D > 0
constexpr tf_recoil::CsKickParams kKickDuck = { 0.225f, 0.15f, 0.1f, 0.015f, 2.0f, 1.0f, 10 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.25f, 0.175f, 0.125f, 0.02f, 2.25f, 1.25f, 10 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CMP7WeaponContext : public CBasePlayerGun
{
public:
	CMP7WeaponContext() = delete;
	CMP7WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CMP7WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary, as the AWP and the M3)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return MP7_P_MODEL; }	// P13m
	void PrimaryAttack() override;
	void SecondaryAttack() override { MountedScopeSecondary(); }	// P15db.5: an ACOG zooms like the AUG A3's scope; a plain gun does nothing
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15ah: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return MP7_WEIGHT_KG; }	// P14c: the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireMP7;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CMP7WeaponContext> {
	static constexpr int32_t value = WEAPON_MP7;
};
