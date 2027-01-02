/*
ballistic_shield.h - Tactical Force P15az.5: the ballistic shield (weapon_ballisticshield), the first shield
Primary slot (key 1, position 19), carried like a primary: it replaces a carried primary on pick-up, is dropped with G, lies on the ground as its p_ model, and is drawn on the
player's back (p_ model, rigid on the Bomb bone) while it is not in hand. Held, it takes the third-person "shielded" hold (ref_aim_shielded / crouch_aim_shielded of the player models).
It derives from CBasePlayerShield (tf_shield_weapon.h): damage reduction 80 (read by P15az.6) and bashable false [human 2026-12-11]. It is not a gun: no magazine, no ammo, no chamber,
no accuracy, no rate of fire. Attack, attack 2 and reload do nothing (no animation, no sound, no dry click).
The shield animation set: idle, draw, holster (and bash, required only for a bashable shield: the human's model has it as a copy of idle, never played).
Exempt from the sustained-accuracy, rate-of-fire and chamber rules by construction (BALLISTICSHIELD_CHAMBER false): no SetAccuracy, no tf_accuracy::AccuracyFor row, no RangeFor row.
Values: [human] 2026-12-11 (description.txt of P15az.5); the weight is a defensible real value (a level IIIA hand-held ballistic shield with a window weighs about 7 to 9 kg).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_shield_weapon.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_shoot_anim.h"

#define WEAPON_BALLISTICSHIELD		43	// the next free id of the 6-bit m_iId range after the Galil's 42 (59-63 are the test-build dev weapons)
#define BALLISTICSHIELD_CODE		"ballistic-shield"	// class weapon_ballisticshield: models/weapons/ballistic-shield/{v,p}_ballistic-shield.mdl; the skins folder is build_ballistic-shield
#define BALLISTICSHIELD_CLASSNAME	weapon_ballisticshield
#define BALLISTICSHIELD_V_MODEL		TF_WEAPON_MODEL( BALLISTICSHIELD_CODE, "v" )
#define BALLISTICSHIELD_P_MODEL		TF_WEAPON_MODEL( BALLISTICSHIELD_CODE, "p" )	// the one source of the p_ model (Precache, Spawn, Deploy, PlayerWeaponModel, registry, ground, back, armoury)
#define BALLISTICSHIELD_HOLD_EXT	"shielded"	// ref_aim_shielded / crouch_aim_shielded (terror.mdl and sas.mdl); no reload pose
#define BALLISTICSHIELD_DAMAGE_REDUCTION	80	// [human] 2026-12-11: whole damage points (P15az.6 reads it from the carried shield's context)
#define BALLISTICSHIELD_HIT_SOUND	"weapons/ballistic-shield/hit_ballistic-shield.wav"	// P15az.6: the Counter-Strike metal ricochet (ric_metal-1) played where a hit is stopped
#define BALLISTICSHIELD_BASHABLE	false	// [human] 2026-12-11: the ballistic shield cannot bash
#define BALLISTICSHIELD_WEIGHT_KG	8.0f	// speed penalty = weight x tf_speed::kPenaltyPerKg while it is held; on the back it costs nothing
#define BALLISTICSHIELD_WEIGHT		20	// HL auto-switch weight (TF has no auto switch)
#define BALLISTICSHIELD_POSITION	19	// HUD position in the Primary slot: the next free after the Galil's 18 (MAX_WEAPON_POSITIONS is 32)
#define BALLISTICSHIELD_CHAMBER		false	// no magazine (the shield exception to the chamber rule)
#define BALLISTICSHIELD_NAMED_ANIMS	false	// not the 11-animation gun set ...
#define BALLISTICSHIELD_GRENADE_ANIMS	false
#define BALLISTICSHIELD_SHOTGUN_ANIMS	false
#define BALLISTICSHIELD_MELEE_ANIMS	false
#define BALLISTICSHIELD_SHIELD_ANIMS	true	// ... the shield set: idle, draw, holster (bash when bashable)
#define BALLISTICSHIELD_TRIGGER_MODES	tf_trigger::kSemiOnly	// one mode; the fire-mode key is refused
static_assert( tf_trigger::IsValidDef( BALLISTICSHIELD_TRIGGER_MODES ), "the default mode is in the supported mask" );
#define BALLISTICSHIELD_ARMOURY_ITEM	19	// [RGD] ReGameDLL weapons.h ARMOURY_SHIELD = 19 (the Counter-Strike tactical shield)
// used only when the model cannot be read (frame counts and fps of the human's v_ballistic-shield.qc)
#define BALLISTICSHIELD_IDLE_ANIM_TIME		tf_shoot_anim::FrameLength( 49, 12.0f )	// idle: 4.0 s
#define BALLISTICSHIELD_DRAW_ANIM_TIME		tf_shoot_anim::FrameLength( 22, 45.0f )	// draw: 0.4667 s
#define BALLISTICSHIELD_HOLSTER_ANIM_TIME	tf_shoot_anim::FrameLength( 22, 45.0f )	// holster: 0.4667 s
#define BALLISTICSHIELD_BASH_ANIM_TIME		tf_shoot_anim::FrameLength( 29, 40.0f )	// bash (a copy of idle in the model): 0.7 s

class CBallisticShieldWeaponContext : public CBasePlayerShield
{
public:
	CBallisticShieldWeaponContext() = delete;
	CBallisticShieldWeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CBallisticShieldWeaponContext() = default;

	int GetItemInfo( ItemInfo *p ) const override;
	bool Deploy() override;
	const char *PlayerWeaponModel() const override { return BALLISTICSHIELD_P_MODEL; }
	float WeightKg() const override { return BALLISTICSHIELD_WEIGHT_KG; }
	float FallbackShieldAnimLength( tf_weapon_anim::ShieldRole r ) const override;
	const char *ViewModel() const override { return BALLISTICSHIELD_V_MODEL; }
	const char *WorldModel() const override { return BALLISTICSHIELD_P_MODEL; }
	const char *HoldExtension() const override { return BALLISTICSHIELD_HOLD_EXT; }
	const char *HitSound() const override { return BALLISTICSHIELD_HIT_SOUND; }
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CBallisticShieldWeaponContext> {
	static constexpr int32_t value = WEAPON_BALLISTICSHIELD;
};
