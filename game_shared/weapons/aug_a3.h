/*
aug_a3.h - Tactical Force P12r: the AUG weapon context (CS 1.6 AUG handling; Semi and Full-Auto; one-level scope like the AWP's).
P15w (human, 2026-12-04): the AUG A2 was replaced by the AUG A1. P15ca.1 (human, 2026-12-17): the AUG A1 is replaced by the AUG A3 (class weapon_aug, code aug-a3, the human's right-handed
CS:GO conversion model on the named 11-animation set; it carries the P15bu.1 view-model block, fov 74).
Primary slot (key 1), 30 round magazine of 5.56 NATO (a tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1). The secondary attack
toggled ONE zoom level (FOV 55, CS AUG) through its own scope until P15de.1 (human 2027-01-02): the AUG A3 has NO built-in scope any more (the designer removed
the ACOG bodygroup); a bare AUG A3 cannot zoom (the right button does nothing). It takes either optic (CScopedWeaponContext through the mounted item): the ACOG
(FOV 55, the old AUG overlay and click) or the 8x (FOV 40, the Scout reticle). A shot keeps the zoom with either optic (CS keeps it through full-auto fire, Q3);
the accuracy is the AUG's own (the firing mode picks it) with or without an optic; the dynamic crosshair is shown while not zoomed.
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

#define WEAPON_AUGA3		19	// lowest free id in [16, 32) (used: 16, 17, 18, 21, 26, 30, 31); CS 8 is in the HL range TF never reuses; m_iId is 5 bits in delta.lst
#define AUGA3_CODE		"aug-a3"
#define AUGA3_P_MODEL	TF_WEAPON_MODEL( AUGA3_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define AUGA3_HOLD_EXT	"carbine"	// P14x phase 2 (CS AUG hold, human C2); P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define AUGA3_CLASSNAME		weapon_aug
#define AUGA3_MAX_CLIP		30	// [RGD] weapontype.h:195
#define AUGA3_DEFAULT_GIVE	30	// [RGD] weapontype.h:164
#define AUGA3_DEFAULT_CARRY	90	// P12m pattern ([human] OQ-3 of P12o): the CS 5.56 carry limit (3 magazines of 30; MaxCarry 180 = 6)
#define AUGA3_AMMO		"556nato"	// a tf_ammo name; the carry limit comes from the ammo table
#define AUGA3_WEIGHT		25	// [RGD] weapontype.h:225
// P15x: the two cycle times below are the fallback used only while no RPM has been picked (a client context before its first snapshot)
#define AUGA3_CYCLE_TIME	0.0825f	// [RGD] wpn_aug.cpp:90 at FOV 90 (Semi uses it too, as the FAMAS)
#define AUGA3_CYCLE_TIME_ZOOM	0.135f	// [RGD] wpn_aug.cpp:90 zoomed
#define AUGA3_MIN_RPM		650	// [human] P15x: the picked rate of fire of an AUG A3 is a whole RPM in 650 to 750 (kept for the life of the instance)
#define AUGA3_MAX_RPM		750
#define AUGA3_ZOOM_FOV		55	// [RGD] wpn_aug.cpp:72
#define AUGA3_RELOAD_TIME	3.3f	// [RGD] weapons.h:757 (P15w: the fallback; the named set reads reload / reload_empty from the model)
#define AUGA3_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp DefaultDeploy (P15w: the fallback; the named set reads the draw length from the model)
#define AUGA3_DRY_DELAY		0.2f	// [RGD] wpn_aug.cpp:124
#define AUGA3_DISTANCE		8192.0f	// [RGD] wpn_aug.cpp:152-153
#define AUGA3_WEIGHT_KG	4.0f	// P14c: loaded weight, Steyr AUG A3 3.6 kg + 30 rounds (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define AUGA3_CHAMBER		true	// [human] OQ-R2: a reload with a round loaded gives 30 + 1, from empty 30 (the FAMAS rule)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define AUGA3_MAX_ACCURACY	90.0f
#define AUGA3_MIN_ACCURACY	80.0f
#define AUGA3_ACCURACY_DROP	2.0f
#define AUGA3_ACCURACY_RESTORE_TIME	0.15f
#define AUGA3_EJECTS_SHELLS	true
#define AUGA3_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto }	// [human]: Semi and Full-Auto; the CS AUG is automatic -> default Full-Auto
static_assert( tf_trigger::IsValidDef( AUGA3_TRIGGER_MODES ), "P12r: the AUG mode table is valid" );
// P15w / P15ca.1: used only when the model cannot be read (the named set reads every length from the v_ model): shoot and shoot_empty are 32 frames at 35 fps on the AUG A3 model
#define AUGA3_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 32, 35.0f )	// shoot
#define AUGA3_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 32, 35.0f )	// shoot_empty

// P15w: the AUG A3 runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in the human's right-handed v_ model. The index enum of the AUG A2 model (idle, reload, draw, shoot1-3) is gone.
// P15ca.1: the model plays weapons/aug-a3/aug_draw, aug_boltpull, aug_boltslap, aug_clipout, aug_clipin and aug_cliptap .wav from baked paths.
#define AUGA3_NAMED_ANIMS	true
#define AUGA3_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index
// P11h / P15w: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes). A bullpup ejects next to the cheek (attachment 1 of
// the right-handed v_ model); the AUG A2 / A1 values (up -8, forward 4, right 6), checked by eye on the AUG A3 model (P15ca.1)
#define AUGA3_SHELL_UP		-8.0f
#define AUGA3_SHELL_FORWARD	4.0f
#define AUGA3_SHELL_RIGHT	6.0f

namespace auga3
{
// [RGD] wpn_aug.cpp:173-188 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): the same numbers as the FAMAS, kept as the AUG's own
// constants so tuning one rifle never changes the other
constexpr tf_recoil::CsKickParams kKickMove = { 1.0f, 0.45f, 0.275f, 0.05f, 4.0f, 2.5f, 7 };	// speed2D > 0
constexpr tf_recoil::CsKickParams kKickAir = { 1.25f, 0.45f, 0.22f, 0.18f, 5.5f, 4.0f, 5 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.575f, 0.325f, 0.2f, 0.011f, 3.25f, 2.0f, 8 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.625f, 0.375f, 0.25f, 0.0125f, 3.5f, 2.25f, 8 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );	// CS order: moving, air, ducking, standing
inline float CycleTime( bool zoomed ) { return zoomed ? AUGA3_CYCLE_TIME_ZOOM : AUGA3_CYCLE_TIME; }	// [RGD] wpn_aug.cpp:90
// P15x [human Q-X1 A]: with a picked RPM the shot gap is 60 / RPM, zoomed or not; without one (rpm 0) the CS cycle applies
inline float ShotCycle( bool zoomed, int rpm ) { return tf_rate_of_fire::ShotInterval( rpm, CycleTime( zoomed )); }
}

class CAugA3WeaponContext : public CScopedWeaponContext
{
public:
	CAugA3WeaponContext() = delete;
	CAugA3WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CAugA3WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AWP and the FAMAS)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return AUGA3_P_MODEL; }	// P13m
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15w: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return AUGA3_WEIGHT_KG; }	// P14c: the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override;	// the scope resume (iuser3) + the kick direction (fuser2)
	void ReadNetExtra( const WeaponNetExtra &in ) override;

	uint16_t m_usFireAugA3;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CAugA3WeaponContext> {
	static constexpr int32_t value = WEAPON_AUGA3;
};
