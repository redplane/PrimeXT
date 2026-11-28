/*
tf_accuracy.h - Tactical Force P10a: shared accuracy (bullet spread) model
Compiled into both the client and the server DLL (game_shared/weapons/*.cpp). Pure functions, no engine calls,
so the client prediction and the server agree exactly.

Reference values come from CS 1.6 (ReGameDLL_CS, commit 1f16a7f25c14225931f8df1abc51f68d18ded839, "[RGD]")
and are cited next to the profile table in tf_accuracy.cpp.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_accuracy
{

enum class ProfileKind { Pistol, Shots, Fixed };
enum class FireMode { Primary, Secondary };

// Spread bases per movement tier. Multiplied by the accuracy term (Fixed kind: used as is).
struct Tier { float air, move, duck, stand; };

struct Profile
{
	ProfileKind kind;
	Tier primary;
	Tier secondary;		// equal to primary when the weapon has one bullet mode
	// Pistol kind: acc = clamp(acc + rate * age, accMin, accMax); on a shot acc -= window * rate
	float accMin, accMax, window, rate;
	// Shots kind: acc(k) = min(shotsBase + k^2 / shotsDivisor, shotsAccMax)
	float shotsDivisor, shotsBase, shotsAccMax, decayDelay, decayStep;
	int shotsCap;
	const char *csName;	// readout and logs
};

struct Movement { bool onGround; bool ducking; float speed2D; };

// Networked weapon state (weapon_data_t: fuser1 = accuracy, iuser1 = shots, fuser4 = age).
struct State { float accuracy; int shots; float age; };

constexpr float kRunRef = 250.0f;	// CS pistol/MP5 max speed, [RGD] weapons.h *_MAX_SPEED
constexpr float kAgeCap = 10.0f;

const Profile *GetProfile( int weaponId );	// nullptr = not a bullet weapon (behaviour unchanged)
void ResetState( const Profile &p, State &s );	// deploy / reload / holster / construction
float NextAccuracy( const Profile &p, const State &s );	// accuracy term the next shot would use
float SpeedBlend( float speed2D );	// 0 up to the 1 u/s dead zone, 1 at kRunRef and above
float TierBase( const Profile &p, FireMode m, const Movement &mv );
float NextSpread( const Profile &p, FireMode m, const State &s, const Movement &mv );	// spread if fired now
float ConsumeShot( const Profile &p, FireMode m, State &s, const Movement &mv );	// the shot's spread, updates s
void AdvanceAge( State &s, float seconds );	// non-positive ignored, clamped to kAgeCap
float Quantize( float accuracy );	// round to 0.001
const char *TierName( const Movement &mv );	// "air" | "move" | "walk" | "duck" | "stand"

}
