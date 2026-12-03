/*
tf_bot_combat.h - Tactical Force P15o phase B: target choice, the fire decision, weapon rating and pickup rule, the aim error (engine-free)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/combat.cpp (LookupEnemy, DoFirePause, FireWeapon, IsWeaponBadInDistance, SelectBestWeapon)
and basecode.cpp (RateGroundWeapon) @4c364fb. SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by HsK-Dev Blog;
Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team. MIT notice: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_profile.h"

namespace tf_bot
{
// weapon class numbers are tf_weapon_registry's WeaponClass: 0 pistol 1 shotgun 2 rifle 3 marksman 4 sniper 5 submachine gun 6 equipment (the C4)
constexpr int kClassPistol = 0, kClassShotgun = 1, kClassRifle = 2, kClassMarksman = 3, kClassSniper = 4, kClassSmg = 5, kClassEquipment = 6;
constexpr float kZoomDist = 800.0f;		// scoped weapons zoom above this
constexpr float kTapDist = 1000.0f;		// a non-sniper taps above this
constexpr float kFriendCapsule = 16.0f;

struct TargetInfo { int ent; float dist; bool facingMe, shooting, carriesC4, defusing; };
// nearer, facing the bot and shooting score higher; the C4 carrier and a defuser score double. Returns the entity, -1 when none. Ties: the first.
int PickTarget( const TargetInfo *t, int n );

struct FireInput { bool canAim, inCone, friendInLine, frozen, semi, burst, scoped, zoomed; float dist, weaponAccuracy, tapAccuracy; bool triggerWasDown; };
struct FireOutput { bool attack, attack2; };
// weaponAccuracy and tapAccuracy are percent. attack2 toggles the zoom of a scoped weapon (above kZoomDist it wants to be zoomed, below not).
FireOutput DecideFire( const FireInput &in );

float RateWeapon( int weaponClass, float dist, Difficulty d, Personality p );	// 0..100 higher is better at this distance
// Replace the carried primary only by a better class, never while an enemy is known. carriedClass < 0: no primary.
bool ShouldPickUp( int carriedClass, int groundClass, Difficulty d, Personality p, bool enemyKnown );

// the aim: accuracy percent from the time the target has been kept in view, and the shot direction deviated from the axis by that error
float AimAccuracy( const DifficultyRow &row, float timeOnTarget );
Vec3 AimDirection( const Vec3 &axis, const DifficultyRow &row, float timeOnTarget, float rollA, float rollB );
}
