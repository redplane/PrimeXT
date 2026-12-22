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
#include "weapons/tf_speed.h"

namespace tf_player_anim
{
constexpr const char *kPlayerModelName = "terror";			// the model userinfo key
constexpr const char *kPlayerModelPath = "models/player/terror/terror.mdl";	// CS layout: the engine's MP lookup needs models/player/<name>/<name>.mdl
constexpr float kRunGaitSpeed = tf_speed::kRunThreshold;	// above this 2D speed the gait is "run" (60 since the real speeds, 2026-12-05; was 135, HL used 220)
constexpr float kTorsoYawRange = 90.0f;				// +-90 degrees of view-minus-gait yaw span the 3 yaw columns

struct AnimSet
{
	const char *hip;	// "ak47": aim/shoot/reload when not scoped; nullptr (P13b, submachine guns) = the extension the weapon deploys with
	const char *scoped;	// "rifle": aim/shoot while aiming through the scope; nullptr = same as hip
	bool reloadAnim;	// plays {ref,crouch}_reload_<hip> when a reload starts
};

// P13g: the reload pose. Every class plays one (pistols: ref_/crouch_reload_onehanded, the M3: _shotgun): a class with no AnimSet row still has the pose.
bool HasReloadPose( tf_weapon_registry::WeaponClass c );
constexpr float kMinReloadRate = 0.1f, kMaxReloadRate = 10.0f;	// the clamps of the scaled gesture
float SequenceSeconds( int numframes, float fps );		// ( numframes - 1 ) / fps, 0 for numframes < 2 or fps <= 0 (the tf_shoot_anim::FrameLength definition)
float ReloadFramerate( float sequenceSeconds, float duration );	// sequenceSeconds / duration clamped to [min, max]; 1 for a non-positive or non-finite input
// P13h: ref_reload_<ext> <-> crouch_reload_<ext>. false (out untouched) for any other name, an empty extension or a buffer that is too small.
bool OtherStanceReload( const char *name, char *out, int outSize );
float RetimeFramerate( float frame256, float sequenceSeconds, float remaining );	// the rest of the sequence scaled to `remaining`; remaining <= 0 -> kMaxReloadRate

// One row per weapon class. nullptr = the class keeps the extension its weapon passed to DefaultDeploy (pistol, shotgun).
const AnimSet *ForClass( tf_weapon_registry::WeaponClass c );
// set == nullptr or set->hip == nullptr -> deployExt; scopedAim && set->scoped -> scoped; else hip. deployExt nullptr -> "".
const char *Resolve( const AnimSet *set, bool scopedAim, const char *deployExt );

enum class Gait : unsigned char { Idle, Walk, Run, CrouchIdle, CrouchMove, Jump, LongJump };
// airborneJump: 0 none, 1 hop (ACT_HOP), 2 leap (ACT_LEAP); it wins over everything else.
Gait PickGait( bool ducking, float speed2d, int airborneJump );
// P13i: the walk / run switch with hysteresis: run above kRunEnter, or above kRunLeave when the previous gait was Run (no flicker for a steady speed in between).
constexpr float kRunEnter = tf_speed::kRunThreshold + 2.0f, kRunLeave = tf_speed::kRunThreshold - 2.0f;	// 62 / 58 (real speeds, 2026-12-05; were 150 / 120)
Gait PickGaitHysteresis( bool ducking, float speed2d, int airborneJump, Gait previous );
// P14r: the next legs frame of a gait sequence (0..numframes, looping): with linear movement (its length, any axis or sign) by the distance moved,
// else by fps * dt. numframes <= 0: 0.
float NextGaitFrame( float frame, float numframes, float fps, float linearMovementLength, float moved, float dt );
int GaitActivity( Gait g );	// ACT_IDLE, ACT_WALK, ACT_RUN, ACT_CROUCHIDLE, ACT_CROUCH, ACT_HOP, ACT_LEAP

// The yaw column byte for blending[1]: 255 - clamp( yaw / kTorsoYawRange * 128 + 127, 0, 255 ) (CS's mapping).
// yaw = view yaw - gait yaw wrapped to [-180, 180]. NaN -> TorsoYawBlend( 0 ) (128).
unsigned char TorsoYawBlend( float yaw );

// P15cc.6: the pitch column byte for blending[0]. The CS player models reach their full up / down aim pose at 45 degrees of view pitch
// (CS client StudioPlayerBlend). viewPitch = v_angle.x in degrees, positive = looking DOWN (GoldSrc). 0 = full up, 255 = full down, 128 level;
// clamped at +-kAimPitchRangeDeg; NaN -> the level value.
constexpr float kAimPitchRangeDeg = 45.0f;
unsigned char AimPitchBlend( float viewPitch );

#ifdef TF_DEV_TESTS
// P14x (test build only): a one-row override of one weapon's third-person extension, set by tf_dev_hold, to photograph a hold the game does not use.
struct DevHold { int weaponId; char hip[32]; char scoped[32]; };
void SetDevHold( const DevHold *row );		// copies the row; nullptr clears
const DevHold *GetDevHold( void );		// nullptr when none
// row null, another weapon id, or an empty hip -> resolved; else the override's scoped (scopedAim and non-empty) or hip.
const char *ApplyDevHold( const DevHold *row, int weaponId, bool scopedAim, const char *resolved );
#endif
}
