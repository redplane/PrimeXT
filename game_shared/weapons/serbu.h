/*
serbu.h - Tactical Force P15ca.9: the Serbu Super-Shorty weapon context (a 3-shell pump shotgun, Secondary slot, key 2)
Human 2026-12-18: "a secondary weapon, 3 rounds. The back pack ammo will be the same as m3. It has 5 points in the loadout. Damage will be the same as m3."
Damage, pellets, distance, cone, kick and cycle are the M3's (m3.h); 3 shells, no chambered round (the fourth tube-fed exception); 12-gauge ammo shared with the
M3 and XM1014; the 14-animation shotgun set from the human's v_ model (asset code serbu-shorty, class weapon_serbu).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/m3.h"	// the values it shares with the M3 (damage, ammo, cone, cycle) and the iuser3 packing
#include <memory>

#define WEAPON_SERBU			47	// the next free id after the Beretta M9's 46
#define SERBU_CODE			"serbu-shorty"	// models/weapons/serbu-shorty/{v,p}_serbu-shorty.mdl; class weapon_serbu (the aug-a3 / weapon_aug precedent)
#define SERBU_CLASSNAME			weapon_serbu
#define SERBU_V_MODEL			TF_WEAPON_MODEL( SERBU_CODE, "v" )
#define SERBU_P_MODEL			TF_WEAPON_MODEL( SERBU_CODE, "p" )	// the one source of the p_ model (also the world model)
#define SERBU_HOLD_EXT			"shotgun"
#define SERBU_MAX_CLIP			3	// [human] 2026-12-18
#define SERBU_DEFAULT_GIVE		3
#define SERBU_DEFAULT_CARRY		M3_DEFAULT_CARRY	// [human] the back pack ammo is the M3's: 32 when new; 64 (the 12gauge limit) at a loadout spawn
#define SERBU_AMMO			M3_AMMO	// "12gauge"
#define SERBU_WEIGHT			5	// every Secondary
#define SERBU_WEIGHT_KG			2.2f	// P14c: Serbu Super-Shorty about 2.0 kg + 3 shells (speed penalty = weight x tf_speed::kPenaltyPerKg)
// damage: the M3's (BULLET_PLAYER_12GAUGE), 38 per pellet to 8 m since P15dg.5
#define SERBU_PELLETS			M3_PELLETS	// [human] damage and pellets the same as the M3
#define SERBU_DISTANCE			M3_DISTANCE
#define SERBU_CONE			M3_CONE
#define SERBU_CYCLE_TIME		M3_CYCLE_TIME
#define SERBU_DRY_DELAY			M3_DRY_DELAY
#define SERBU_SHELL_DELAY		tf_shoot_anim::FrameLength( 17, 29.0f )	// 0.552 s: the pump of the model's shoot (frame 16, 29 fps)
#define SERBU_PUNCH_MIN			M3_PUNCH_MIN
#define SERBU_PUNCH_MAX			M3_PUNCH_MAX
#define SERBU_PUNCH_AIR_MIN		M3_PUNCH_AIR_MIN
#define SERBU_PUNCH_AIR_MAX		M3_PUNCH_AIR_MAX
#define SERBU_XHAIR_REST_RANGE		M3_XHAIR_REST_RANGE
#define SERBU_XHAIR_SHOT_RANGE		M3_XHAIR_SHOT_RANGE
#define SERBU_XHAIR_ANCHOR_GAP		M3_XHAIR_ANCHOR_GAP
#define SERBU_XHAIR_MAX_GAP		M3_XHAIR_MAX_GAP
#define SERBU_CHAMBER			false	// [human] 2026-12-18: a tube-fed exception to the chamber rule (M3, XM1014, Colt Python, Serbu)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define SERBU_MAX_ACCURACY	95.0f
#define SERBU_MIN_ACCURACY	85.0f
#define SERBU_ACCURACY_DROP	3.0f
#define SERBU_ACCURACY_RESTORE_TIME	0.15f
#define SERBU_EJECTS_SHELLS		true	// at the pump (SERBU_SHELL_DELAY)
#define SERBU_TRIGGER_MODES		tf_trigger::kSemiOnly
static_assert( tf_trigger::IsValidDef( SERBU_TRIGGER_MODES ), "P15ca.9: the default mode is in the supported mask" );
#define SERBU_NAMED_ANIMS		false
#define SERBU_SHOTGUN_ANIMS		true
// fallbacks = v_serbu-shorty.qc (frames, fps), used only when the model cannot be read
#define SERBU_DRAW_ANIM_TIME			tf_shoot_anim::FrameLength( 31, 35.0f )	// 0.8571, also draw_empty
#define SERBU_DRAW_INITIAL_ANIM_TIME		tf_shoot_anim::FrameLength( 41, 35.0f )	// 1.1429
#define SERBU_SHOOT_ANIM_TIME			tf_shoot_anim::FrameLength( 36, 29.0f )	// 1.2069
#define SERBU_SHOOT_EMPTY_ANIM_TIME		tf_shoot_anim::FrameLength( 23, 29.0f )	// 0.7586
#define SERBU_HOLSTER_ANIM_TIME			tf_shoot_anim::FrameLength( 14, 30.0f )	// 0.4333, also holster_empty
#define SERBU_START_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 21, 33.0f )	// 0.6061
#define SERBU_START_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 44, 33.0f )	// 1.3030
#define SERBU_INSERT_ANIM_TIME			tf_shoot_anim::FrameLength( 18, 34.0f )	// 0.5
#define SERBU_END_RELOAD_ANIM_TIME		tf_shoot_anim::FrameLength( 19, 30.0f )	// 0.6
#define SERBU_END_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 26, 30.0f )	// 0.8333
#define SERBU_LAST_SHOT_ANIM			-1	// none: shoot_empty is a named role

namespace serbu
{
// the M3 rule (P15ai Q-S1): a pull during start_reload / start_reload_empty is remembered and the start animation finishes
constexpr tf_shotgun_reload::Rules kReloadRules = { true };
}

class CSerbuWeaponContext : public CBasePlayerGun
{
public:
	CSerbuWeaponContext() = delete;
	CSerbuWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CSerbuWeaponContext() = default;

	int iItemSlot() override { return 2; }	// Secondary: server item-list index = HUD slot + 1
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return SERBU_P_MODEL; }
	void Holster() override;
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	void ItemPostFrameBegin() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;
	float FallbackShotgunAnimLength( tf_weapon_anim::ShotgunRole r ) const override;
	void OnHolsterStart() override;
	const char *EmptySound() const override;
	float WeightKg() const override { return SERBU_WEIGHT_KG; }
	void WriteNetExtra( WeaponNetExtra &out ) const override { out.iuser3 = m3::PackNetExtra( m_fReloadInterrupt, m_fReloadFromEmpty ); }
	void ReadNetExtra( const WeaponNetExtra &in ) override { m_fReloadInterrupt = m3::InterruptOf( in.iuser3 ); m_fReloadFromEmpty = m3::FromEmptyOf( in.iuser3 ); }
	tf_shotgun_reload::Timing ReloadTiming();

	int m_fReloadInterrupt;
	int m_fReloadFromEmpty;
	uint16_t m_usFireSerbu;

private:
	void ApplyReload( const tf_shotgun_reload::Out &out, int fromPhase, bool interrupted );
	void ReloadLog( int from, int to, bool interrupted ) const;
	void EndReload( const char *reason );
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CSerbuWeaponContext> {
	static constexpr int32_t value = WEAPON_SERBU;
};
