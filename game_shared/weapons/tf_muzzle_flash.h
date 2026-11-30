/*
tf_muzzle_flash.h - Tactical Force P13t: the muzzle flash sprite of a shot (pure, no engine calls)
The v_ and terror.mdl models fire studio event 5001 with a Counter-Strike option: the sprite is ( option % 10 ) % 3 (the engine R_MuzzleFlash rule, files
sprites/weapons/muzzleflash1..3.spr imported from the Counter-Strike install); the SIZE comes from the weapon class (pistols smallest), not from the option.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_registry.h"

namespace tf_muzzle_flash
{
constexpr int kSpriteCount = 3;
extern const char *const kSprites[kSpriteCount];	// "sprites/weapons/muzzleflash1.spr" .. 3
constexpr float kLifeSeconds = 0.045f;			// the flash lasts about 3 frames at 60 fps (P13u: 0.015 s died before the first render at 60 fps or less)
constexpr float kUnknownWeaponScale = 0.3f;		// a flash whose weapon is unknown
constexpr float kThirdPersonFactor = 1.0f;		// third person against first person (P13s tunes it)

struct ClassScale { tf_weapon_registry::WeaponClass weaponClass; float scale; };
extern const ClassScale kClassScales[];			// one row per WeaponClass, starting values tuned on screenshots
extern const int kClassScaleCount;
struct WeaponScale { int weaponId; float scale; };	// a per-weapon override; the sentinel row has weaponId 0
extern const WeaponScale kWeaponScales[];

// P13u: no first-person muzzle flash (sprite, light, smoke) while the local player is zoomed; other shooters are unaffected
bool SuppressedZoomed( bool viewModel, bool zoomed );
int SpriteIndex( int option );				// ( option % 10 ) % kSpriteCount; negative -> 0
float ScaleForWeapon( int weaponId );			// the override, else the class row of the registry weapon, else kUnknownWeaponScale
float Scale( int weaponId, bool viewModel );		// ScaleForWeapon, times kThirdPersonFactor when not the view model
}
