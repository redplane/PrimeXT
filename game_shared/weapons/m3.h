/*
m3.h - Tactical Force P12d: the M3 weapon context (CS 1.6 M3 pump shotgun, 12-gauge, six pellets, interruptible shell-by-shell reload)
Primary slot (key 1), 8 shells, no chambered round, 0.875 s between shots, one shell ejected at the pump 0.45 s after each shot.
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_m3.cpp / weapons.h / weapontype.h / weapons.cpp (cited per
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
#include <memory>

#define WEAPON_M3			21	// [RGD] weapontype.h:54 (TF reuses the CS id, as the USP 16, the AWP 18 and the Colt 26)
#define M3_CODE				"m-3"	// P15ai: asset files and folders (the M61 precedent: models/weapons/m-3/{v,p}_m-3.mdl); the class stays weapon_m3
#define M3_V_MODEL	TF_WEAPON_MODEL( M3_CODE, "v" )	// P15ai: the one source of the v_ model (Precache, Deploy)
#define M3_P_MODEL	TF_WEAPON_MODEL( M3_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define M3_HOLD_EXT	"shotgun"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define M3_CLASSNAME			weapon_m3
#define M3_MAX_CLIP			8	// [RGD] weapontype.h:206
#define M3_DEFAULT_GIVE			8	// [RGD] weapontype.h:176 (P12m: plus M3_DEFAULT_CARRY reserve)
#define M3_DEFAULT_CARRY		32	// P12m (human 2026-11-29): reserve a new M3 brings
#define M3_AMMO				"12gauge"	// a tf_ammo name; the carry limit comes from the ammo table
#define M3_WEIGHT			20	// [RGD] weapontype.h:237
#define M3_PELLETS			6	// [human] 2026-11-29 (CS fires 9)
#define M3_CYCLE_TIME			0.875f	// [RGD] wpn_m3.cpp:162
#define M3_DISTANCE			3000.0f	// [RGD] wpn_m3.cpp:132; [human] nothing beyond
#define M3_PELLET_DAMAGE		38	// [human] 2027-01-03 P15dg.5: 15 x 2.5 = 37.5, rounded up (was 15, OQ-M5); the Serbu fires this row too
#define M3_MIN_PELLET_DAMAGE		1	// [human] OQ-M5
#define M3_FULL_DAMAGE_DISTANCE		( 8.0f * 39.37f )	// 314.96 u: full damage to 8 m (P15dg.5, human 2027-01-03; was 15 m, OQ-M4)
#define M3_MIN_DAMAGE_DISTANCE		1969.0f	// 50 m x 39.37 (OQ-M4)
#define M3_DRY_DELAY			0.2f	// TF: one dry click per press, as the USP/Colt/AWP
#define M3_SHELL_DELAY			0.45f	// [RGD] wpn_m3.cpp:184 m_flEjectBrass
#define M3_PUNCH_MIN			4	// [RGD] wpn_m3.cpp:179, on the ground
#define M3_PUNCH_MAX			6
#define M3_PUNCH_AIR_MIN		8	// [RGD] wpn_m3.cpp:181, in the air
#define M3_PUNCH_AIR_MAX		11
#define M3_WEIGHT_KG	3.6f	// P14c: loaded weight, Benelli M3 Super 90 3.3 kg + 7 shells (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define M3_XHAIR_REST_RANGE		( 10.0f * 39.37f )	// [human] P12n: at rest the crosshair shows the pellet spread at 10 m
#define M3_XHAIR_SHOT_RANGE		( 60.0f * 39.37f )	// [human] P12n: a shot opens it to the spread at 60 m (6x)
#define M3_XHAIR_ANCHOR_GAP		4.0f	// P12n calibration: standing rest gap = kBaseGap (480-line units); fired 24 ~ the true 21.6 cone
#define M3_XHAIR_MAX_GAP		48.0f	// P12n: = airborne fired (4 x 2 x 6), so every fired state is visible
#define M3_CONE				0.0675f	// [RGD] wpn_m3.cpp:3 M3_CONE_VECTOR
#define M3_CHAMBER			false	// [human] OQ-M11; one of the three exceptions to the chamber rule (M3, XM1014, Colt Python; 2026-12-04)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define M3_MAX_ACCURACY	95.0f
#define M3_MIN_ACCURACY	85.0f
#define M3_ACCURACY_DROP	3.0f
#define M3_ACCURACY_RESTORE_TIME	0.15f
#define M3_EJECTS_SHELLS		true	// P11h flag; the shell is delayed (client event queues it)
#define M3_TRIGGER_MODES		tf_trigger::kSemiOnly	// P12i A4: supported Semi, default Semi (a pump shotgun: one shot per click)
static_assert( tf_trigger::IsValidDef( M3_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
// P15ai: the 14-animation shotgun set (tf_weapon_anim.h), found by name; never with the named or grenade set
#define M3_NAMED_ANIMS			false
#define M3_SHOTGUN_ANIMS		true
// fallbacks = the human's build_m3 model (frames, fps), used only when the model cannot be read
#define M3_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 26, 36.0f )	// 0.6944, also draw_empty
#define M3_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 36, 36.0f )	// 0.9722
#define M3_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 21, 36.0f )	// 0.5556, also shoot_empty
#define M3_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 16, 30.0f )	// 0.5000, also holster_empty
#define M3_START_RELOAD_ANIM_TIME	tf_shoot_anim::FrameLength( 17, 34.0f )	// 0.4706
#define M3_START_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 46, 36.0f )	// 1.2500
#define M3_INSERT_ANIM_TIME		tf_shoot_anim::FrameLength( 30, 65.0f )	// 0.4462
#define M3_END_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 27, 36.0f )	// 0.7222
#define M3_END_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 36, 36.0f )	// 0.9722
#define M3_LAST_SHOT_ANIM	-1	// P14i: the v_ model's last-shot sequence, -1 = none (shoot_empty is a named role)

namespace m3
{
// P15ai Q-S1: a pull during start_reload / start_reload_empty is remembered and the start animation finishes (the XM1014 keeps the cut)
constexpr tf_shotgun_reload::Rules kReloadRules = { true };
// iuser3: bit 0 = the interrupt flag, bit 1 = the reload started from an empty tube (latched)
constexpr int PackNetExtra( int interrupt, int fromEmpty ) { return ( interrupt ? 1 : 0 ) | ( fromEmpty ? 2 : 0 ); }
constexpr int InterruptOf( int extra ) { return extra & 1; }
constexpr int FromEmptyOf( int extra ) { return ( extra >> 1 ) & 1; }
}

class CM3WeaponContext : public CBasePlayerGun
{
public:
	CM3WeaponContext() = delete;
	CM3WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CM3WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AWP)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return M3_P_MODEL; }	// P13m
	void Holster() override;
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	void ItemPostFrameBegin() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;
	float FallbackShotgunAnimLength( tf_weapon_anim::ShotgunRole r ) const override;
	void OnHolsterStart() override;
	const char *EmptySound() const override;
	float WeightKg() const override { return M3_WEIGHT_KG; }	// P14c: the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m3::PackNetExtra( m_fReloadInterrupt, m_fReloadFromEmpty ); }	// P12d flag, P12q hook, P15ai latch
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_fReloadInterrupt = m3::InterruptOf( in.iuser3 ); m_fReloadFromEmpty = m3::FromEmptyOf( in.iuser3 ); }
	tf_shotgun_reload::Timing ReloadTiming();	// P15ai: the stage lengths from the model and the latched flag

	int m_fReloadInterrupt;				// 1 = Fire was pressed or held during the current insert (networked in weapon_data_t.iuser3 bit 0)
	int m_fReloadFromEmpty;				// 1 = the tube was empty when this reload started (iuser3 bit 1); picks start_reload[_empty] and end_reload[_empty]
	uint16_t m_usFireM3;

private:
	void ApplyReload( const tf_shotgun_reload::Out &out, int fromPhase, bool interrupted );
	void ReloadLog( int from, int to, bool interrupted ) const;
	void EndReload( const char *reason );			// phase Idle, flags 0, log (Holster, OnHolsterStart)
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CM3WeaponContext> {
	static constexpr int32_t value = WEAPON_M3;
};
