/*
tf_nav_types.h - Tactical Force P14b: common waypoint navigation, shared types (engine-free)
Waypoint flag values follow SyPB's file format.
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, Project SyPB/version.h and SyPB_BOT/include/core.h.
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <math.h>

namespace tf_nav
{
struct Vec3 { float x, y, z; };

inline Vec3 MakeVec3( float x, float y, float z ) { Vec3 v = { x, y, z }; return v; }
inline float Dist3( const Vec3 &a, const Vec3 &b )
{
	const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
	return sqrtf( dx * dx + dy * dy + dz * dz );
}
inline float Dist2( const Vec3 &a, const Vec3 &b )
{
	const float dx = a.x - b.x, dy = a.y - b.y;
	return sqrtf( dx * dx + dy * dy );
}

using AbilityMask = uint32_t;
enum Ability : uint32_t
{
	kAbilityWalk = 1u << 0, kAbilityRun = 1u << 1, kAbilityCrouchMove = 1u << 2, kAbilityJump = 1u << 3,
	kAbilitySwim = 1u << 4, kAbilityLadder = 1u << 5, kAbilityDrop = 1u << 6
};
constexpr AbilityMask kAbilityFootOnly = kAbilityWalk | kAbilityRun;
constexpr AbilityMask kAbilityPlayerLike = 0x7Fu;

const char *AbilityName( Ability a );						// "walk", "run", "crouch", "jump", "swim", "ladder", "drop"; "" otherwise
int FormatAbilities( AbilityMask m, char *out, int size );	// "walk|run"; "none" for 0; always terminated; returns the length written

enum NodeFlag : uint32_t
{
	kNodeLift = 1u << 1, kNodeCrouch = 1u << 2, kNodeCrossing = 1u << 3, kNodeGoal = 1u << 4,
	kNodeLadder = 1u << 5, kNodeRescue = 1u << 6, kNodeCamp = 1u << 7, kNodeNoHostage = 1u << 8,
	kNodeDoubleJump = 1u << 9, kNodeZmHmCamp = 1u << 10, kNodeSniper = 1u << 28,
	kNodeTerrorist = 1u << 29, kNodeCounter = 1u << 30
};
// kLinkCrouchJump (P15cb.6) is always set together with kLinkJump: a jump whose ledge is above the standing jump, taken with a duck in the air
enum LinkFlag : uint16_t { kLinkJump = 1u << 0, kLinkDouble = 1u << 1, kLinkCrouchJump = 1u << 2 };
enum DerivedFlag : uint8_t { kDerivedInWater = 1u << 0, kDerivedNoFloor = 1u << 1 };
enum LinkDerived : uint8_t { kLinkDerivedDrop = 1u << 0 };
enum class MoveStyle : uint8_t { Walk, Run, Crouch, Jump, Ladder, Swim, Drop, CrouchJump };

// P15cb.7: kMaxNodes is the limit of a graph (a mesh compiled from the map); kMaxPwfNodes is the limit of the SyPB .pwf format (its MAX_WAYPOINTS),
// which the parser keeps, so every existing waypoint file loads exactly as before.
constexpr int kMaxNodes = 4096, kMaxPwfNodes = 1024, kMaxLinks = 8;
static_assert( kMaxNodes <= 32767, "Link::to is an int16_t" );
static_assert( kMaxPwfNodes <= kMaxNodes, "a waypoint graph must fit a graph" );
constexpr float kStepHeight = 18.0f, kStandOffset = 36.0f, kCrouchOffset = 18.0f;
}
