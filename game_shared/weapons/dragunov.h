/*
dragunov.h - Tactical Force P13d: the Dragunov SVD weapon context (CS 1.6 G3SG1 role: damage, spread formula and handling; semi-automatic scoped sniper rifle)
Primary slot (key 1), 10 round magazine of 7.62 NATO (a tf_ammo type) plus a chambered round (a tactical reload gives 10 + 1), one zoom level (right click, FOV 40).
Sustained-fire accuracy (sniper rule): drop 5 %, min 65 %, stable time 1.5 s (design D3). It is also the weapon of the armoury's CS item 9 (G3SG1).
Values: [RGD] ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 wpn_g3sg1.cpp / weapons.h / weapontype.h / weapons.cpp
(cited per value); [human] marks Tactical Force decisions (architecture-design.md of P13d).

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

#define WEAPON_DRAGUNOV		24	// [RGD] weapontype.h WEAPON_G3SG1 = 24, free in TF (m_iId is 5 bits in delta.lst)
#define DRAGUNOV_CODE		"dragunov"
#define DRAGUNOV_P_MODEL	TF_WEAPON_MODEL( DRAGUNOV_CODE, "p" )	// P13m: the one source of the p_ model (Precache, Deploy, PlayerWeaponModel, registry)
#define DRAGUNOV_HOLD_EXT	"ak47"	// P14w: the third-person hold extension, the one source of this weapon's Deploy and its tf_weapon_registry row
#define DRAGUNOV_CLASSNAME	weapon_dragunov
#define DRAGUNOV_MAX_CLIP	10	// [human] 2026-11-30 (CS G3SG1 20, [RGD] weapontype.h:209)
#define DRAGUNOV_DEFAULT_GIVE	10	// = DRAGUNOV_MAX_CLIP (CS 20, [RGD] weapontype.h:179)
#define DRAGUNOV_DEFAULT_CARRY	30	// P12m pattern: 3 magazines of 10 (the 7.62 NATO MaxCarry is 90)
#define DRAGUNOV_AMMO		"762nato"	// a tf_ammo name; the carry limit comes from the ammo table
#define DRAGUNOV_WEIGHT		20	// [RGD] weapontype.h G3SG1_WEIGHT
#define DRAGUNOV_DAMAGE		80.0f	// [RGD] weapons.h:1015 G3SG1_DAMAGE (the bullet table row is BULLET_PLAYER_762NATO_DRAGUNOV)
#define DRAGUNOV_RANGE_MODIFIER	0.98f	// [RGD] weapons.h:1016 G3SG1_RANGE_MODIFER
#define DRAGUNOV_CYCLE_TIME	0.25f	// [RGD] wpn_g3sg1.cpp:91-106
#define DRAGUNOV_RELOAD_TIME	3.5f	// [RGD] weapons.h:1017; P15ar: the fallback and the NPC / third-person reload (the player's reload lasts the model's reload sequence)
#define DRAGUNOV_DRY_DELAY	0.2f	// CS sniper dry-fire delay, as the AR-10 ([RGD] wpn_sg550.cpp:202-218)
#define DRAGUNOV_DISTANCE	8192.0f	// [RGD] wpn_g3sg1.cpp:168
#define DRAGUNOV_WEIGHT_KG	4.1f	// P15df.3: no built-in scope (the 16x weighs 0.6 kg, the real PSO-1 about 0.6 kg; with the 16x it weighs today's 4.7 kg); speed penalty = weight x tf_speed::kPenaltyPerKg
#define DRAGUNOV_UNSCOPED_ADD	0.025f	// [RGD] wpn_g3sg1.cpp:114-117: unscoped adds 0.025 to every tier
#define DRAGUNOV_ACC_WORST	0.55f	// [RGD] wpn_g3sg1.cpp:119-131: the accuracy right after a shot ...
#define DRAGUNOV_ACC_BEST	0.98f	// ... rising at 0.3 per second up to 0.98
#define DRAGUNOV_SETTLE_TIME	( ( DRAGUNOV_ACC_BEST - DRAGUNOV_ACC_WORST ) / 0.3f )	// 1.433 s
#define DRAGUNOV_STILL_SPEED	10.0f	// the AWP / AR-10 blend: "still" up to 10 u/s ...
#define DRAGUNOV_MOVE_SPEED	80.0f	/* real speeds (2026-12-05): 150 x 118 / 225 = 78.7, rounded so the 10 -> 80 span is exactly half the old 10 -> 150 */	// ... fully moving at the zoomed top speed
#define DRAGUNOV_KICK_UP_MIN	0.75f	// [RGD] wpn_g3sg1.cpp:193-196 (retail branch): punch.x -= rand( 0.75, 1.75 ) + punch.x * 0.25
#define DRAGUNOV_KICK_UP_MAX	1.75f
#define DRAGUNOV_KICK_SIDE	0.75f	// punch.y += rand( -0.75, 0.75 )
#define DRAGUNOV_SUSTAINED_MIN	65.0f	// P12u sustained-fire accuracy (percent) [human 2026-11-30]: the AR-10's tuning with a 65 % floor
#define DRAGUNOV_SUSTAINED_DROP	5.0f	// [human 2026-11-30]: 5 percentage points per shot, the AR-10's
#define DRAGUNOV_SUSTAINED_STABLE_TIME	1.5f	// [human 2026-11-30]: s standing still for min -> 100 % (crouching: x0.8), the AR-10's
#define DRAGUNOV_CHAMBER	true	// [human] 2026-11-30: a reload with a round loaded gives 10 + 1, from empty 10 (P11f flag)
// P15dg.1 accuracy model [human 2027-01-03]: max / min accuracy (percent), drop per shot (points), restore time (s per point)
#define DRAGUNOV_MAX_ACCURACY	88.0f
#define DRAGUNOV_MIN_ACCURACY	65.0f
#define DRAGUNOV_ACCURACY_DROP	5.0f
#define DRAGUNOV_ACCURACY_RESTORE_TIME	0.15f
#define DRAGUNOV_EJECTS_SHELLS	true
#define DRAGUNOV_TRIGGER_MODES	tf_trigger::kSemiOnly	// [human]: semi-automatic only
static_assert( tf_trigger::IsValidDef( DRAGUNOV_TRIGGER_MODES ), "P13d: the Dragunov mode table is valid" );
// P15ar, P15df.3: used only when the model cannot be read (the named set reads every length from the v_ model); the designer's new model (build_dragunov, the
// CS:S conversion, the bolt carrier locked back when empty): shoot and shoot_empty 31 frames at 30 fps (1.0 s), draw / draw_empty 46 at 30 (1.5 s),
// draw_initial 73 at 30 (2.4 s, the bolt pull), reload 97 at 32 (3.0 s), reload_empty 136 at 32 (4.2188 s, the bolt pull and release)
#define DRAGUNOV_SHOOT_ANIM_TIME	tf_shoot_anim::FrameLength( 31, 30.0f )	// shoot
#define DRAGUNOV_SHOOT_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 31, 30.0f )	// shoot_empty
#define DRAGUNOV_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 46, 30.0f )	// draw, draw_empty
#define DRAGUNOV_DRAW_INITIAL_ANIM_TIME	tf_shoot_anim::FrameLength( 73, 30.0f )	// draw_initial
#define DRAGUNOV_RELOAD_ANIM_TIME	tf_shoot_anim::FrameLength( 97, 32.0f )	// reload
#define DRAGUNOV_RELOAD_EMPTY_ANIM_TIME	tf_shoot_anim::FrameLength( 136, 32.0f )	// reload_empty

// P15ar: the Dragunov runs on the named 11-animation set (tf_weapon_anim.h): idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty,
// reload, reload_empty, holster, holster_empty, found by name in the human's right-handed v_ model (build_dragunov). The index enum of the old
// CS G3SG1 model is gone. P15df.3: the new model plays weapons/dragunov/{cloth,clipout,cliptap,clipin,boltpull,boltrelease}_dragunov.wav from its sequence events.
#define DRAGUNOV_NAMED_ANIMS	true
// P11h / P15ar: the shell leaves the ejection port at this offset from the eye (up, forward, right), tuned by eye on first-person screenshots of the right-handed model (P15ar: was -8 / 4 / 6, the shell started inside the view model and was never seen)
#define DRAGUNOV_SHELL_UP	-6.0f
#define DRAGUNOV_SHELL_FORWARD	10.0f
#define DRAGUNOV_SHELL_RIGHT	5.0f
#define DRAGUNOV_LAST_SHOT_ANIM	-1	// P14i: the v_ model's last-shot sequence, -1 = none (the normal shoot animation plays)

namespace dragunov
{
// pure (P14c): the speed penalty = the weight penalty, plus the scope extra while zoomed (the AWP, 7 kg: 40, zoomed 100)
inline float SpeedPenaltyFor( bool zoomed ) { const float wp = tf_speed::PenaltyFromWeight( DRAGUNOV_WEIGHT_KG ); return wp + ( zoomed ? tf_speed::ZoomPenalty( wp ) : 0.0f ); }
}

class CDragunovWeaponContext : public CScopedWeaponContext
{
public:
	CDragunovWeaponContext() = delete;
	CDragunovWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CDragunovWeaponContext() = default;

	int iItemSlot() override { return 1; }	// server item-list index = HUD slot + 1 (as the AWP and the AR-10)
	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return DRAGUNOV_P_MODEL; }	// P13m
	void PrimaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
	float FallbackAnimLength( tf_weapon_anim::Role r ) const override;	// P15ar: used when the model cannot be read
	const char *EmptySound() const override;
	float WeightKg() const override { return DRAGUNOV_WEIGHT_KG; }	// P14c

	uint16_t m_usFireDragunov;
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CDragunovWeaponContext> {
	static constexpr int32_t value = WEAPON_DRAGUNOV;
};
