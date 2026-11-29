/*
tf_player_anim.h - Tactical Force P12z: the player model, the third-person animation sets per weapon class, the gait and the torso yaw
Pure data and rules, compiled into both DLLs (no engine calls).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "weapons/tf_weapon_registry.h"

namespace tf_player_anim
{
constexpr const char *kPlayerModelName = "terror";			// the model userinfo key
constexpr const char *kPlayerModelPath = "models/player/terror/terror.mdl";	// CS layout: the engine's MP lookup needs models/player/<name>/<name>.mdl
constexpr float kRunGaitSpeed = 135.0f;				// above this 2D speed the gait is "run" (HL used 220)
constexpr float kTorsoYawRange = 90.0f;				// +-90 degrees of view-minus-gait yaw span the 3 yaw columns

struct AnimSet
{
	const char *hip;	// "ak47": aim/shoot/reload when not scoped; nullptr (P13b, submachine guns) = the extension the weapon deploys with
	const char *scoped;	// "rifle": aim/shoot while aiming through the scope; nullptr = same as hip
	bool reloadAnim;	// plays {ref,crouch}_reload_<hip> when a reload starts
};

// One row per weapon class. nullptr = the class keeps the extension its weapon passed to DefaultDeploy (pistol, shotgun).
const AnimSet *ForClass( tf_weapon_registry::WeaponClass c );
// set == nullptr or set->hip == nullptr -> deployExt; scopedAim && set->scoped -> scoped; else hip. deployExt nullptr -> "".
const char *Resolve( const AnimSet *set, bool scopedAim, const char *deployExt );

enum class Gait : unsigned char { Idle, Walk, Run, CrouchIdle, CrouchMove, Jump, LongJump };
// airborneJump: 0 none, 1 hop (ACT_HOP), 2 leap (ACT_LEAP); it wins over everything else.
Gait PickGait( bool ducking, float speed2d, int airborneJump );
int GaitActivity( Gait g );	// ACT_IDLE, ACT_WALK, ACT_RUN, ACT_CROUCHIDLE, ACT_CROUCH, ACT_HOP, ACT_LEAP

// The yaw column byte for blending[1]: 255 - clamp( yaw / kTorsoYawRange * 128 + 127, 0, 255 ) (CS's mapping).
// yaw = view yaw - gait yaw wrapped to [-180, 180]. NaN -> TorsoYawBlend( 0 ) (128).
unsigned char TorsoYawBlend( float yaw );
}
