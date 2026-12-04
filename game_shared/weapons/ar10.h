/*
ar10.h - Tactical Force P12s: the AR-10 weapon context (CS 1.6 SG550 handling; semi-automatic sniper rifle; one-level scope like the AWP's; P15ab: the named 11-animation set)
Primary slot (key 1), 30 round magazine of 5.56 NATO (a tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1), Semi only.
The secondary attack toggles ONE zoom level (FOV 40); the scope overlay, blur, hidden view model and hidden crosshairs are the AWP's
(CScopedWeaponContext, tf_scope row). No crosshair while not zoomed (sniper rifle class). A shot keeps the zoom (CS SG550).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_sg550.cpp / weapons.h / weapontype.h / weapons.cpp (cited per value);
[human] marks Tactical Force decisions (architecture-design.md of P12s).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapon_layer.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_recoil.h"
#include "weapons/tf_scoped_weapon.h"
#include <memory>

#define WEAPON_AR10		20	// lowest free id in [16, 32) after the AUG's 19 (CS 13 is in the HL range TF never reuses); m_iId is 5 bits in delta.lst
#define AR10_CODE		"ar-10"
#define AR10_P_MODEL	TF_WEAPON_MODEL( AR10_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define AR10_HOLD_EXT	"ak47"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define AR10_CLASSNAME		weapon_ar10
#define AR10_MAX_CLIP		30	// [RGD] weapontype.h:199 (OQ-S2)
#define AR10_DEFAULT_GIVE	30	// [RGD] weapontype.h:169
#define AR10_DEFAULT_CARRY	90	// P12m pattern: 3 magazines of 30 (the 5.56 NATO MaxCarry is 180)
#define AR10_AMMO		"556nato"	// a tf_ammo name; the carry limit comes from the ammo table (OQ-S1)
#define AR10_WEIGHT		20	// [RGD] weapontype.h:230
#define AR10_CYCLE_TIME		0.25f	// [RGD] wpn_sg550.cpp:100-112
#define AR10_ZOOM_FOV		40	// the AWP's single level (OQ-S5; CS has 40 / 15)
#define AR10_RELOAD_TIME	3.35f	// [RGD] weapons.h:1986 (OQ-S9); P15ab: the fallback (and the NPC / third-person reload), the named set reads reload / reload_empty from the model
#define AR10_DRY_DELAY		0.2f	// [RGD] wpn_sg550.cpp:202-218
#define AR10_DISTANCE		8192.0f	// [RGD] weapons.h:1984-1985
#define AR10_WEIGHT_KG	4.5f	// P14c: loaded weight, ArmaLite AR-10 3.9 kg + 20 rounds (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define AR10_UNSCOPED_ADD	0.025f	// [RGD] wpn_sg550.cpp:121-124: unscoped adds 0.025 to every tier
#define AR10_SETTLE_TIME	( 0.33f / 0.35f )	// 0.943 s: CS accuracy 0.65 -> 0.98 at 0.35 per s ([RGD] wpn_sg550.cpp:126-136)
#define AR10_STILL_SPEED	10.0f	// the AWP's blend: "still" up to 10 u/s ...
#define AR10_MOVE_SPEED		80.0f	/* real speeds (2026-12-05): 150 x 118 / 225 = 78.7, rounded so the 10 -> 80 span is exactly half the old 10 -> 150 */	// ... fully moving at the zoomed top speed
#define AR10_MIN_ACCURACY	70.0f	// P12u sustained-fire accuracy (percent): the CBaseWeaponContext default; set explicitly so the AR-10 tuning is in one place
#define AR10_ACCURACY_DROP	5.0f	// P12u [human 2026-11-30]: 5 percentage points per shot (the default is 1)
#define AR10_ACCURACY_STABLE_TIME	1.5f	// P12u s standing still for min -> 100 % (crouching: x0.8)
#define AR10_CHAMBER		true	// [human] 2026-11-29 (OQ-S3): a reload with a round loaded gives 30 + 1, from empty 30 (the FAMAS / AUG rule, P11f)
#define AR10_EJECTS_SHELLS	true
#define AR10_TRIGGER_MODES	tf_trigger::kSemiOnly	// [human]: semi-automatic only
static_assert( tf_trigger::IsValidDef( AR10_TRIGGER_MODES ), "P12s: the AR-10 mode table is valid" );
// P15ab: used only when the model cannot be read (the named set reads every length from the v_ model); the human's model (build_ar-10): shoot and
// shoot_empty 32 frames at 35 fps (0.8857 s), draw / draw_empty 47 at 33 (1.3939 s), draw_initial 77 at 36 (2.1111 s, the charging handle),
// reload 90 at 36 (2.4722 s), reload_empty 141 at 36 (3.8889 s, the charging handle)
#define AR10_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 32, 35.0f )	// shoot
#define AR10_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 32, 35.0f )	// shoot_empty
#define AR10_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 47, 33.0f )	// draw, draw_empty
#define AR10_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 77, 36.0f )	// draw_initial
#define AR10_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 90, 36.0f )	// reload
#define AR10_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 141, 36.0f )	// reload_empty

// P15ab: the AR-10 runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in the human's right-handed v_ model (build_ar-10). The index enum of the old
// Ultra Pack model (idle, shoot1-2, reload, draw) is gone. The model plays weapons/sbr_{clipout,clipin,boltpull,forearm}.wav from baked paths.
#define AR10_NAMED_ANIMS	true
#define AR10_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index

namespace ar10
{
// pure (P14c): the speed penalty = the weight penalty, plus the scope extra while zoomed (the AWP, 7 kg: 40, zoomed 100)
inline float SpeedPenaltyFor( bool zoomed ) { return tf_speed::PenaltyFromWeight( AR10_WEIGHT_KG ) + ( zoomed ? tf_speed::kScopeZoomExtraPenalty : 0.0f ); }
}

class CAR10WeaponContext : public CScopedWeaponContext
{
public:
	CAR10WeaponContext() = delete;
	CAR10WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CAR10WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AWP and the AUG)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return AR10_P_MODEL; }	// P13m
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15ab: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return AR10_WEIGHT_KG; }	// P14c
	float ExtraSpeedPenalty() const override { return IsZoomed() ? tf_speed::kScopeZoomExtraPenalty : 0.0f; }	// P14c: the scope extra while zoomed

	uint16_t m_usFireAR10;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CAR10WeaponContext> {
	static constexpr int32_t value = WEAPON_AR10;
};
