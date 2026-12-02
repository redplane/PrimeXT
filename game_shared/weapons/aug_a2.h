/*
aug_a2.h - Tactical Force P12r: the AUG A2 weapon context (CS 1.6 AUG handling; Semi and Full-Auto; one-level scope like the AWP's)
Primary slot (key 1), 30 round magazine of 5.56 NATO (a tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1). The secondary attack
toggles ONE zoom level (FOV 55, CS AUG); the scope overlay, blur, hidden view model and hidden crosshairs are the AWP's (CScopedWeaponContext, tf_scope row).
A shot keeps the zoom (CS keeps it through full-auto fire); the dynamic crosshair is shown while not zoomed (marksman rifle class).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_aug.cpp / weapons.h / weapontype.h / weapons.cpp (cited per value);
[human] marks Tactical Force decisions (architecture-design.md of P12r).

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

#define WEAPON_AUGA2		19	// lowest free id in [16, 32) (used: 16, 17, 18, 21, 26, 30, 31); CS 8 is in the HL range TF never reuses; m_iId is 5 bits in delta.lst
#define AUGA2_CODE		"aug-a2"
#define AUGA2_P_MODEL	TF_WEAPON_MODEL( AUGA2_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define AUGA2_HOLD_EXT	"carbine"	// P14x phase 2 (CS AUG hold, human C2); P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define AUGA2_CLASSNAME		weapon_auga2
#define AUGA2_MAX_CLIP		30	// [RGD] weapontype.h:195
#define AUGA2_DEFAULT_GIVE	30	// [RGD] weapontype.h:164
#define AUGA2_DEFAULT_CARRY	90	// P12m pattern ([human] OQ-3 of P12o): the CS 5.56 carry limit (3 magazines of 30; MaxCarry 180 = 6)
#define AUGA2_AMMO		"556nato"	// a tf_ammo name; the carry limit comes from the ammo table
#define AUGA2_WEIGHT		25	// [RGD] weapontype.h:225
#define AUGA2_CYCLE_TIME	0.0825f	// [RGD] wpn_aug.cpp:90 at FOV 90 (Semi uses it too, as the FAMAS)
#define AUGA2_CYCLE_TIME_ZOOM	0.135f	// [RGD] wpn_aug.cpp:90 zoomed
#define AUGA2_ZOOM_FOV		55	// [RGD] wpn_aug.cpp:72
#define AUGA2_RELOAD_TIME	3.3f	// [RGD] weapons.h:757 (the model's reload is 4.23 s, OQ-R5: the CS time, as the FAMAS)
#define AUGA2_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp DefaultDeploy (CS: next attack +0.75 s); the draw animation is 1.49 s
#define AUGA2_DRY_DELAY		0.2f	// [RGD] wpn_aug.cpp:124
#define AUGA2_IDLE_AFTER_SHOT	1.9f	// [RGD] wpn_aug.cpp:171
#define AUGA2_IDLE_TIME		20.0f	// [RGD] wpn_aug.cpp:223
#define AUGA2_DISTANCE		8192.0f	// [RGD] wpn_aug.cpp:152-153
#define AUGA2_WEIGHT_KG	4.0f	// P14c: loaded weight, Steyr AUG A2 3.6 kg + 30 rounds (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define AUGA2_CHAMBER		true	// [human] OQ-R2: a reload with a round loaded gives 30 + 1, from empty 30 (the FAMAS rule)
#define AUGA2_EJECTS_SHELLS	true
#define AUGA2_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto }	// [human]: Semi and Full-Auto; the CS AUG is automatic -> default Full-Auto
static_assert( tf_trigger::IsValidDef( AUGA2_TRIGGER_MODES ), "P12r: the AUG mode table is valid" );
#define AUGA2_SHOOT_ANIM_TIME	tf_shoot_anim::FrameLength( 13, 30.0f )	// shoot1-3: 13 frames at 30 fps = 0.4 s; used only when the model cannot be read

// Sequence order of the v_ model (= [RGD] weapons.h:764-771 aug_e: idle, reload, draw, shoot1-3)
enum auga2_e
{
	AUGA2_IDLE = 0,
	AUGA2_RELOAD,
	AUGA2_DRAW,
	AUGA2_SHOOT1,
	AUGA2_SHOOT2,
	AUGA2_SHOOT3
};
#define AUGA2_LAST_SHOT_ANIM	-1	// P14i: the v_ model's last-shot sequence, -1 = none (the normal shoot animation plays)

namespace auga2
{
// [RGD] wpn_aug.cpp:173-188 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): the same numbers as the FAMAS, kept as the AUG's own
// constants so tuning one rifle never changes the other
constexpr tf_recoil::CsKickParams kKickMove = { 1.0f, 0.45f, 0.275f, 0.05f, 4.0f, 2.5f, 7 };	// speed2D > 0
constexpr tf_recoil::CsKickParams kKickAir = { 1.25f, 0.45f, 0.22f, 0.18f, 5.5f, 4.0f, 5 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.575f, 0.325f, 0.2f, 0.011f, 3.25f, 2.0f, 8 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.625f, 0.375f, 0.25f, 0.0125f, 3.5f, 2.25f, 8 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );	// CS order: moving, air, ducking, standing
inline float CycleTime( bool zoomed ) { return zoomed ? AUGA2_CYCLE_TIME_ZOOM : AUGA2_CYCLE_TIME; }	// [RGD] wpn_aug.cpp:90
}

class CAugA2WeaponContext : public CScopedWeaponContext
{
public:
	CAugA2WeaponContext() = delete;
	CAugA2WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CAugA2WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AWP and the FAMAS)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return AUGA2_P_MODEL; }	// P13m
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	float FallbackShootAnimLength( int iAnim ) const override;
	const char *EmptySound() const override;
	float WeightKg() const override { return AUGA2_WEIGHT_KG; }	// P14c: the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override;	// the scope resume (iuser3) + the kick direction (fuser2)
	void ReadNetExtra( const WeaponNetExtra &in ) override;

	int m_iKickDirection;		// CS m_iDirection (0/1), networked in weapon_data_t.fuser2
	uint16_t m_usFireAugA2;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CAugA2WeaponContext> {
	static constexpr int32_t value = WEAPON_AUGA2;
};
