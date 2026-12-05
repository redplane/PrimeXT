/*
m61.h - Tactical Force P15ac: the M61 fragmentation grenade (weapon_m61), the first player grenade type
Grenade slot 1 (HUD slot 4, key 4), up to 2 carried, 4 s fuse from the release, 15 m blast radius, 250 damage at the centre.
Values: [human] 2026-12-05 (description.txt of P15ac); the weight is a real M61 (about 1 lb).
Sustained-fire accuracy: exempt by construction. A grenade fires no shot, so the per-shot drop is never applied (the defaults, no SetSustainedAccuracy, no SustainedFor row).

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
#define M61_MAX_CARRY		2		// [human] at most 2 of the type
static_assert( M61_MAX_CARRY >= 1 && M61_MAX_CARRY <= 2, "P15ac: no grenade slot holds more than 2" );
#define M61_FUSE_TIME		4.0f		// s, [human] counted from the release
#define M61_BLAST_RADIUS_M	15.0f		// m, [human]
#define M61_MAX_DAMAGE		250.0f		// [human]
#define M61_SHAKE_RADIUS_M	25.0f		// m: the screen shake reaches 10 m past the blast, linear falloff to 0 (decided 2026-12-05)
#define M61_SHAKE_AMPLITUDE	16.0f		// at the centre; 16 is the largest the ScreenShake message can carry (4.12 fixed)
#define M61_SHAKE_FREQUENCY	150.0f		// Hz, as the C4 and the mortar
#define M61_SHAKE_DURATION	1.5f		// s
#define M61_WEIGHT_KG		0.45f		// a real M61 is about 1 lb: speed penalty tf_speed::PenaltyFromWeight
#define M61_WEIGHT		2		// HL auto-switch weight
#define M61_DEFAULT_CARRY	1		// a new M61 brings one grenade (tf_carry)
#define M61_CHAMBER		false		// no magazine: grenades are no-chamber exceptions
#define M61_NAMED_ANIMS		false		// the gun 11-animation set is not used ...
#define M61_GRENADE_ANIMS	true		// ... the 5-animation grenade set is (idle, pullpin, throw, draw, holster)
#define M61_HOLD_EXT		"grenade"	// third-person hold extension (ref_aim_grenade / ref_shoot_grenade)
#define M61_TRIGGER_MODES	tf_trigger::kSemiOnly
static_assert( tf_trigger::IsValidDef( M61_TRIGGER_MODES ), "the default mode is in the supported mask" );
#define M61_RELEASE_DELAY	0.0f		// s from the start of the throw animation to the release (CS: at once)
// used only when the model cannot be read (the lengths of the human's v_m-61.mdl)
#define M61_PULLPIN_TIME	1.463f
#define M61_THROW_TIME		0.933f
#define M61_DRAW_TIME		1.0f
#define M61_HOLSTER_TIME	2.733f
#define M61_BOUNCE_SOUND	"weapons/he_bounce-1.wav"
#define M61_EXPLODE_SOUND	TF_WEAPON_SOUND( M61_CODE, "explosion" )	// the human's own sound (sound\weapons\m-61\explosion_m-61.wav, 16-bit mono PCM; the import script converts it)
#define M61_EXPLODE_VOLUME	1.0f		// full volume
#define M61_EXPLODE_ATTN	0.35f		// ATTN_NORM is 0.8; 0.35 carries about 70 m, so it is heard well past the 25 m shake radius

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
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CM61WeaponContext> {
	static constexpr int32_t value = WEAPON_M61;
};
