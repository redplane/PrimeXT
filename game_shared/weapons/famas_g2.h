/*
famas_g2.h - Tactical Force P12o-B: the FAMAS G2 weapon context (CS 1.6 FAMAS handling; Semi, Full-Auto and Burst)
Primary slot (key 1), 30 round magazine of 5.56 NATO (a tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1), no secondary fire (modes: switch_fire_mode).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_famas.cpp / weapons.h / weapontype.h / weapons.cpp
(cited per value); [human] marks Tactical Force decisions (architecture-design.md of P12o).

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

#define WEAPON_FAMASG2		17	// lowest free id >= 16 (CS 15 is in the HL range TF never reuses; m_iId is 5 bits in delta.lst)
#define FAMASG2_CODE		"famas-g2"
#define FAMASG2_P_MODEL	TF_WEAPON_MODEL( FAMASG2_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define FAMASG2_HOLD_EXT	"ak47"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define FAMASG2_CLASSNAME	weapon_famasg2
#define FAMASG2_MAX_CLIP	30	// [human] 2026-11-29: 30 rounds (CS has 25, [RGD] weapontype.h:201)
#define FAMASG2_DEFAULT_GIVE	30	// [human] 2026-11-29: a new FAMAS comes with a full 30 round magazine (CS 25, [RGD] weapontype.h:171)
#define FAMASG2_DEFAULT_CARRY	90	// P12m pattern ([human] OQ-3): the reserve a new FAMAS brings = the CS limit, [RGD] weapontype.h:253 (3 magazines of 30; MaxCarry 180 = 6)
#define FAMASG2_AMMO		"556nato"	// a tf_ammo name; the carry limit comes from the ammo table
#define FAMASG2_WEIGHT		75	// [RGD] weapontype.h:232
#define FAMASG2_CYCLE_TIME	0.0825f	// [RGD] wpn_famas.cpp:97-105 (Full-Auto; [human] OQ-11 the same for Semi)
#define FAMASG2_BURST_DEF	tf_trigger::MakeBurst( 0.05f, 0.10f, 0.55f )	// [RGD] wpn_famas.cpp:117, :213; weapons.cpp:815, :861-866
#define FAMASG2_RELOAD_TIME	3.3f	// [RGD] weapons.h:2083 (P15am: the fallback; the named set reads reload / reload_empty from the model)
#define FAMASG2_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp:1509 (CS DefaultDeploy; P15am: the fallback, the named set reads the draw length from the model)
#define FAMASG2_DRY_DELAY	0.2f	// [RGD] wpn_famas.cpp:137
#define FAMASG2_DISTANCE	8192.0f	// [RGD] wpn_famas.cpp:165-166
#define FAMASG2_WEIGHT_KG	3.8f	// P14c: loaded weight, FAMAS G2 3.6 kg + 25 rounds (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define FAMASG2_SUSTAINED_MIN	70.0f	// P12x sustained-fire accuracy: the default
#define FAMASG2_SUSTAINED_DROP	2.0f	// P12x [human 2026-11-30]: 2 percentage points per shot (every round fired, a burst of 3 = 6); the default is 1
#define FAMASG2_SUSTAINED_BURST_DROP	4.0f	// P12y [human 2026-11-30]: 4 points per round fired in Burst mode (a burst of 3 = 12); Semi and Full-Auto keep FAMASG2_SUSTAINED_DROP
#define FAMASG2_SUSTAINED_STABLE_TIME	1.5f	// the default
#define FAMASG2_CHAMBER		true	// [human] 2026-11-29: a reload with a round loaded gives 30 + 1, from empty 30 (P11f flag, as the HK USP)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define FAMASG2_MAX_ACCURACY	85.0f
#define FAMASG2_MIN_ACCURACY	76.0f
#define FAMASG2_ACCURACY_DROP	2.0f
#define FAMASG2_ACCURACY_RESTORE_TIME	0.15f
#define FAMASG2_ACCURACY_BURST_DROP	4.0f	// points per round fired in Burst mode
#define FAMASG2_EJECTS_SHELLS	true
#define FAMASG2_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto | tf_trigger::kBurst, tf_trigger::kFullAuto, FAMASG2_BURST_DEF }	// default = CS auto
static_assert( tf_trigger::SameBurst( FAMASG2_BURST_DEF, tf_trigger::BurstDef{ 3, 0.05f, 0.10f, 0.55f } ), "P15au.1: the burst is unchanged: 3 rounds, 0.05 / 0.10 s gaps, 0.55 s cycle" );
static_assert( tf_trigger::IsValidDef( FAMASG2_TRIGGER_MODES ), "P12o: the FAMAS mode table is valid" );
// P15am: used only when the model cannot be read (the named set reads every length from the v_ model): shoot and shoot_empty are 31 frames at 30 fps on the human's model
#define FAMASG2_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 30.0f )	// shoot
#define FAMASG2_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 31, 30.0f )	// shoot_empty

// P15am: the FAMAS G2 runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in the human's right-handed v_ model. The index enum of the old model (idle, reload, draw, shoot1-3) is gone.
// The model plays weapons/famas_magout, famas_magin and famas_boltpull from baked paths.
#define FAMASG2_NAMED_ANIMS	true
#define FAMASG2_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index
// P11h / P15am: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), the SG 552 values on the right-handed model
#define FAMASG2_SHELL_UP		-8.0f
#define FAMASG2_SHELL_FORWARD	10.0f
#define FAMASG2_SHELL_RIGHT	6.0f

namespace famasg2
{
// [RGD] wpn_famas.cpp:192-207 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change )
constexpr tf_recoil::CsKickParams kKickMove = { 1.0f, 0.45f, 0.275f, 0.05f, 4.0f, 2.5f, 7 };	// speed2D > 0
constexpr tf_recoil::CsKickParams kKickAir = { 1.25f, 0.45f, 0.22f, 0.18f, 5.5f, 4.0f, 5 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.575f, 0.325f, 0.2f, 0.011f, 3.25f, 2.0f, 8 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.625f, 0.375f, 0.25f, 0.0125f, 3.5f, 2.25f, 8 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );	// CS order: moving, air, ducking, standing
}

class CFamasG2WeaponContext : public CBasePlayerGun
{
public:
	CFamasG2WeaponContext() = delete;
	CFamasG2WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CFamasG2WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AWP and the M3)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return FAMASG2_P_MODEL; }	// P13m
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// none: the mode is switched with switch_fire_mode (T), never with the secondary attack
	void FireBurstRound() override;
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15am: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return FAMASG2_WEIGHT_KG; }	// P14c: the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }	// P12o-B value, P12q hook
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireFamasG2;

private:
	void FireRound( bool first );	// shared by PrimaryAttack (the first / every Semi and Full-Auto round) and FireBurstRound
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CFamasG2WeaponContext> {
	static constexpr int32_t value = WEAPON_FAMASG2;
};
