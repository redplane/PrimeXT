/*
mp5.h - Tactical Force P15au.2: the MP5 weapon context (CS 1.6 MP5 Navy handling; Full-Auto and a 2-round Burst)
Primary slot (key 1, position 16), 30 round magazine of 9 mm (the Glock 18 tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1), no secondary fire.
Semi, Full-Auto and 2-round Burst (T), born in Full-Auto. Not suppressed (unlike the MP7): bright flash, tracer. It is the weapon of the armoury's CS item 0 (MP5 Navy).
It runs on the named 11-animation set (P15p) with the human's right-handed models (build_mp5). The class is weapon_mp5navy (weapon_mp5 is Half-Life's tombstoned MP5).
Values: [RGD] = ReGameDLL_CS wpn_mp5navy.cpp / weapons.h / weapontype.h (the same numbers the MP7 carries); [human] marks Tactical Force decisions (2026-12-10:
"MP5 the same as Counter-Strike, 2-round Burst and Full-Auto only; the burst rounds is a property of the gun, default 3, the MP5 sets 2").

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

#define WEAPON_MP5NAVY		39	// the next free id of the 6-bit m_iId range after the knife's 38 (59-63 are test-build dev weapons)
#define MP5_CODE		"mp5-navy"	// [human] 2026-12-10: the asset code (class weapon_mp5navy = weapon_ + code without hyphens): models/weapons/mp5-navy/{v,p}_mp5-navy.mdl; the skins folder is build_mp5
#define MP5_P_MODEL		TF_WEAPON_MODEL( MP5_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, armoury)
#define MP5_HOLD_EXT		"mp5"	// the third-person hold extension of the CS MP5 Navy / the MP7
#define MP5_CLASSNAME		weapon_mp5navy
#define MP5_MAX_CLIP		30	// [RGD] weapontype.h MP5NAVY_MAX_CLIP
#define MP5_DEFAULT_GIVE	30	// [RGD] weapontype.h MP5NAVY_DEFAULT_GIVE
#define MP5_DEFAULT_CARRY	90	// the reserve a new MP5 brings (3 magazines of 30, as the MP7; the 9 mm carry limit is 90, shared with the Glock 18)
#define MP5_AMMO		"9mm"	// a tf_ammo name; the carry limit comes from the ammo table
#define MP5_WEIGHT		25	// [RGD] weapontype.h MP5NAVY_WEIGHT
#define MP5_WEIGHT_KG		3.4f	// HK MP5N about 2.9 kg + a loaded 30-round magazine about 0.5 kg (speed penalty = weight x tf_speed::kPenaltyPerKg, real units)
#define MP5_CYCLE_TIME		0.075f	// [RGD] wpn_mp5navy.cpp:72,76 (Full-Auto)
#define MP5_RELOAD_TIME		2.63f	// [RGD] weapons.h MP5N_RELOAD_TIME (the NPC / third-person fallback; the named set reads reload / reload_empty from the model)
#define MP5_DRY_DELAY		0.2f	// CS dry-fire delay
#define MP5_DAMAGE		26.0f	// [RGD] weapons.h:596 MP5N_DAMAGE
#define MP5_RANGE_MODIFIER	0.84f	// [RGD] weapons.h:597 MP5N_RANGE_MODIFER
#define MP5_DISTANCE		8192.0f	// [RGD] wpn_mp5navy.cpp:123 (penetration is not modelled)
#define MP5_CHAMBER		true	// P11f flag: a reload with a round loaded gives 30 + 1, from empty 30
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define MP5_MAX_ACCURACY	93.0f
#define MP5_MIN_ACCURACY	76.0f
#define MP5_ACCURACY_DROP	3.0f
#define MP5_ACCURACY_RESTORE_TIME	0.15f
#define MP5_EJECTS_SHELLS	true
#define MP5_TRACER		true
#define MP5_BURST_ROUNDS	2	// [human] 2026-12-10: a 2-round burst (CBasePlayerGun::BurstRounds; the default is 3)
#define MP5_BURST_DEF		tf_trigger::MakeBurst( MP5_CYCLE_TIME, MP5_CYCLE_TIME, 0.55f, MP5_BURST_ROUNDS )	// 2nd round 0.075 s after the 1st; laterGap unused with 2 rounds; the next pull 0.55 s after the 1st round
#define MP5_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto | tf_trigger::kBurst, tf_trigger::kFullAuto, MP5_BURST_DEF }	// [human] 2026-12-10: Semi, Full-Auto and a 2-round Burst, born in Full-Auto; T cycles Semi -> Full-Auto -> Burst -> Semi (the FAMAS order)
static_assert( tf_trigger::IsValidDef( MP5_TRIGGER_MODES ), "P15au.2: the MP5 mode table is valid" );
static_assert( tf_trigger::BurstRoundsOf( MP5_TRIGGER_MODES ) == 2, "P15au.2: the MP5 fires 2 rounds per burst" );
// sustained-fire accuracy: the defaults (CLAUDE.md: drop 1 % per round, min 70 %, stable 1.5 s); no override was named, so no SustainedFor row
// used only when the model cannot be read (the named set reads every length from the v_ model); frame counts and fps of the human's v_mp5.qc
#define MP5_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 15, 30.0f )	// shoot, shoot_empty: 0.467 s
#define MP5_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 18, 30.0f )	// draw, draw_empty: 0.567 s
#define MP5_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 82, 37.0f )	// draw_initial (with the charging handle pull): 2.189 s
#define MP5_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 71, 40.0f )	// reload: 1.75 s
#define MP5_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 88, 40.0f )	// reload_empty: 2.175 s
#define MP5_HOLSTER_ANIM_TIME		tf_shoot_anim::FrameLength( 14, 30.0f )	// holster, holster_empty: 0.433 s

// the named 11-animation set (tf_weapon_anim.h), found by name in the v_ model: idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty. The model plays weapons/mp5/mp5_<role>.wav from baked paths (the folder weapons/mp5/ is NOT the asset folder weapons/mp5-navy/: the human's compiled v_ model asks for it) (installed by the MP5 block of import-dev-assets).
#define MP5_NAMED_ANIMS		true
#define MP5_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)
// P11h: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), tuned by eye on the right-handed model
#define MP5_SHELL_UP		-8.0f
#define MP5_SHELL_FORWARD	10.0f
#define MP5_SHELL_RIGHT		6.0f

namespace mp5
{
// [RGD] wpn_mp5navy.cpp:149-162 KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): in the air, else moving, else ducking, else standing
constexpr tf_recoil::CsKickParams kKickAir = { 0.9f, 0.475f, 0.35f, 0.0425f, 5.0f, 3.0f, 6 };
constexpr tf_recoil::CsKickParams kKickMove = { 0.5f, 0.275f, 0.2f, 0.03f, 3.0f, 2.0f, 10 };	// speed2D > 0
constexpr tf_recoil::CsKickParams kKickDuck = { 0.225f, 0.15f, 0.1f, 0.015f, 2.0f, 1.0f, 10 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.25f, 0.175f, 0.125f, 0.02f, 2.25f, 1.25f, 10 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CMP5WeaponContext : public CBasePlayerGun
{
public:
	CMP5WeaponContext() = delete;
	CMP5WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CMP5WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return MP5_P_MODEL; }
	void PrimaryAttack() override;
	void FireBurstRound() override;	// round 2 of a burst (the base runs it from ItemPostFrame)
	void SecondaryAttack() override { MountedScopeSecondary(); }	// P15db.5: an ACOG zooms like the AUG A3's scope; a plain gun does nothing
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return MP5_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

private:
	void FireRound( bool first );	// first = the round of the pull (Full-Auto, round 1 of a burst); !first = a later burst round
public:
	uint16_t m_usFireMP5;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CMP5WeaponContext> {
	static constexpr int32_t value = WEAPON_MP5NAVY;
};
