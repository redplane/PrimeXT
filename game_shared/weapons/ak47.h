/*
ak47.h - Tactical Force P14v: the AK-47 weapon context (CS 1.6 AK-47 handling; Semi and Full-Auto; P15u: the named 11-animation set, code ak-47)
Primary slot (key 1, position 10), 30 round magazine of 7.62x39mm (a tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1), no secondary fire,
Semi and Full-Auto (T, P15j), born in Full-Auto. Not suppressed: bright flash, tracer. It is also the weapon of the armoury's CS item 4 (AK-47).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_ak47.cpp / weapons.h / weapontype.h / weapons.cpp
(cited per value); [human] marks Tactical Force decisions (architecture-design.md of P14v).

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

#define WEAPON_AK47		28	// lowest free id in [16, 32) after the Glock 18 (27); with the MAC-10 (29) the 5-bit m_iId is full (31 is HL's WEAPON_SUIT)
#define AK47_CODE		"ak-47"	// P15u (human, 2026-12-04): the asset code, models/weapons/ak-47/{v,p}_ak-47.mdl (was "ak47"); the class stays weapon_ak47, the fire event stays "ak47"
#define AK47_P_MODEL		TF_WEAPON_MODEL( AK47_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground)
#define AK47_HOLD_EXT	"ak47"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define AK47_CLASSNAME		weapon_ak47
#define AK47_MAX_CLIP		30	// [RGD] weapontype.h:212
#define AK47_DEFAULT_GIVE	30	// [RGD] weapontype.h:183
#define AK47_DEFAULT_CARRY	90	// [human] Q6: the reserve a new AK-47 brings (3 magazines of 30; MaxCarry 180)
#define AK47_AMMO		"762x39"	// a tf_ammo name; the carry limit comes from the ammo table
#define AK47_WEIGHT		25	// [RGD] weapontype.h:244
#define AK47_WEIGHT_KG		4.3f	// P14c method: AK-47 3.47 kg + a loaded 30-round steel magazine about 0.8 kg (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define AK47_CYCLE_TIME		0.0955f	// [RGD] wpn_ak47.cpp:77-85
#define AK47_RELOAD_TIME	2.45f	// [RGD] weapons.h:704 (P15u: the fallback; the named set reads reload / reload_empty from the model)
#define AK47_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp:1509 (CS DefaultDeploy; P15u: the fallback, the named set reads the draw length from the model)
#define AK47_DRY_DELAY		0.2f	// [RGD] wpn_ak47.cpp:107
#define AK47_DAMAGE		36	// [RGD] weapons.h:702
#define AK47_RANGE_MODIFIER	0.98f	// [RGD] weapons.h:703
#define AK47_DISTANCE		8192.0f	// [RGD] wpn_ak47.cpp:132 (penetration 2 is not modelled)
#define AK47_CHAMBER		true	// [human] Q5: a reload with a round loaded gives 30 + 1, from empty 30 (P11f flag)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define AK47_MAX_ACCURACY	88.0f
#define AK47_MIN_ACCURACY	74.0f
#define AK47_ACCURACY_DROP	4.0f
#define AK47_ACCURACY_RESTORE_TIME	0.15f
#define AK47_EJECTS_SHELLS	true
#define AK47_TRACER		true
#define AK47_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// [human] 2026-12-03 (P15j): Semi and Full-Auto, born in Full-Auto
#define AK47_SUSTAINED_MIN	70.0f	// [human] Q8: the default
#define AK47_SUSTAINED_DROP	2.0f	// [human] Q8: 2 percentage points per shot (the default is 1)
#define AK47_SUSTAINED_STABLE_TIME	1.5f	// [human] Q8: the default (1.2 s crouched)
// P15u: used only when the model cannot be read (the named set reads every length from the v_ model): shoot and shoot_empty are 16 frames at 30 fps on the human's model
#define AK47_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 16, 30.0f )	// shoot
#define AK47_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 16, 30.0f )	// shoot_empty
static_assert( tf_trigger::IsValidDef( AK47_TRIGGER_MODES ), "P15j: the AK-47 mode table is valid" );

// P15u: the AK-47 runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in the human's right-handed v_ model. The index enum of the old CS model (idle1, reload, draw, shoot1-3) is gone.
// The model plays weapons/ak47_boltpull, ak47_clipout and ak47_clipin from baked paths.
#define AK47_NAMED_ANIMS	true
#define AK47_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index
// P11h / P15u: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), the SG 552 values on the right-handed model
#define AK47_SHELL_UP		-8.0f
#define AK47_SHELL_FORWARD	10.0f
#define AK47_SHELL_RIGHT	6.0f

namespace ak47
{
// [RGD] wpn_ak47.cpp:156-171 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): moving first (speed2D > 0), then in the air, then ducking, else standing
constexpr tf_recoil::CsKickParams kKickMove = { 1.5f, 0.45f, 0.225f, 0.05f, 6.5f, 2.5f, 7 };
constexpr tf_recoil::CsKickParams kKickAir = { 2.0f, 1.0f, 0.5f, 0.35f, 9.0f, 6.0f, 5 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.9f, 0.35f, 0.15f, 0.025f, 5.5f, 1.5f, 9 };
constexpr tf_recoil::CsKickParams kKickStand = { 1.0f, 0.375f, 0.175f, 0.0375f, 5.75f, 1.75f, 8 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CAK47WeaponContext : public CBasePlayerGun
{
public:
	CAK47WeaponContext() = delete;
	CAK47WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CAK47WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return AK47_P_MODEL; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// none
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15u: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return AK47_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireAK47;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CAK47WeaponContext> {
	static constexpr int32_t value = WEAPON_AK47;
};
