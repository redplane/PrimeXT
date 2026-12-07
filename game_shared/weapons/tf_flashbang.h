/*
tf_flashbang.h - Tactical Force P15ag: the flashbang rules, pure (no engine calls; compiled into both DLLs)
Range falloff (the M61's linear one), the wall curves for damage and ears, the facing cut, the strength of the screen effect (afterimage) and of the
ears (tinnitus), the effect time, and the overlay curves the client draws. The server decides the strength; the client only presents it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_grenade.h"

namespace tf_flashbang
{
constexpr float kStepU = 0.1f * tf_grenade::kInchesPerMeter;		// 0.1 m of wall = 3.937 u
constexpr float kMaxWallU = 1.0f * tf_grenade::kInchesPerMeter;		// past it every factor is 0
constexpr float kMinStrength = 0.02f;					// under it (0.1 s of a 5 s effect) there is no effect
constexpr float kWallDamagePer01m = 0.10f;				// [human] damage -10 % per 0.1 m of non-glass wall
constexpr float kWallEarPer01m = 0.10f;					// [human] 2026-12-07: walls reduce the ears at the damage rate
constexpr float kFacingAwayFactor = 0.95f;				// [human] -5 % when the flash is behind the view
constexpr float kWhiteHold = 0.15f, kWhiteFade = 0.25f;			// fractions of the effect duration (tuned by eye)
constexpr float kFrameGain = 1.5f, kFrameLift = 0.25f;			// the frozen frame burns in brighter: min( 1, c * gain + lift )
constexpr float kMuffleMinStrength = 0.25f;				// the world is muffled only when the tinnitus is at least this strong
constexpr int kMuffleRoomType = 15;					// the engine DSP underwater preset (tuned by ear)

float RangeFactor( float distance, float radius );			// max( 0, 1 - d / R ); NaN / negative d -> 1; R <= 0 -> 0
float WallDamageFactor( float wallU );					// max( 0, 1 - 0.10 * wallU / kStepU ); NaN / negative -> 1
float WallEarFactor( float wallU );					// the same curve with the ear rate
float WallAfterimageFactor( bool eyeBlocked );				// eyeBlocked ? 0 : 1 ([human] 2026-12-07: any non-glass wall blocks the screen effect)
float FacingFactor( const tf_grenade::V3 &viewForward, const tf_grenade::V3 &eyeToBlast );	// dot < 0 -> 0.95, else 1; a zero vector -> 1
struct StrengthIn { float distance; float wallU; bool eyeBlocked; tf_grenade::V3 viewForward; tf_grenade::V3 eyeToBlast; };
struct Strength { float afterimage; float tinnitus; float range; float wallDamage; float wallEar; float wallAfterimage; float facing; };
Strength StrengthFor( const tf_grenade::Def &d, const StrengthIn &in );	// afterimage / tinnitus in [0, 1]
float Damage( const tf_grenade::Def &d, float distance, float wallU );	// maxDamage * range * wallDamage
float EffectDuration( float strength, float effectTime );		// strength * effectTime; strength < kMinStrength -> 0
struct Overlay { float white; float frame; };
Overlay OverlayAt( float t, float strength, float effectTime );		// t < 0 or past the duration -> { 0, 0 }
float RingVolumeAt( float t, float strength, float effectTime );	// strength * ( 1 - t / duration ); 0 outside
unsigned char PackStrength( float s );					// round( clamp( s, 0, 1 ) * 255 )
float UnpackStrength( unsigned char b );
struct Pending { float strength; float startTime; float effectTime; };
bool NewFlashWins( const Pending &running, float now, float newStrength, float effectTime );	// the longer remaining wins
bool MuffleApplies( float tinnitus );					// tinnitus >= kMuffleMinStrength
}
