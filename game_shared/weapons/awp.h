/*
awp.h - Tactical Force P11o: the AWP weapon context (CS 1.6 AWP handling, one-level scope, .338 Lapua Magnum; P15aa: the named 11-animation set)
Primary slot (key 1), bolt action (one shot per press, 1.45 s cycle), 10 rounds plus a chambered round (a tactical reload gives 10 + 1, from empty 10; P11f flag true, P15v),
one big rifle shell 0.55 s after the shot (P11h flag true). P15dd.3 (human 2027-01-02): the AWP has NO scope of its own (the right button does nothing).
P15de.1: it takes either optic (CScopedWeaponContext through the mounted item): the ACOG zooms at FOV 55, the 8x at FOV 40. P15de.2 (human 2027-01-02): with either
optic a zoomed shot drops the zoom and it returns after the bolt, as on the old scoped Scout. Values: [RGD] ReGameDLL_CS 1f16a7f2 wpn_awp.cpp /
weapons.h / weapontype.h (cited per value).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapon_context.h"
#include "weapon_layer.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_recoil.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_scoped_weapon.h"
#include <memory>

#define WEAPON_AWP			18	// [RGD] weapontype.h WEAPON_AWP (TF reuses the CS id, as the USP 16 and the Colt 26)
#define AWP_CODE			"awp"
#define AWP_P_MODEL	TF_WEAPON_MODEL( AWP_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define AWP_HOLD_EXT	"ak47"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define AWP_CLASSNAME			weapon_awp
#define AWP_MAX_CLIP			10	// [RGD] weapontype.h AWP_MAX_CLIP
#define AWP_DEFAULT_GIVE		10	// [RGD] weapontype.h AWP_DEFAULT_GIVE
#define AWP_DEFAULT_CARRY	30	// P12m (human 2026-11-29): reserve a new AWP brings
#define AWP_AMMO		"338mag"	// a tf_ammo name; the carry limit comes from the ammo table
#define AWP_WEIGHT			30	// [RGD] weapontype.h AWP_WEIGHT
#define AWP_CYCLE_TIME			1.45f	// [RGD] wpn_awp.cpp AWPFire( ..., 1.45 )
#define AWP_RELOAD_TIME			2.9f	// OQ-W10 (CS 2.5 s); P15aa: the fallback, the named set reads reload / reload_empty from the model (2.9583 s)
#define AWP_KICK_PITCH		-8.0f	// P12g A7: degrees, negative = up (HL punchangle convention; CS AWP was -2)
#define AWP_KICK_YAW_MAX	1.5f	// P12g A7: sideways part, |yaw| <= 1.5 degrees, from the shot's seed
#define AWP_KICK_RISE		0.03f	// s to the peak (criterion 7: within 0.05 s)
#define AWP_KICK_TIME		1.40f	// s until the kick is exactly 0 (before the 1.45 s bolt end: the next shot is never offset, A9)
#define AWP_SETTLE_HOLD		AWP_CYCLE_TIME	// P12g A3: settle stays 0 for the bolt cycle
#define AWP_SETTLE_TIME		1.0f	// P12g A3: then 0 -> 1 over 1.0 s (fully settled 2.45 s after the shot)
#define AWP_STILL_SPEED		10.0f	// P12g A4: "still" up to 10 u/s (P11o scope blur and CS AWP threshold)
#define AWP_MOVE_SPEED		80.0f	/* real speeds (2026-12-05): 150 x 118 / 225 = 78.7, rounded so the 10 -> 80 span is exactly half the old 10 -> 150 */	// P12g A2/A4: moving value at the zoomed top speed (P11p)
#define AWP_UNSCOPED_ADD	0.025f	// P15dd.3 Q1 (human 2027-01-02): not zoomed = zoomed - 10 points on the accuracy scale (spread + 0.025): 75 % standing settled
// P15dd.3 Q1: accuracy (1 - spread / 0.25) zoomed with the ACOG; the settled tier and the tier right after a shot
#define AWP_ZOOM_STAND_ACC		0.85f
#define AWP_ZOOM_DUCK_ACC		0.85f
#define AWP_ZOOM_MOVE_ACC		0.72f
#define AWP_ZOOM_WORST_STAND_ACC	0.79f
#define AWP_ZOOM_WORST_DUCK_ACC		0.82f
#define AWP_ZOOM_WORST_MOVE_ACC		0.57f
#define AWP_DISTANCE			8192.0f	// [RGD] wpn_awp.cpp FireBullets3 distance
#define AWP_SHELL_DELAY			0.55f	// [RGD] wpn_awp.cpp:161 m_flEjectBrass = time + 0.55
#define AWP_DRY_DELAY			0.2f	// [RGD] wpn_awp.cpp: dry fire delays the next attack 0.2 s
#define AWP_WEIGHT_KG	6.5f	// P15dd.3 D5 (human 2027-01-02): without a scope (7.0 kg with it before); the ACOG adds its 0.45 kg (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define AWP_CHAMBER			true	// [human] 2026-12-04 (P15v): a reload with a round loaded gives 10 + 1, from empty 10 (P11f flag); replaces OQ-W10
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define AWP_MAX_ACCURACY	98.0f
#define AWP_MIN_ACCURACY	55.0f
#define AWP_ACCURACY_DROP	10.0f
#define AWP_ACCURACY_RESTORE_TIME	0.15f
#define AWP_EJECTS_SHELLS		true	// P11h flag; the shell is delayed (client event queues it)
#define AWP_TRIGGER_MODES		tf_trigger::kSemiOnly	// P12i A4: supported Semi, default Semi (a bolt action is a Semi weapon with a long shoot animation)
static_assert( tf_trigger::IsValidDef( AWP_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
// P15aa: used only when the model cannot be read (the named set reads every length from the v_ model); the human's model: shoot and shoot_empty
// 68 frames at 35 fps (1.9143 s, the bolt cycle in the animation), draw / draw_empty 32 at 30 (1.0333 s), draw_initial 71 at 30 (2.3333 s), reload 143 at 48 (2.9583 s)
#define AWP_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 68, 35.0f )	// shoot
#define AWP_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 20, 35.0f )	// shoot_empty: P15dd.3, the designer's new v_ model (20 frames at 35 fps = 0.5429 s, no bolt cycle in it)
#define AWP_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 32, 30.0f )	// draw, draw_empty
#define AWP_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 71, 30.0f )	// draw_initial

// P15aa: the AWP runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in the human's right-handed v_ model (build_awp). The index enum of the old CSO2 model
// (idle, shoot1-3, reload, draw) is gone. The model plays weapons/awp/{draw,boltback,boltforward,magout,magin}.wav from baked paths.
#define AWP_NAMED_ANIMS	true
#define AWP_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty); -1 = the registry names no index

namespace awp
{
// pure (P14c): the speed penalty = the weight penalty, plus the zoomed rule (P15dd.2, 0.85 x) while zoomed (the ACOG AWP; the Default AWP never zooms)
inline float SpeedPenaltyFor( bool zoomed ) { const float wp = tf_speed::PenaltyFromWeight( AWP_WEIGHT_KG ); return wp + ( zoomed ? tf_speed::ZoomPenalty( wp ) : 0.0f ); }
constexpr tf_recoil::KickDef kKick = { AWP_KICK_PITCH, AWP_KICK_YAW_MAX, AWP_KICK_RISE, AWP_KICK_TIME };
static_assert( AWP_KICK_TIME < AWP_CYCLE_TIME, "P12g A9: the kick is over before the next shot is possible" );
}

class CAWPWeaponContext : public CScopedWeaponContext
{
public:
	CAWPWeaponContext() = delete;
	CAWPWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CAWPWeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the USP and the Colt, which use 2 for HUD slot 1)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return AWP_P_MODEL; }	// P13m
	void Holster() override;
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	void ItemPostFrameBegin() override;		// UpdateKick(), then the shared zoom resume (the 8x, P15de.1)
	void WriteNetExtra( WeaponNetExtra &out ) const override;	// the resume (iuser3) + the kick (fuser2 = yaw, fuser3 = pitch)
	void ReadNetExtra( const WeaponNetExtra &in ) override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15aa: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return AWP_WEIGHT_KG; }	// P14c

	uint16_t m_usFireAWP;
	tf_recoil::Kick m_kick;			// P12g: the running kick (networked: fuser3 = pitch, fuser2 = yaw); { 0, 0 } = none
private:
	void UpdateKick();			// P12g: writes the view punch from the curve while a kick runs (both sides)
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CAWPWeaponContext> {
	static constexpr int32_t value = WEAPON_AWP;
};
