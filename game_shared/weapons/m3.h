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
#include "weapon_layer.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_shotgun_reload.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_shoot_anim.h"
#include <memory>

#define WEAPON_M3			21	// [RGD] weapontype.h:54 (TF reuses the CS id, as the USP 16, the AWP 18 and the Colt 26)
#define M3_CODE				"m3"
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
#define M3_PELLET_DAMAGE		15	// [human] OQ-M5
#define M3_MIN_PELLET_DAMAGE		1	// [human] OQ-M5
#define M3_FULL_DAMAGE_DISTANCE		590.0f	// 15 m x 39.37 (OQ-M4)
#define M3_MIN_DAMAGE_DISTANCE		1969.0f	// 50 m x 39.37 (OQ-M4)
#define M3_START_RELOAD_TIME		0.55f	// [RGD] wpn_m3.cpp:189 fStartDelay
#define M3_INSERT_TIME			0.45f	// [RGD] wpn_m3.cpp:189 fDelay
#define M3_AFTER_RELOAD_TIME		1.0f	// the after_reload animation, 36 frames at 36 fps
#define M3_IDLE_AFTER_RELOAD		1.5f	// [RGD] wpn_m3.cpp:225
#define M3_DEPLOY_DELAY			0.75f	// [RGD] weapons.cpp:1509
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
#define M3_EJECTS_SHELLS		true	// P11h flag; the shell is delayed (client event queues it)
#define M3_TRIGGER_MODES		tf_trigger::kSemiOnly	// P12i A4: supported Semi, default Semi (a pump shotgun: one shot per click)
static_assert( tf_trigger::IsValidDef( M3_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
#define M3_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 39, 36.0f )	// P12i A6: shoot1-2, used only when the model cannot be read

// Sequence order of the v_ model (the CS M3 set without a holster, [RGD] weapons.h:1336-1345)
enum m3_e
{
	M3_IDLE = 0,
	M3_SHOOT1,
	M3_SHOOT2,
	M3_INSERT,
	M3_AFTER_RELOAD,
	M3_START_RELOAD,
	M3_DRAW
};
#define M3_LAST_SHOT_ANIM	-1	// P14i: the v_ model's last-shot sequence, -1 = none (the normal shoot animation plays)

namespace m3
{
constexpr tf_shotgun_reload::Timing kReloadTiming = { M3_START_RELOAD_TIME, M3_INSERT_TIME, M3_AFTER_RELOAD_TIME, M3_IDLE_AFTER_RELOAD };
}

class CM3WeaponContext : public CBaseWeaponContext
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
	float FallbackShootAnimLength( int iAnim ) const override;
	const char *EmptySound() const override;
	float WeightKg() const override { return M3_WEIGHT_KG; }	// P14c: the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_fReloadInterrupt; }	// P12d flag, P12q hook
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_fReloadInterrupt = in.iuser3; }

	int m_fReloadInterrupt;				// 1 = Fire was pressed or held during the current insert (networked in weapon_data_t.iuser3)
	uint16_t m_usFireM3;

private:
	void ApplyReload( const tf_shotgun_reload::Out &out, int fromPhase, bool interrupted );
	void ReloadLog( int from, int to, bool interrupted ) const;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CM3WeaponContext> {
	static constexpr int32_t value = WEAPON_M3;
};
