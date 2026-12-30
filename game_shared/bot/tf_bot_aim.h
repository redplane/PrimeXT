/*
tf_bot_aim.h - Tactical Force P15bb.3: a bot's accuracy as a hit share (pure, engine-free, compiled into both DLLs)
A bot's accuracy is the share of its aimed shots whose aim ray lands on the target's body at the reference range (20 m), a still target, before the
weapon's own cone and the sustained-fire drop. The aim error stays uniform over a disc (the shape tf_npc_aim::Deviate uses); the target is a rectangle
centred on the aim point. BotAimRadius finds the disc radius (at the reference range) that gives the wanted share, the cone is fixed by accuracy, so a
farther target is hit less often than the table and a nearer one more often.
Single-player NPCs do not use this (they keep tf_npc_aim::Deviate).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_profile.h"
#include "tf_bot_combat.h"

namespace tf_bot
{
constexpr float kAimRefRange = 787.0f;		// u (20 m): the range at which the accuracy reads as a hit share
// the model rectangle of the body at the reference range (half sizes, u), calibrated in game with tf_test_botaim against the real hit boxes of a standing / crouched player (P15bb.3 D6)
constexpr float kBodyHalfWidth = 10.0f, kBodyHalfHeight = 28.0f, kBodyHalfHeightCrouched = 22.0f;
// 100 % accuracy: every ray inside this radius (u at the reference range) lands on the body; the real hit boxes are not a rectangle, so a disc as wide as the rectangle would not
// (a crouched player has seams between his leg hit boxes at the aim point: even a perfect aim lands about 9 rays in 10 on him)
constexpr float kBodyCoreRadius = 7.0f, kBodyCoreRadiusCrouched = 6.0f;
constexpr float kPerfectFrom = 90.0f;		// from here to 100 % the radius runs linearly down to the core radius
constexpr float kBoltActionExpertHigh = 75.0f;	// P15cf.3: was 100 (P15bb.3); the human's value, today's x 0.75

struct AccuracyRange { float low, high; };
bool IsBoltAction( int weaponId );					// the AWP and the Scout
AccuracyRange BotAccuracyRange( Difficulty d, int weaponId );		// the difficulty row; expert with a bolt-action rifle 64 / 75 (P15cf.3)
float BotAimAccuracy( Difficulty d, int weaponId, float timeOnTarget );	// low -> high over the row's aimIn
// share (0..1) of a uniform disc of `radius` centred in the rectangle |x| <= halfW, |y| <= halfH; 1 for radius <= min( halfW, halfH ) or non-positive / NaN radius
float DiscInRectShare( float radius, float halfW, float halfH );
// the largest radius whose share is at least accuracyPct: p >= 100 -> min( halfW, halfH ); p <= 0 -> the radius of the 45 degree cap
float BotAimRadius( float accuracyPct, float halfW, float halfH );
// the model accuracy to ask of the rectangle so that the REAL share of rays on the player equals accuracyPct (a piecewise-linear calibration table, 0..kPerfectFrom): the hit boxes are
// not a rectangle, an off-centre arm or a seam changes the share
float ModelAccuracy( float accuracyPct, bool targetCrouched );
#ifdef TF_DEV_TESTS
extern bool g_modelAccuracyIdentity;	// P15ct.9: tf_test_botaim ident 1: ModelAccuracy( p ) = p (the calibration measures the real share against the rectangle model accuracy itself)
#endif
float BotAimRadiusFor( float accuracyPct, bool targetCrouched );	// u at kAimRefRange: the radius of the disc of the aim error
float BotAimConeDeg( float accuracyPct, bool targetCrouched );		// atan( radius / kAimRefRange ) in degrees, at most tf_npc_aim::kMaxDeviationDeg
Vec3 BotAimDirection( const Vec3 &axis, float accuracyPct, bool targetCrouched, float rollA, float rollB );
}
