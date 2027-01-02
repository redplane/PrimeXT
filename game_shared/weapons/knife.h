/*
knife.h - Tactical Force P15as: the knife (weapon_knife), the first melee weapon
Melee slot (HUD slot 3, key 3), never runs out, never reloads, never dry-fires. Slash (primary attack) like the Counter-Strike knife: 35 damage, 1.2 m reach,
a hull check so a near-miss still connects, 0.4 s between slashes after a hit, 0.35 s after a miss. The stab (secondary attack, P15as.2): hold to wind up (stab_start), hold as long as wanted, release to thrust (stab_release) for up to 80 damage, release early to cancel (the wind-up plays backwards).
The 6-animation melee set: idle, slash, draw, stab_start, stab_release, holster (found by name). Not droppable (the human): G does nothing, no death drop.
Sustained-fire accuracy, rate of fire and the round in the chamber: exempt by construction (the knife fires no shot): no SetAccuracy, no tf_accuracy::AccuracyFor row,
no RangeFor row, <W>_CHAMBER false.
Values: [human] 2026-12-09 (description.txt and goal.md of P15as / P15as.1).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_melee_weapon.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_speed.h"
#include "tf_zombie_class.h"

#define WEAPON_KNIFE		38		// the 6-bit m_iId range (C4 32 ... Scout 37); 38 is the next free id (59-63 are the test-build dev weapons)
#define KNIFE_CODE		"knife"
#define KNIFE_CLASSNAME		weapon_knife
#define KNIFE_V_MODEL		TF_WEAPON_MODEL( KNIFE_CODE, "v" )
#define KNIFE_P_MODEL		TF_WEAPON_MODEL( KNIFE_CODE, "p" )	// also the world model: there is no w_knife
#define KNIFE_HOLD_EXT		"knife"		// third-person ref_aim_knife / ref_shoot_knife
#define KNIFE_WEIGHT_KG		0.0f		// the human (Q8): no weight penalty, the full 147.5 u/s run
#define KNIFE_DROPPABLE		false		// the human: the knife is not droppable
#define KNIFE_CHAMBER		false		// no magazine (the melee exception to the chamber rule)
#define KNIFE_NAMED_ANIMS	false		// not the 11-animation gun set ...
#define KNIFE_GRENADE_ANIMS	false
#define KNIFE_SHOTGUN_ANIMS	false
#define KNIFE_MELEE_ANIMS	true		// ... the 6-animation melee set
#define KNIFE_TRIGGER_MODES	tf_trigger::kSemiOnly	// one mode; the fire-mode key is refused
static_assert( tf_trigger::IsValidDef( KNIFE_TRIGGER_MODES ), "the default mode is in the supported mask" );
#define KNIFE_SLASH_DAMAGE	35.0f		// [human] Q6: every slash, wherever it lands
#define KNIFE_SLASH_REACH	48.0f		// u = 1.2 m [human] Q5
#define KNIFE_SLASH_HIT_CYCLE	0.4f		// s [human] Q6 (CS): after a hit, a wall included
#define KNIFE_SLASH_MISS_CYCLE	0.35f		// s: after a miss
// the stab (P15as.2)
#define KNIFE_STAB_MAX_DAMAGE		80.0f	// [human] goal: at full extension within the reach
#define KNIFE_STAB_REACH		48.0f	// u = 1.2 m [human] Q5
#define KNIFE_STAB_MIN_REACH		16.0f	// u, O4 (default taken, tunable): the blade's reach at the start of the thrust
#define KNIFE_STAB_MIN_PROGRESS		0.5f	// [human] Q4: 50 % at the start of the thrust, rising linearly to 100 % at full extension
#define KNIFE_THRUST_START_FRAME	2	// stab_release.smd (Bone25, 2026-12-09): frames 0-2 are the hold pose
#define KNIFE_FULL_EXTENSION_FRAME	4	// full extension (100 %)
#define KNIFE_THRUST_END_FRAME		13	// the blade starts to come back after this frame: the end of the hit window
#define KNIFE_STAB_FPS			35.0f	// stab_start and stab_release; used only when the model cannot be read
// used only when the model cannot be read (the lengths of the human's v_knife.mdl, (frames - 1) / fps)
#define KNIFE_IDLE_TIME		12.5f
#define KNIFE_SLASH_TIME	1.18f		// 66 frames at 55 fps
#define KNIFE_DRAW_TIME		1.0f		// 46 at 45
#define KNIFE_STAB_START_TIME	0.4f		// 15 at 35
#define KNIFE_STAB_RELEASE_TIME	1.143f		// 41 at 35
#define KNIFE_HOLSTER_TIME	0.433f		// 14 at 30
// the Counter-Strike knife sounds, imported for the knife by scripts\import-dev-assets.bat (the zombie keeps its own copies)
#define KNIFE_SLASH_SOUND1	TF_WEAPON_SOUND( KNIFE_CODE, "slash1" )		// weapons/knife/slash1_knife.wav (CS knife_slash1)
#define KNIFE_SLASH_SOUND2	TF_WEAPON_SOUND( KNIFE_CODE, "slash2" )
#define KNIFE_HIT_SOUND1	TF_WEAPON_SOUND( KNIFE_CODE, "hit1" )
#define KNIFE_HIT_SOUND2	TF_WEAPON_SOUND( KNIFE_CODE, "hit2" )
#define KNIFE_HIT_SOUND3	TF_WEAPON_SOUND( KNIFE_CODE, "hit3" )
#define KNIFE_HIT_SOUND4	TF_WEAPON_SOUND( KNIFE_CODE, "hit4" )
#define KNIFE_WALL_SOUND	TF_WEAPON_SOUND( KNIFE_CODE, "hitwall" )	// CS knife_hitwall1
#define KNIFE_STAB_SOUND	TF_WEAPON_SOUND( KNIFE_CODE, "stab" )		// P15as.2
#define KNIFE_DEPLOY_SOUND	TF_WEAPON_SOUND( KNIFE_CODE, "deploy" )		// CS knife_deploy1

class CPlayerMeleeKnife : public CPlayerBaseMelee
{
public:
	CPlayerMeleeKnife() = delete;
	CPlayerMeleeKnife( std::unique_ptr<IWeaponLayer> &&layer );
	~CPlayerMeleeKnife() = default;

	int GetItemInfo( ItemInfo *p ) const override;
	const char *PlayerWeaponModel() const override { return KNIFE_P_MODEL; }
	float WeightKg() const override { return KNIFE_WEIGHT_KG; }
	float FallbackMeleeAnimLength( tf_weapon_anim::MeleeRole r ) const override;
	// P15ci.2 (D2.4): a zombie's hand is the knife with the class's hand model and no third-person model; the class comes from the physics key tfzm (server and client read the same one).
	// A hand model missing on a dev install falls back to the knife's own (the server logs TFZOMBIE once at precache)
	const char *ViewModel() const override
	{
		const char *hand = tf_zombie_class::HandModelFor( OwnerZombieKey() );
		return ( hand && m_pLayer->ModelFileExists( hand )) ? hand : KNIFE_V_MODEL;
	}
	const char *WorldModel() const override { return tf_zombie_class::HandModelFor( OwnerZombieKey()) ? "" : KNIFE_P_MODEL; }
	const char *HoldExtension() const override { return KNIFE_HOLD_EXT; }

private:
	const char *OwnerZombieKey() const { return m_pLayer->GetOwnerPhysValue( tf_speed::kZombiePhysKey ); }
};

template<>
struct CBaseWeaponContext::AssignedWeaponID<CPlayerMeleeKnife> {
	static constexpr int32_t value = WEAPON_KNIFE;
};
