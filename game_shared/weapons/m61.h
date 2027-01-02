/*
m61.h - Tactical Force P15ac: the M61 fragmentation grenade (weapon_m61), the first player grenade type
Grenade slot 1 (HUD slot 4, key 4), up to 2 carried, 4 s fuse from the release, 8 m blast radius, 150 damage at the centre (P15af, was 15 m / 250).
Throw: at most 12 m on the floor, 15 m at a full forward run (P15af). The 6-animation grenade set: idle, pullpin, throw, draw, holster, holster_pulledpin.
Values: [human] 2026-12-05 (description.txt of P15ac), 2026-12-06 (P15af); the weight is a real M61 (about 1 lb).
Sustained-fire accuracy: exempt by construction. A grenade fires no shot, so the per-shot drop is never applied (the defaults, no SetAccuracy, no tf_accuracy::AccuracyFor row).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_grenade_weapon.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_trigger_mode.h"

#define WEAPON_M61		34	// the 6-bit m_iId range (C4 32, SG 552 33); weapon id 34 is the next free one
#define M61_CODE		"m-61"
#define M61_CLASSNAME		weapon_m61
#define M61_V_MODEL		TF_WEAPON_MODEL( M61_CODE, "v" )
#define M61_P_MODEL		TF_WEAPON_MODEL( M61_CODE, "p" )	// also the world model (the box, the floor, the flying grenade): there is no w_m-61
#define M61_AMMO		"m61"		// the carried count is player ammo of this type (tf_ammo id 26)
#define M61_GRENADE_SLOT	1		// grenade slot 1..3 (one type per slot)
#define M61_MAX_CARRY		5		// [human] P15bv.4 (2026-12-16): at most 5 of the type (was 2)
static_assert( M61_MAX_CARRY >= 1 && M61_MAX_CARRY <= tf_grenade::kMaxPerSlot, "P15bv.4: no grenade type holds more than 5" );
#define M61_FUSE_TIME		4.0f		// s, [human] counted from the release
#define M61_BLAST_RADIUS_M	8.0f		// m, [human] 2026-12-06 (was 15)
#define M61_MAX_DAMAGE		150.0f		// [human] 2026-12-06 (was 250)
#define M61_SHAKE_RADIUS_M	18.0f		// m: the screen shake reaches 10 m past the blast, linear falloff to 0 ([human] 2026-12-06, was 25)
static_assert( M61_SHAKE_RADIUS_M >= M61_BLAST_RADIUS_M, "P15af: the shake reaches at least as far as the blast" );
#define M61_THROW_RANGE_M	12.0f		// m, [human] 2026-12-06: the farthest a throw lands on the floor you stand on, from the release point
#define M61_RUN_THROW_RANGE_M	15.0f		// m, [human] 2026-12-06: the same at a full forward run (linear in the forward speed)
static_assert( M61_THROW_RANGE_M > 0.0f && M61_THROW_RANGE_M <= M61_RUN_THROW_RANGE_M, "P15af: a run never throws shorter than a stand" );
#define M61_SHAKE_AMPLITUDE	16.0f		// at the centre; 16 is the largest the ScreenShake message can carry (4.12 fixed)
#define M61_SHAKE_FREQUENCY	150.0f		// Hz, as the C4 and the mortar
#define M61_SHAKE_DURATION	1.5f		// s
#define M61_WEIGHT_KG		0.45f		// a real M61 is about 1 lb: speed penalty tf_speed::PenaltyFromWeight
#define M61_WEIGHT		2		// HL auto-switch weight
#define M61_DEFAULT_CARRY	1		// a new M61 brings one grenade (tf_carry)
#define M61_CHAMBER		false		// no magazine: grenades are no-chamber exceptions
#define M61_NAMED_ANIMS		false		// the gun 11-animation set is not used ...
#define M61_GRENADE_ANIMS	true		// ... the 6-animation grenade set is (idle, pullpin, throw, draw, holster, holster_pulledpin)
#define M61_HOLD_EXT		"grenade"	// third-person hold extension (ref_aim_grenade / ref_shoot_grenade)
#define M61_TRIGGER_MODES	tf_trigger::kSemiOnly
static_assert( tf_trigger::IsValidDef( M61_TRIGGER_MODES ), "the default mode is in the supported mask" );
#define M61_RELEASE_DELAY	0.0f		// s from the start of the throw animation to the release (CS: at once)
// used only when the model cannot be read (the lengths of the human's v_m-61.mdl)
#define M61_PULLPIN_TIME	1.463f
#define M61_THROW_TIME		0.933f
#define M61_DRAW_TIME		1.0f
#define M61_HOLSTER_TIME	0.8f		// holster (pin in): 17 frames at 20 fps
#define M61_HOLSTER_PULLEDPIN_TIME 1.0f	// holster_pulledpin: 83 frames at 83 fps ([human] 2026-12-06: 1 s)
#define M61_PIN_SEAT_FRAME	40		// holster_pulledpin: the pin seats here (model event 5004, weapons/pinpull.wav)
#define M61_PIN_SEAT_TIME	0.482f		// fallback: 40 / 83
#define M61_BOUNCE_SOUND	"weapons/he_bounce-1.wav"
#define M61_EXPLODE_SOUND	TF_WEAPON_SOUND( M61_CODE, "explosion" )	// the human's own sound (sound\weapons\m-61\explosion_m-61.wav, 16-bit mono PCM; the import script converts it)
#define M61_EXPLODE_VOLUME	1.0f		// full volume
#define M61_EXPLODE_ATTN	0.35f		// ATTN_NORM is 0.8; 0.35 carries about 70 m, so it is heard well past the 18 m shake radius

class CM61WeaponContext : public CGrenadeWeaponContext
{
public:
	CM61WeaponContext() = delete;
	CM61WeaponContext( std::unique_ptr<IWeaponLayer> &&layer );
	~CM61WeaponContext() = default;

	int GetItemInfo( ItemInfo *p ) const override;
	const char *PlayerWeaponModel() const override { return M61_P_MODEL; }
	float WeightKg() const override { return M61_WEIGHT_KG; }
	float FallbackGrenadeAnimLength( tf_weapon_anim::GrenadeRole r ) const override;
	const char *ViewModel() const override { return M61_V_MODEL; }
	const char *WorldModel() const override { return M61_P_MODEL; }
	const char *HoldExtension() const override { return M61_HOLD_EXT; }
	int PinSeatFrame() const override { return M61_PIN_SEAT_FRAME; }
	float FallbackPinSeatTime() const override { return M61_PIN_SEAT_TIME; }
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CM61WeaponContext> {
	static constexpr int32_t value = WEAPON_M61;
};
