/*
scout.h - Tactical Force P15ap: the Steyr Scout weapon context (CS 1.6 Scout handling, one-level scope, 7.62 NATO; the named 11-animation set)
Primary slot (key 1), bolt action (one shot per press, 1.25 s cycle), 10 rounds plus a chambered round (a tactical reload gives 10 + 1, from empty 10; P11f flag true),
one 7.62 shell 0.56 s after the shot, none on the round that empties the magazine (the human's shoot_empty has no bolt cycle). P15de.1 (human 2027-01-02): the Scout
has NO scope of its own (the designer took it off the models: it is the 8x attachment); a bare Scout cannot zoom (the right button does nothing). With the 8x it zooms
exactly as before (FOV 40; a shot drops the zoom and it returns after the bolt); with the ACOG at FOV 55 (P15de.2: a shot drops that zoom too and it returns after the bolt). Accuracy: the AWP's old sniper
tiers (human, 2026-12-09: "similar to AWP"), scoped while zoomed with either optic, unscoped otherwise.
Values: [RGD] ReGameDLL_CS 6433fac2 wpn_scout.cpp / weapons.h / weapontype.h (cited per value).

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

#define WEAPON_SCOUT			37	// the 6-bit m_iId range (C4 32, SG 552 33, M61 34, Flashbang 35, M4A1 36); 60-63 are the test-build dev weapons
#define SCOUT_CODE			"scout"	// models/weapons/scout/{v,p}_scout.mdl (the human's skins folder build_scout)
#define SCOUT_P_MODEL			TF_WEAPON_MODEL( SCOUT_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, armoury, ground)
#define SCOUT_HOLD_EXT			"ak47"	// the third-person hold extension of every TF rifle-class weapon
#define SCOUT_CLASSNAME			weapon_scout
#define SCOUT_MAX_CLIP			10	// [RGD] weapontype.h:192
#define SCOUT_DEFAULT_GIVE		10	// [RGD] weapontype.h:159
#define SCOUT_DEFAULT_CARRY		30	// the P12m pattern (AWP, Dragunov): 3 magazines of 10 (7.62 NATO carry limit 90)
#define SCOUT_AMMO			"762nato"	// the existing tf_ammo row (Dragunov); [RGD] wpn_scout.cpp:43 762Nato
#define SCOUT_WEIGHT			30	// [RGD] weapontype.h:220
#define SCOUT_WEIGHT_KG			3.3f	// P15de.1 Q4 (human 2027-01-02): Steyr Scout ~3.0 kg + a loaded 10-round magazine ~0.3 kg, no scope (the 8x adds its 0.3 kg: 3.6 kg as before)
#define SCOUT_CYCLE_TIME		1.25f	// [RGD] wpn_scout.cpp:98-110 (48 RPM); no rate-of-fire range
#define SCOUT_RELOAD_TIME		2.0f	// [RGD] weapons.h:1619 (fallback only; the named set reads reload / reload_empty from the model)
#define SCOUT_DRY_DELAY			0.2f	// [RGD] wpn_scout.cpp:137
#define SCOUT_DAMAGE			75	// [RGD] weapons.h:1617
#define SCOUT_RANGE_MODIFIER		0.98f	// [RGD] weapons.h:1618
#define SCOUT_DISTANCE			8192.0f	// [RGD] wpn_scout.cpp:165 (penetration 3 is not modelled)
#define SCOUT_ZOOM_FOV			40	// the 8x's single level (P15de.1: the 8x item row in tf_scope) ([RGD] wpn_scout.cpp:74; CS's second level 15 is dropped, as for the AWP)
#define SCOUT_UNSCOPED_ADD		0.08f	// human 2026-12-09: accuracy like the AWP, so the AWP's unscoped add ([RGD] wpn_awp.cpp:133-137)
#define SCOUT_STILL_SPEED		10.0f	// the sniper blend (AWP / AR-10 / Dragunov), fixed, not scaled
#define SCOUT_MOVE_SPEED		80.0f
#define SCOUT_SETTLE_HOLD		SCOUT_CYCLE_TIME	// like the AWP (P12g A3): settle stays 0 for the bolt cycle
#define SCOUT_SETTLE_TIME		1.0f	// then 0 -> 1 over 1.0 s
#define SCOUT_SUSTAINED_MIN		70.0f	// sniper rule: explicit
#define SCOUT_SUSTAINED_DROP		1.0f
#define SCOUT_SUSTAINED_STABLE_TIME	1.5f
#define SCOUT_KICK_PITCH		-8.0f	// the AWP's P12g values (CS gives both -2)
#define SCOUT_KICK_YAW_MAX		1.5f
#define SCOUT_KICK_RISE			0.03f
#define SCOUT_KICK_TIME			1.20f	// before the 1.25 s bolt end
#define SCOUT_SHELL_DELAY		0.56f	// [RGD] wpn_scout.cpp:153
#define SCOUT_CHAMBER			true	// CLAUDE.md (2026-12-04): 10 + 1 after a reload with a round loaded, 10 from empty (P11f)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define SCOUT_MAX_ACCURACY	98.0f
#define SCOUT_MIN_ACCURACY	55.0f
#define SCOUT_ACCURACY_DROP	8.0f
#define SCOUT_ACCURACY_RESTORE_TIME	0.15f
#define SCOUT_EJECTS_SHELLS		true	// P11h; delayed, and none on the last round
#define SCOUT_TRIGGER_MODES		tf_trigger::kSemiOnly	// a bolt action is a Semi weapon (the AWP)
static_assert( tf_trigger::IsValidDef( SCOUT_TRIGGER_MODES ), "P15ap: the Scout mode table is valid" );
// fallbacks, used only when the model cannot be read (frames @ fps of the human's v_scout.mdl, 2026-12-09)
#define SCOUT_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 31, 25.0f )	// draw, draw_empty 1.2 s
#define SCOUT_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 41, 30.0f )	// 1.333 s
#define SCOUT_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 49, 36.0f )	// 1.333 s (bolt cycle inside)
#define SCOUT_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 17, 36.0f )	// 0.444 s (no bolt)
#define SCOUT_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 39, 33.0f )	// 1.152 s
#define SCOUT_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 67, 33.0f )	// 2.0 s
#define SCOUT_NAMED_ANIMS		true
#define SCOUT_LAST_SHOT_ANIM		-1	// P14i: the named set owns the last shot (shoot_empty)

namespace scout
{
inline float SpeedPenaltyFor( bool zoomed ) { const float wp = tf_speed::PenaltyFromWeight( SCOUT_WEIGHT_KG ); return wp + ( zoomed ? tf_speed::ZoomPenalty( wp ) : 0.0f ); }
constexpr tf_recoil::KickDef kKick = { SCOUT_KICK_PITCH, SCOUT_KICK_YAW_MAX, SCOUT_KICK_RISE, SCOUT_KICK_TIME };
static_assert( SCOUT_KICK_TIME < SCOUT_CYCLE_TIME, "P15ap: the kick is over before the next shot is possible" );
// the human's shoot_empty has no bolt cycle, so the case of the round that empties the magazine stays in the chamber: no shell then
constexpr bool QueuesShell( bool lastRound ) { return !lastRound; }
}

class CScoutWeaponContext : public CScopedWeaponContext
{
public:
	CScoutWeaponContext() = delete;
	CScoutWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CScoutWeaponContext() = default;

	int iItemSlot() override { return 1; }
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return SCOUT_P_MODEL; }
	void Holster() override;
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	void ItemPostFrameBegin() override;		// UpdateKick(), then the shared zoom resume
	void WriteNetExtra( WeaponNetExtra &out ) const override;	// resume (iuser3) + the kick (fuser2 = yaw, fuser3 = pitch)
	void ReadNetExtra( const WeaponNetExtra &in ) override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return SCOUT_WEIGHT_KG; }

	uint16_t m_usFireScout;
	tf_recoil::Kick m_kick;			// the running kick (networked: fuser3 = pitch, fuser2 = yaw); { 0, 0 } = none
private:
	void UpdateKick();			// writes the view punch from the curve while a kick runs (both sides)
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CScoutWeaponContext> {
	static constexpr int32_t value = WEAPON_SCOUT;
};
