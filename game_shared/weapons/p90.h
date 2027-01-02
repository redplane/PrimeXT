/*
p90.h - Tactical Force P13c: the FN P90 weapon context (CS 1.6 P90 handling; Semi and Full-Auto)
Primary slot (key 1), 50 round magazine of 5.7x28 mm (a tf_ammo type) plus a chambered round (a tactical reload gives 50 + 1), no secondary fire
(modes: switch_fire_mode). Not suppressed: tracer and muzzle flash as the other TF rifles. It is also the weapon of the armoury's CS item 2 (P90).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_p90.cpp / weapons.h / weapontype.h / weapons.cpp
(cited per value); [human] marks Tactical Force decisions (architecture-design.md of P13c).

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

#define WEAPON_P90		23	// the lowest free id >= 16 after the MP7 (22); CS 30 is the dev primary
#define P90_CODE		"p-90"	// P15aj: asset files and folders (the M3 m-3 precedent: models/weapons/p-90/{v,p}_p-90.mdl, sound/weapons/p-90/p-90.wav); the class stays weapon_p90
#define P90_P_MODEL	TF_WEAPON_MODEL( P90_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define P90_HOLD_EXT	"carbine"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define P90_CLASSNAME		weapon_p90
#define P90_MAX_CLIP		50	// [RGD] weapontype.h:213
#define P90_DEFAULT_GIVE	50	// [RGD] weapontype.h:185
#define P90_DEFAULT_CARRY	100	// [human] P13c D4: two magazines, the CS MaxCarry ([RGD] weapontype.h:259); the TF MaxCarry is 100 too
#define P90_AMMO		"57mm"	// a tf_ammo name; the carry limit comes from the ammo table
#define P90_WEIGHT		26	// [RGD] weapontype.h P90_WEIGHT
#define P90_CYCLE_TIME		0.066f	// [RGD] wpn_p90.cpp:75-83 (Full-Auto; [human] the same for Semi, as the MP7)
#define P90_RELOAD_TIME		3.4f	// [RGD] weapons.h:1566; P15aj: the NPC and third-person reload only, the named set reads reload / reload_empty from the model
#define P90_DRY_DELAY		0.2f	// CS dry-fire delay, as the other rifles
#define P90_DAMAGE		21.0f	// [RGD] weapons.h:1564 P90_DAMAGE (the bullet table row is BULLET_PLAYER_57MM)
#define P90_RANGE_MODIFIER	0.885f	// [RGD] weapons.h:1565 P90_RANGE_MODIFIER
#define P90_DISTANCE		8192.0f	// [RGD] wpn_p90.cpp:133
#define P90_WEIGHT_KG	3.0f	// P14c: loaded weight, FN P90 2.6 kg + 50 rounds (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define P90_CHAMBER		true	// [human] P13c OQ-M5: a reload with a round loaded gives 50 + 1, from empty 50 (P11f flag)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define P90_MAX_ACCURACY	91.0f
#define P90_MIN_ACCURACY	70.0f
#define P90_ACCURACY_DROP	2.0f
#define P90_ACCURACY_RESTORE_TIME	0.15f
#define P90_EJECTS_SHELLS	true
#define P90_TRACER		true	// not suppressed (the model is v_p90_nosil)
#define P90_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// [human] OQ-M4: born in Full-Auto
static_assert( tf_trigger::IsValidDef( P90_TRIGGER_MODES ), "P13c: the P90 mode table is valid" );
// P15aj: used only when the model cannot be read (the named set reads every length from the human's v_ model)
#define P90_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 22, 30.0f )	// shoot, shoot_empty: 0.700 s
#define P90_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 18, 30.0f )	// draw, draw_empty: 0.567 s
#define P90_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 45, 38.0f )	// draw_initial (with the charging handle pull): 1.158 s
#define P90_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 97, 36.0f )	// reload: 2.667 s
#define P90_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 125, 36.0f )	// reload_empty (with the charging handle pull): 3.444 s

// P15aj: the named 11-animation set (tf_weapon_anim.h), found by name in the human's v_ model: idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty. The model plays weapons/p90_cliprelease, p90_clipout, p90_clipin and p90_boltpull from baked paths (installed by the P90 block).
#define P90_NAMED_ANIMS		true
#define P90_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)

namespace p90
{
// [RGD] wpn_p90.cpp:153-168 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): in the air, else moving, else ducking, else standing
constexpr tf_recoil::CsKickParams kKickAir = { 0.9f, 0.45f, 0.35f, 0.04f, 5.25f, 3.5f, 4 };
constexpr tf_recoil::CsKickParams kKickMove = { 0.45f, 0.3f, 0.2f, 0.0275f, 4.0f, 2.25f, 7 };	// speed2D > 0
constexpr tf_recoil::CsKickParams kKickDuck = { 0.275f, 0.2f, 0.125f, 0.02f, 3.0f, 1.0f, 9 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.3f, 0.225f, 0.125f, 0.02f, 3.25f, 1.25f, 8 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CP90WeaponContext : public CBasePlayerGun
{
public:
	CP90WeaponContext() = delete;
	CP90WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CP90WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary, as the AWP and the M3)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return P90_P_MODEL; }	// P13m
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// none: the mode is switched with switch_fire_mode (T)
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15aj: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return P90_WEIGHT_KG; }	// P14c: the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireP90;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CP90WeaponContext> {
	static constexpr int32_t value = WEAPON_P90;
};
