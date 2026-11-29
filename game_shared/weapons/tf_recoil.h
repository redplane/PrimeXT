/*
tf_recoil.h - Tactical Force P12g: shared view-kick (recoil) curve
Compiled into both the client and the server DLL (game_shared/weapons/*.cpp). Pure functions, no engine calls.
A weapon starts a Kick when it fires and, every frame while the kick runs, SETS the player's view punch to
Offset( def, kick, time since the shot ). Setting (not adding) the value makes a prediction re-run or a server
correction unable to stack the kick, and makes the kick depend on time only (the same at any frame rate).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include <stdint.h>

namespace tf_recoil
{

struct KickDef { float pitch; float yawMax; float riseTime; float totalTime; };	// degrees, degrees, s, s
struct Kick { float pitch; float yaw; };	// amplitudes of the running kick; { 0, 0 } = none. Networked (weapon_data_t fuser3 / fuser2)

constexpr float kAngleStep = 1.0f / 128.0f;	// weapon_data_t fuser2/fuser3 resolution (delta.lst x128)

float Shape( const KickDef &d, float t );	// 0..1; t < 0 or t >= totalTime -> 0
float QuantizeAngle( float deg );		// nearest multiple of kAngleStep (exact float)
Kick Start( const KickDef &d, float unitRandom );	// pitch = QuantizeAngle( d.pitch ), yaw = QuantizeAngle( clamp( unitRandom, -1, 1 ) * d.yawMax )
bool Active( const Kick &k );			// pitch != 0 || yaw != 0
void Offset( const KickDef &d, const Kick &k, float t, float &pitch, float &yaw );	// k * Shape( d, t )
// P12o-B: the CS KickBack ([RGD] weapons.cpp KickBack, used by wpn_famas.cpp:192-207). shots = the counted shots INCLUDING this one.
// Pure; unitRandomFlip in [0, 1) comes from the shot's seed, so the client and the server agree. direction: 1 = +yaw, 0 = -yaw (CS m_iDirection).
struct CsKickParams { float upBase, latBase, upMod, latMod, upMax, latMax; int dirChange; };
void CsKickBack( const CsKickParams &p, int shots, float unitRandomFlip, float &punchX, float &punchY, int &direction );

// P12s: CS 1.6 SG550 (retail branch, [RGD] wpn_sg550.cpp:196-199): punchX -= up + punchX * 0.25; punchY += side. Pure; up and side come from the shot's seed.
void CsSniperPunch( float up, float side, float &punchX, float &punchY );

inline uint32_t KickSeed( uint32_t seed ) { return seed + 5u; }	// after tf_pellets::Seed( seed, 1, 1..4 ) = seed + 1..4

}
