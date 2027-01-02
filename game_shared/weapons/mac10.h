/*
mac10.h - Tactical Force P14w: the MAC-10 weapon context (CS 1.6 MAC-10 handling; Semi and Full-Auto)
Primary slot (key 1, position 11), 30 round magazine of .45 ACP (the tf_ammo type the HK USP uses, one shared reserve), a chambered round (a tactical reload gives 30 + 1, from empty 30; P15j replaces the P14w open bolt),
no secondary fire, Semi and Full-Auto (T), born in Full-Auto. Not suppressed: normal report, dim flash, tracer. It is also the weapon of the armoury's CS item 3 (MAC-10).
Third person: the CS one-handed TMP / MAC-10 hold ("onehanded", the set the pistols use).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_mac10.cpp / weapons.h / weapontype.h / weapons.cpp
(cited per value); [human] marks Tactical Force decisions (architecture-design.md of P14w).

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

#define WEAPON_MAC10		29	// the last free id in [16, 32) after the AK-47 (28); with it the 5-bit m_iId is full (31 is HL's WEAPON_SUIT)
#define MAC10_CODE		"mac-10"	// P15an (human, 2026-12-08): the asset code, models/weapons/mac-10/{v,p}_mac-10.mdl (was "mac10"); the class stays weapon_mac10, the fire event stays "mac10"
#define MAC10_P_MODEL		TF_WEAPON_MODEL( MAC10_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground)
#define MAC10_HOLD_EXT		"onehanded"	// [human] 2026-12-02 note 2: the CS TMP / MAC-10 one-handed hold ([RGD] wpn_mac10.cpp:64); terror.mdl has the six sequences
#define MAC10_CLASSNAME		weapon_mac10
#define MAC10_MAX_CLIP		30	// [RGD] weapontype.h:194
#define MAC10_DEFAULT_GIVE	30	// [RGD] weapontype.h:163
#define MAC10_DEFAULT_CARRY	90	// [human] Q7: the reserve a new MAC-10 brings (3 magazines of 30; the .45 ACP MaxCarry is 100, shared with the USP)
#define MAC10_AMMO		"45acp"	// a tf_ammo name; the carry limit comes from the ammo table
#define MAC10_WEIGHT		25	// [RGD] weapontype.h:224
#define MAC10_WEIGHT_KG		3.5f	// [human] Q-W4: Ingram M10 .45 2.84 kg + a loaded 30-round magazine (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define MAC10_CYCLE_TIME	0.07f	// [RGD] wpn_mac10.cpp:71,75
#define MAC10_RELOAD_TIME	3.15f	// [RGD] weapons.h:1449 (P15an: the fallback; the named set reads reload / reload_empty from the model)
#define MAC10_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp:1509 (CS DefaultDeploy; P15an: the fallback, the named set reads the draw length from the model)
#define MAC10_DRY_DELAY		0.2f	// [RGD] wpn_mac10.cpp:97
#define MAC10_DAMAGE		29	// [RGD] weapons.h:1447
#define MAC10_RANGE_MODIFIER	0.82f	// [RGD] weapons.h:1448
#define MAC10_DISTANCE		8192.0f	// [RGD] wpn_mac10.cpp:125 (penetration 1 is not modelled)
#define MAC10_CHAMBER		true	// [human] 2026-12-03 (P15j): 30 + 1 after a reload with a round left, 30 from empty (P11f); replaces P14w Q7
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define MAC10_MAX_ACCURACY	90.0f
#define MAC10_MIN_ACCURACY	68.0f
#define MAC10_ACCURACY_DROP	4.0f
#define MAC10_ACCURACY_RESTORE_TIME	0.15f
#define MAC10_EJECTS_SHELLS	true
#define MAC10_TRACER		true
#define MAC10_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// [human] 2026-12-03 (P15j): Semi and Full-Auto, born in Full-Auto
// P15an: used only when the model cannot be read (the named set reads every length from the v_ model): shoot and shoot_empty are 23 frames at 27 fps on the human's model
#define MAC10_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 23, 27.0f )	// shoot
#define MAC10_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 23, 27.0f )	// shoot_empty
static_assert( tf_trigger::IsValidDef( MAC10_TRIGGER_MODES ), "P15j: the MAC-10 mode table is valid" );

// P15an: the MAC-10 runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in the human's right-handed v_ model (no suppressor). The index enum of the old model
// (idle, reload, draw, shoot1-3, then the suppressor-stock set) is gone. The model plays weapons/mac10_clipout, mac10_clipin, mac10_boltpull, holster-1
// and dryfire_pistol from baked paths (they keep their names).
#define MAC10_NAMED_ANIMS	true
#define MAC10_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index
// P11h / P15an: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), the values of the old model
#define MAC10_SHELL_UP		-8.0f
#define MAC10_SHELL_FORWARD	4.0f
#define MAC10_SHELL_RIGHT	6.0f

namespace mac10
{
// [RGD] wpn_mac10.cpp:146-161 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): in the air first, then moving (speed2D > 0), then ducking, else standing
constexpr tf_recoil::CsKickParams kKickAir = { 1.3f, 0.55f, 0.4f, 0.05f, 4.75f, 3.75f, 5 };
constexpr tf_recoil::CsKickParams kKickMove = { 0.9f, 0.45f, 0.25f, 0.035f, 3.5f, 2.75f, 7 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.75f, 0.4f, 0.175f, 0.03f, 2.75f, 2.5f, 10 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.775f, 0.425f, 0.2f, 0.03f, 3.0f, 2.75f, 9 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CMac10WeaponContext : public CBasePlayerGun
{
public:
	CMac10WeaponContext() = delete;
	CMac10WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CMac10WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return MAC10_P_MODEL; }
	void PrimaryAttack() override;
	void SecondaryAttack() override {}	// none
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15an: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return MAC10_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

	uint16_t m_usFireMac10;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CMac10WeaponContext> {
	static constexpr int32_t value = WEAPON_MAC10;
};
