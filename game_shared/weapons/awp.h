/*
awp.h - Tactical Force P11o: the AWP weapon context (CS 1.6 AWP handling, one-level scope, .338 Lapua Magnum)
Primary slot (key 1), bolt action (one shot per press, 1.45 s cycle), 10 rounds, no chambered round (P11f flag false),
one big rifle shell 0.55 s after the shot (P11h flag true). The secondary attack toggles ONE zoom level (FOV 40).
A scoped shot drops the zoom and it returns after the bolt. Values: [RGD] ReGameDLL_CS 1f16a7f2 wpn_awp.cpp /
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
#include <memory>

#define WEAPON_AWP			18	// [RGD] weapontype.h WEAPON_AWP (TF reuses the CS id, as the USP 16 and the Colt 26)
#define AWP_CODE			"awp"
#define AWP_CLASSNAME			weapon_awp
#define AWP_MAX_CLIP			10	// [RGD] weapontype.h AWP_MAX_CLIP
#define AWP_DEFAULT_GIVE		10	// [RGD] weapontype.h AWP_DEFAULT_GIVE
#define AWP_DEFAULT_MAGAZINES	3	// human 2026-11-29 (D2): the AWP brings 3 magazines
#define AWP_AMMO		"338mag"	// a tf_ammo name; the carry limit comes from the ammo table
#define AWP_WEIGHT			30	// [RGD] weapontype.h AWP_WEIGHT
#define AWP_CYCLE_TIME			1.45f	// [RGD] wpn_awp.cpp AWPFire( ..., 1.45 )
#define AWP_RELOAD_TIME			2.9f	// the reload animation is 2.96 s (CS 2.5 s), OQ-W10
#define AWP_DEPLOY_DELAY		1.45f	// [RGD] wpn_awp.cpp Deploy: next primary attack
#define AWP_DEPLOY_SECONDARY		1.0f	// [RGD] wpn_awp.cpp Deploy: next secondary attack
#define AWP_KICK_PITCH		-8.0f	// P12g A7: degrees, negative = up (HL punchangle convention; CS AWP was -2)
#define AWP_KICK_YAW_MAX	1.5f	// P12g A7: sideways part, |yaw| <= 1.5 degrees, from the shot's seed
#define AWP_KICK_RISE		0.03f	// s to the peak (criterion 7: within 0.05 s)
#define AWP_KICK_TIME		1.40f	// s until the kick is exactly 0 (before the 1.45 s bolt end: the next shot is never offset, A9)
#define AWP_SETTLE_HOLD		AWP_CYCLE_TIME	// P12g A3: settle stays 0 for the bolt cycle
#define AWP_SETTLE_TIME		1.0f	// P12g A3: then 0 -> 1 over 1.0 s (fully settled 2.45 s after the shot)
#define AWP_STILL_SPEED		10.0f	// P12g A4: "still" up to 10 u/s (P11o scope blur and CS AWP threshold)
#define AWP_MOVE_SPEED		150.0f	// P12g A2/A4: moving value at the zoomed top speed (P11p)
#define AWP_UNSCOPED_ADD	0.08f	// [RGD] wpn_awp.cpp:133-137, P12g A5: unscoped = scoped + 0.08
#define AWP_DISTANCE			8192.0f	// [RGD] wpn_awp.cpp FireBullets3 distance
#define AWP_SHELL_DELAY			0.55f	// [RGD] wpn_awp.cpp:161 m_flEjectBrass = time + 0.55
#define AWP_DRY_DELAY			0.2f	// [RGD] wpn_awp.cpp: dry fire delays the next attack 0.2 s
#define AWP_SPEED_PENALTY		40.0f	// 250 - [RGD] weapons.h AWP_MAX_SPEED 210 (human 2026-11-29: base speed minus a weapon penalty)
#define AWP_SPEED_PENALTY_ZOOM		100.0f	// 250 - [RGD] weapons.h AWP_MAX_SPEED_ZOOM 150
#define AWP_CHAMBER			false	// TF: the AWP reloads to 10, never 10 + 1 (P11f flag; CS has no chamber), OQ-W10
#define AWP_EJECTS_SHELLS		true	// P11h flag; the shell is delayed (client event queues it)
#define AWP_TRIGGER_MODES		tf_trigger::kSemiOnly	// P12i A4: supported Semi, default Semi (a bolt action is a Semi weapon with a long shoot animation)
static_assert( tf_trigger::IsValidDef( AWP_TRIGGER_MODES ), "P12i A3: the default mode is in the supported mask" );
#define AWP_SHOOT_ANIM_TIME		tf_shoot_anim::FrameLength( 68, 35.0f )	// P12i A6: awm_fire1-3, used only when the model cannot be read

// Sequence order of the v_ model (the CS AWP set, [RGD] weapons.h)
enum awp_e
{
	AWP_IDLE = 0,
	AWP_SHOOT1,
	AWP_SHOOT2,
	AWP_SHOOT3,
	AWP_RELOAD,
	AWP_DRAW
};

namespace awp
{
// pure: the speed penalty taken from the base speed 250 (P11p's rule): zoomed 100 -> 150, otherwise 40 -> 210
inline float SpeedPenaltyFor( bool zoomed ) { return zoomed ? AWP_SPEED_PENALTY_ZOOM : AWP_SPEED_PENALTY; }
constexpr tf_recoil::KickDef kKick = { AWP_KICK_PITCH, AWP_KICK_YAW_MAX, AWP_KICK_RISE, AWP_KICK_TIME };
static_assert( AWP_KICK_TIME < AWP_CYCLE_TIME, "P12g A9: the kick is over before the next shot is possible" );

// P12i A12: what the zoom resume does this frame. pending: m_fResumeZoom; cycleOver: the next shot is allowed; inReload: m_fInReload;
// reloadPending: a reload is queued, or the magazine is empty with reserve (the reload would drop the zoom again: a flash)
enum class ZoomResume { Wait, Resume, Drop };
constexpr ZoomResume DecideZoomResume( bool pending, bool cycleOver, bool inReload, bool reloadPending )
{
	if( !pending || !cycleOver )
		return ZoomResume::Wait;
	if( reloadPending )
		return ZoomResume::Wait;
	return inReload ? ZoomResume::Drop : ZoomResume::Resume;
}
}

class CAWPWeaponContext : public CBaseWeaponContext
{
public:
	CAWPWeaponContext() = delete;
	CAWPWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CAWPWeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the USP and the Colt, which use 2 for HUD slot 1)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	void Holster() override;
	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	void ItemPostFrameBegin() override;
	float FallbackShootAnimLength( int iAnim ) const override;
	const char *EmptySound() const override;
	bool IsZoomed() const;
	float GetSpeedPenalty() const override;		// P11p hook: 100 while zoomed, 40 otherwise

	int m_fResumeZoom;				// 1 = re-zoom when the next shot is allowed (networked in weapon_data_t.iuser3)
	uint16_t m_usFireAWP, m_usZoomAWP;
	tf_recoil::Kick m_kick;			// P12g: the running kick (networked: fuser3 = pitch, fuser2 = yaw); { 0, 0 } = none
private:
	bool ReloadPending();		// P12i A12: a reload is queued, or the magazine is empty with reserve
	void UpdateKick();			// P12g: writes the view punch from the curve while a kick runs (both sides)
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CAWPWeaponContext> {
	static constexpr int32_t value = WEAPON_AWP;
};
