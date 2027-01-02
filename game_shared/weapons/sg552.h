/*
sg552.h - Tactical Force P15q: the SG 552 weapon context (CS 1.6 SG 552 handling without the scope; Semi and Full-Auto)
Primary slot (key 1, position 12), 30 round magazine of 5.56 NATO (the FAMAS / AUG tf_ammo type) plus a chambered round (a tactical reload gives 30 + 1),
no secondary fire: the human's model has no scope, so there is no zoom. Semi, Full-Auto and 3-round Burst (T), born in Full-Auto. Not suppressed: bright flash, tracer.
It is the weapon of the armoury's CS item 5 (SG 552). It runs on the named 11-animation set (P15p) with the human's right-handed models.
Values: [RGD] ReGameDLL_CS wpn_sg552.cpp / weapons.h / weapontype.h (the CS SG 552, unzoomed); [human] marks Tactical Force decisions (2026-12-04:
"SG552 is similar to Counter strike, but it does not have scope, so there is no Zoom function, it has bullet in chamber support too").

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

#define WEAPON_SG552		33	// the 6-bit m_iId range (the C4 is 32); the back weapon id is 6 bits since this weapon (tf_weapon_pose::kIdBits)
#define SG552_CODE		"sg-552"	// [human] 2026-12-04: the asset code, models/weapons/sg-552/{v,p}_sg-552.mdl
#define SG552_P_MODEL		TF_WEAPON_MODEL( SG552_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground)
#define SG552_HOLD_EXT		"ak47"	// the third-person hold extension of every TF rifle (the Rifle class plays the "ak47" set)
#define SG552_CLASSNAME		weapon_sg552
#define SG552_MAX_CLIP		30	// [RGD] weapontype.h SG552_MAX_CLIP
#define SG552_DEFAULT_GIVE	30	// [RGD] weapontype.h SG552_DEFAULT_GIVE
#define SG552_DEFAULT_CARRY	90	// the reserve a new SG 552 brings (3 magazines of 30, as the AK-47 and the AUG; the 5.56 carry limit is 180)
#define SG552_AMMO		"556nato"	// a tf_ammo name (shared with the FAMAS G2 and the AUG A3); the carry limit comes from the ammo table
#define SG552_WEIGHT		25	// [RGD] weapontype.h SG552_WEIGHT
#define SG552_WEIGHT_KG		3.7f	// SIG SG 552 Commando 3.2 kg + a loaded 30-round magazine about 0.5 kg (speed penalty = weight x tf_speed::kPenaltyPerKg)
#define SG552_CYCLE_TIME	0.0825f	// [RGD] wpn_sg552.cpp PrimaryAttack (unzoomed; zoomed was 0.135, there is no zoom)
#define SG552_RELOAD_TIME	3.0f	// [RGD] weapons.h SG552_RELOAD_TIME (the fallback; the named set reads reload / reload_empty from the model)
#define SG552_DEPLOY_DELAY	0.75f	// [RGD] weapons.cpp DefaultDeploy (the fallback; the named set reads the draw length from the model)
#define SG552_DRY_DELAY		0.2f	// [RGD] wpn_sg552.cpp SG552Fire: next attack +0.2 s on an empty magazine
#define SG552_DAMAGE		33	// [RGD] weapons.h SG552_DAMAGE
#define SG552_RANGE_MODIFIER	0.955f	// [RGD] weapons.h SG552_RANGE_MODIFIER
#define SG552_DISTANCE		8192.0f	// [RGD] wpn_sg552.cpp FireBullets3 (penetration 2 is not modelled)
#define SG552_CHAMBER		true	// [human] 2026-12-04: a reload with a round loaded gives 30 + 1, from empty 30 (P11f flag)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define SG552_MAX_ACCURACY	85.0f
#define SG552_MIN_ACCURACY	80.0f
#define SG552_ACCURACY_DROP	2.0f
#define SG552_ACCURACY_RESTORE_TIME	0.15f
#define SG552_EJECTS_SHELLS	true
#define SG552_TRACER		true
#define SG552_BURST_DEF	tf_trigger::MakeBurst( 0.05f, 0.10f, 0.55f )	// P15q2: a 3-round burst with the FAMAS timings (CS burst: [RGD] wpn_famas.cpp:117, :213; weapons.cpp:815, :861-866)
#define SG552_TRIGGER_MODES	tf_trigger::ModeDef{ tf_trigger::kSemi | tf_trigger::kFullAuto | tf_trigger::kBurst, tf_trigger::kFullAuto, SG552_BURST_DEF }	// [human] 2026-12-04: Semi, Full-Auto and 3-round Burst, born in Full-Auto
static_assert( tf_trigger::SameBurst( SG552_BURST_DEF, tf_trigger::BurstDef{ 3, 0.05f, 0.10f, 0.55f } ), "P15au.1: the burst is unchanged: 3 rounds, 0.05 / 0.10 s gaps, 0.55 s cycle" );
static_assert( tf_trigger::IsValidDef( SG552_TRIGGER_MODES ), "P15q: the SG 552 mode table is valid" );
// sustained-fire accuracy: the defaults (CLAUDE.md: drop 1 %, min 70 %, stable 1.5 s); no override was named, so no SustainedFor row
// P15p: used only when the model cannot be read (the named set reads every length from the v_ model)
#define SG552_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 20, 30.0f )	// shoot: 0.633 s on the human's model
#define SG552_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 20, 30.0f )	// shoot_empty

// P15p: the named 11-animation set (tf_weapon_anim.h), found by name in the v_ model: idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty. The model plays weapons/sg552_boltpull, sg552_clipout and sg552_clipin from baked paths.
#define SG552_NAMED_ANIMS	true
#define SG552_LAST_SHOT_ANIM	-1	// P14i: the named set owns the last shot (shoot_empty)
// P11h: the shell leaves the ejection port at this offset from the eye (up, forward, right; world units along the view axes), tuned by eye on the right-handed model
#define SG552_SHELL_UP		-8.0f
#define SG552_SHELL_FORWARD	10.0f
#define SG552_SHELL_RIGHT	6.0f

namespace sg552
{
// [RGD] wpn_sg552.cpp KickBack( up_base, lat_base, up_mod, lat_mod, up_max, lat_max, dir_change ): moving first (speed2D > 0), then in the air, then ducking, else standing
constexpr tf_recoil::CsKickParams kKickMove = { 1.0f, 0.45f, 0.28f, 0.04f, 4.25f, 2.5f, 7 };
constexpr tf_recoil::CsKickParams kKickAir = { 1.25f, 0.45f, 0.22f, 0.18f, 6.0f, 4.0f, 5 };
constexpr tf_recoil::CsKickParams kKickDuck = { 0.6f, 0.35f, 0.2f, 0.0125f, 3.7f, 2.0f, 10 };
constexpr tf_recoil::CsKickParams kKickStand = { 0.625f, 0.375f, 0.25f, 0.0125f, 4.0f, 2.25f, 9 };
const tf_recoil::CsKickParams &KickFor( bool onGround, bool ducking, float speed2D );
}

class CSG552WeaponContext : public CBasePlayerGun
{
public:
	CSG552WeaponContext() = delete;
	CSG552WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CSG552WeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (Primary)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return SG552_P_MODEL; }
	void PrimaryAttack() override;
	void FireBurstRound() override;	// P15q2: rounds 2 and 3 of a burst (the base runs them from ItemPostFrame)
	void SecondaryAttack() override { MountedScopeSecondary(); }	// P15db.5: an ACOG zooms like the AUG A3's scope; a plain gun does nothing
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15p: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return SG552_WEIGHT_KG; }	// the speed penalty comes from the weight
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m_iKickDirection; }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_iKickDirection = in.iuser3; }

private:
	void FireRound( bool first );	// first = the round of the pull (Semi, Full-Auto, round 1 of a burst); !first = a later burst round
public:
	uint16_t m_usFireSG552;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CSG552WeaponContext> {
	static constexpr int32_t value = WEAPON_SG552;
};
