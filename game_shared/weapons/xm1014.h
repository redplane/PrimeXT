/*
xm1014.h - Tactical Force P14l: the XM1014 weapon context (CS 1.6 XM1014 semi-automatic shotgun, 12-gauge, six pellets, interruptible shell-by-shell reload)
Primary slot (key 1), 7 shells, no chambered round, 0.25 s between shots (semi-automatic), the shell is ejected at once. The pellet falloff is the M3 curve.
P15ak: the human's v_ model on the 14-animation shotgun set (asset code xm-1014), the M3 code path of P15ai.
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_xm1014.cpp / weapons.h / weapontype.h (cited per
value); [human] marks Tactical Force decisions.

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
#include "weapons/tf_shotgun_reload.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/m3.h"
#include <memory>

#define WEAPON_XM1014			25	// the lowest free id in [16, 32) after the Dragunov's 24 (CS 12 is in the HL range TF never reuses); m_iId is 5 bits in delta.lst
#define XM1014_CODE			"xm-1014"	// P15ak: asset files and folders (the M3 precedent: models/weapons/xm-1014/{v,p}_xm-1014.mdl); the class stays weapon_xm1014
#define XM1014_V_MODEL	TF_WEAPON_MODEL( XM1014_CODE, "v" )	// P15ak: the one source of the v_ model (Precache, Deploy)
#define XM1014_P_MODEL	TF_WEAPON_MODEL( XM1014_CODE, "p" )	// the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry, ground)
#define XM1014_HOLD_EXT	"shotgun"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define XM1014_CLASSNAME		weapon_xm1014
#define XM1014_MAX_CLIP			7	// [RGD] weapontype.h:193
#define XM1014_DEFAULT_GIVE		7	// [RGD] weapontype.h:161 (plus XM1014_DEFAULT_CARRY reserve)
#define XM1014_DEFAULT_CARRY		32	// [human] Q7: reserve a new XM1014 brings (as the M3)
#define XM1014_AMMO			"12gauge"	// a tf_ammo name; the carry limit comes from the ammo table
#define XM1014_WEIGHT			20	// [RGD] weapontype.h:222
#define XM1014_PELLETS			6	// [RGD] wpn_xm1014.cpp:130
#define XM1014_CYCLE_TIME		0.25f	// [RGD] wpn_xm1014.cpp:161
#define XM1014_DISTANCE			M3_DISTANCE	// 3000 u, the M3 curve (CS traces 3048 u)
#define XM1014_PELLET_DAMAGE		30	// [human] 2027-01-03 P15dg.5: 12 x 2.5 (= floor( 0.8 x 38 ))
static_assert( XM1014_PELLET_DAMAGE == 30 && XM1014_PELLET_DAMAGE < M3_PELLET_DAMAGE, "P15dg.5: 12 x 2.5 = 30, still below the M3" );
#define XM1014_MIN_PELLET_DAMAGE	M3_MIN_PELLET_DAMAGE
#define XM1014_FULL_DAMAGE_DISTANCE	M3_FULL_DAMAGE_DISTANCE	// 314.96 u (8 m, P15dg.5)
#define XM1014_MIN_DAMAGE_DISTANCE	M3_MIN_DAMAGE_DISTANCE	// 1969 u (50 m)
#define XM1014_DRY_DELAY		0.2f
#define XM1014_PUNCH_MIN		3	// [RGD] wpn_xm1014.cpp:173-180, on the ground
#define XM1014_PUNCH_MAX		5
#define XM1014_PUNCH_AIR_MIN		7	// in the air
#define XM1014_PUNCH_AIR_MAX		10
#define XM1014_WEIGHT_KG		4.1f	// loaded weight, Benelli M4 / XM1014 3.82 kg + 7 shells (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define XM1014_XHAIR_REST_RANGE		( 10.0f * 39.37f )	// P12n: at rest the crosshair shows the pellet spread at 10 m
#define XM1014_XHAIR_SHOT_RANGE		( 60.0f * 39.37f )	// a shot opens it to the spread at 60 m
#define XM1014_XHAIR_ANCHOR_GAP		4.0f
#define XM1014_XHAIR_MAX_GAP		48.0f
#define XM1014_CONE			0.0725f	// [RGD] wpn_xm1014.cpp:3
#define XM1014_CHAMBER			false	// [human] Q7; one of the three exceptions to the chamber rule (M3, XM1014, Colt Python; 2026-12-04)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define XM1014_MAX_ACCURACY	95.0f
#define XM1014_MIN_ACCURACY	85.0f
#define XM1014_ACCURACY_DROP	3.0f
#define XM1014_ACCURACY_RESTORE_TIME	0.15f
#define XM1014_EJECTS_SHELLS		true	// D6: ejected at once, no pump delay
#define XM1014_TRIGGER_MODES		tf_trigger::kSemiOnly	// semi-automatic: one shot per pull
static_assert( tf_trigger::IsValidDef( XM1014_TRIGGER_MODES ), "the default mode is in the supported mask" );
// P15ak: the 14-animation shotgun set (tf_weapon_anim.h), found by name; never with the named or grenade set
#define XM1014_NAMED_ANIMS		false
#define XM1014_SHOTGUN_ANIMS		true
// fallbacks = the human's build_xm-1014 model (frames, fps), used only when the model cannot be read
#define XM1014_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 46, 30.0f )	// 1.5000, also draw_empty
#define XM1014_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 51, 30.0f )	// 1.6667
#define XM1014_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// 0.4333, also shoot_empty
#define XM1014_HOLSTER_ANIM_TIME	tf_shoot_anim::FrameLength( 14, 30.0f )	// 0.4333, also holster_empty
#define XM1014_START_RELOAD_ANIM_TIME	tf_shoot_anim::FrameLength( 21, 30.0f )	// 0.6667, also start_reload_empty
#define XM1014_START_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 21, 30.0f )	// 0.6667
#define XM1014_INSERT_ANIM_TIME		tf_shoot_anim::FrameLength( 17, 35.0f )	// 0.4571
#define XM1014_END_RELOAD_ANIM_TIME	tf_shoot_anim::FrameLength( 32, 30.0f )	// 1.0333
#define XM1014_END_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 37, 30.0f )	// 1.2000
#define XM1014_LAST_SHOT_ANIM	-1	// P14i: the v_ model's last-shot sequence, -1 = none (shoot_empty is a named role)

namespace xm1014
{
// P15ak: the shotgun-set rule (as the M3, P15ai Q-S1): a pull during start_reload / start_reload_empty is remembered and the start animation finishes
constexpr tf_shotgun_reload::Rules kReloadRules = { true };
}

class CXM1014WeaponContext : public CBasePlayerGun
{
public:
	CXM1014WeaponContext() = delete;
	CXM1014WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CXM1014WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AWP)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return XM1014_P_MODEL; }
	void Holster() override;
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	void ItemPostFrameBegin() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;
	float FallbackShotgunAnimLength( tf_weapon_anim::ShotgunRole r ) const override;
	void OnHolsterStart() override;
	const char *EmptySound() const override;
	float WeightKg() const override { return XM1014_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m3::PackNetExtra( m_fReloadInterrupt, m_fReloadFromEmpty ); }	// P15ak: the M3 packing (bit 0 interrupt, bit 1 fromEmpty)
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_fReloadInterrupt = m3::InterruptOf( in.iuser3 ); m_fReloadFromEmpty = m3::FromEmptyOf( in.iuser3 ); }
	tf_shotgun_reload::Timing ReloadTiming();	// P15ak: the stage lengths from the model and the latched flag

	int m_fReloadInterrupt;				// 1 = Fire was pressed or held during the current insert (networked in weapon_data_t.iuser3 bit 0)
	int m_fReloadFromEmpty;				// 1 = the tube was empty when this reload started (iuser3 bit 1); picks start_reload[_empty] and end_reload[_empty]
	uint16_t m_usFireXM1014;

private:
	void ApplyReload( const tf_shotgun_reload::Out &out, int fromPhase, bool interrupted );
	void ReloadLog( int from, int to, bool interrupted ) const;
	void EndReload( const char *reason );			// phase Idle, flags 0, log (Holster, OnHolsterStart)
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CXM1014WeaponContext> {
	static constexpr int32_t value = WEAPON_XM1014;
};
