/*
m4a1.h - Tactical Force P15ao: the M4A1 weapon context (CS 1.6 M4A1 handling, unsilenced, no silencer; Semi and Full-Auto)
Primary slot (key 1, position 14), 30 round magazine of 5.56 NATO (the FAMAS / AUG / SG 552 tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1),
no secondary fire: the human's model has no silencer, so there is no attach / detach. Semi and Full-Auto (T), born in Full-Auto. Not suppressed: bright flash, tracer.
It is the weapon of the armoury's CS item 6 (M4A1). It runs on the named 11-animation set (P15p) with the human's right-handed models.
Values: [RGD] ReGameDLL_CS wpn_m4a1.cpp / weapons.h / weapontype.h (the CS M4A1, unsilenced); [human] marks Tactical Force decisions (2026-12-08: asset code "m4a1").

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

#define WEAPON_M4A1		36	// the 6-bit m_iId range (C4 32, SG 552 33, M61 34, Flashbang 35); 60-63 are the test-build dev weapons
#define M4A1_CODE		"m4a1"	// [human] 2026-12-08: the asset code, models/weapons/m4a1/{v,p}_m4a1.mdl
#define M4A1_P_MODEL		TF_WEAPON_MODEL( M4A1_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, armoury, ground)
#define M4A1_HOLD_EXT		"ak47"	// the third-person hold extension of every TF rifle (the Rifle class plays the "ak47" set)
#define M4A1_CLASSNAME		weapon_m4a1
#define M4A1_MAX_CLIP		30	// [RGD] weapontype.h M4A1_MAX_CLIP
#define M4A1_DEFAULT_GIVE	30	// [RGD] weapontype.h M4A1_DEFAULT_GIVE
#define M4A1_DEFAULT_CARRY	90	// the reserve a new M4A1 brings (3 magazines of 30, as the SG 552 and the AK-47; the 5.56 carry limit is 180)
#define M4A1_AMMO		"556nato"	// a tf_ammo name (shared with the FAMAS G2, the AUG A3, the AR-10 and the SG 552); the carry limit comes from the ammo table
#define M4A1_WEIGHT		25	// [RGD] weapontype.h M4A1_WEIGHT
#define M4A1_WEIGHT_KG		3.4f	// Colt M4A1 2.88 kg + a loaded 30-round magazine about 0.5 kg (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define M4A1_CYCLE_TIME		0.0875f	// [RGD] wpn_m4a1.cpp PrimaryAttack (686 RPM); no rate-of-fire range was named
#define M4A1_RELOAD_TIME	3.05f	// [RGD] weapons.h M4A1_RELOAD_TIME (the fallback; the named set reads reload / reload_empty from the model)
#define M4A1_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp DefaultDeploy (the fallback; the named set reads the draw length from the model)
#define M4A1_DRY_DELAY		0.2f	// [RGD] wpn_m4a1.cpp M4A1Fire: next attack +0.2 s on an empty magazine
#define M4A1_DAMAGE		32	// [RGD] weapons.h M4A1_DAMAGE (unsilenced; the model has no silencer)
#define M4A1_RANGE_MODIFIER	0.97f	// [RGD] weapons.h M4A1_RANGE_MODIFIER (unsilenced)
#define M4A1_DISTANCE		8192.0f	// [RGD] wpn_m4a1.cpp FireBullets3 (penetration 2 is not modelled)
#define M4A1_CHAMBER		true	// [human] 2026-12-04: a reload with a round loaded gives 30 + 1, from empty 30 (P11f flag)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define M4A1_MAX_ACCURACY	90.0f
#define M4A1_MIN_ACCURACY	80.0f
#define M4A1_ACCURACY_DROP	2.0f
#define M4A1_ACCURACY_RESTORE_TIME	0.15f
#define M4A1_EJECTS_SHELLS	true
#define M4A1_TRACER		true
#define M4A1_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto, tf_trigger::kFullAuto, tf_trigger::BurstDef{} }	// Semi and Full-Auto, born in Full-Auto (as the AK-47 / MAC-10)
static_assert( tf_trigger::IsValidDef( M4A1_TRIGGER_MODES ), "P15ao: the M4A1 mode table is valid" );
// sustained-fire accuracy: the defaults (CLAUDE.md: drop 1 %, min 70 %, stable 1.5 s); no override was named, so no SustainedFor row
// P15p: used only when the model cannot be read (the named set reads every length from the v_ model)
#define M4A1_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 22, 35.0f )	// shoot: 0.6 s on the human's model
#define M4A1_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 22, 35.0f )	// shoot_empty

// P15p: the named 11-animation set (tf_weapon_anim.h), found by name in the v_ model: idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty. The model plays weapons/m4a1/m4a1_Deploy, _Boltpull, _Clipout, _Magtap, _Clipin and _Boltforward from baked paths.
#define M4A1_NAMED_ANIMS	true
#define M4A1_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)
// P11h: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), tuned by eye on the right-handed model
#define M4A1_SHELL_UP		-8.0f
#define M4A1_SHELL_FORWARD	10.0f
#define M4A1_SHELL_RIGHT	6.0f

namespace m4a1
{
// [RGD] wpn_m4a1.cpp KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): moving first (speed2D > 0), then in the air, then ducking, else standing
constexpr tf_recoil::CsKickParams kKickMove = { 1.0f, 0.45f, 0.28f, 0.045f, 3.75f, 3.0f, 7 };
constexpr tf_recoil::CsKickParams kKickAir = { 1.2f, 0.5f, 0.23f, 0.15f, 5.5f, 3.5f, 6 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.6f, 0.3f, 0.2f, 0.0125f, 3.25f, 2.0f, 7 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.65f, 0.35f, 0.25f, 0.015f, 3.5f, 2.25f, 7 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CM4A1WeaponContext : public CBasePlayerGun
{
public:
	CM4A1WeaponContext() = delete;
	CM4A1WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CM4A1WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return M4A1_P_MODEL; }
	void PrimaryAttack() override;
	void SecondaryAttack() override { MountedScopeSecondary(); }	// P15db.5: an ACOG zooms like the AUG A3's scope; a plain gun does nothing
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15p: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return M4A1_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

public:
	uint16_t m_usFireM4A1;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CM4A1WeaponContext> {
	static constexpr int32_t value = WEAPON_M4A1;
};
