/*
tf_hitbox_rules.h - Tactical Force P15ct.9: the pure rules of the player hit boxes (the CS shield box, the shot scope, the box classes).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_hitbox_rules
{
constexpr int kHitShield = 8;	// the Counter-Strike shield box group of a player model

// pev->gamestate of a player: 1 (the engine drops the model's LAST hit box) only when that last box is the CS shield box (group 8); a model whose last box is another group (zombie.mdl: the Bomb body box)
// keeps every box, a model with no boxes has nothing to drop. `groups` are the hit groups of the boxes in model order.
int SkipLastBox( const int *groups, int count );

// true when a group 8 box exists that is not the last one (the engine cannot drop it: logged once)
bool ShieldBoxNotLast( const int *groups, int count );

// does the segment a -> b meet the vertical cylinder (axis through `origin`, radius, z in origin.z + zMin .. origin.z + zMax)? zMin / zMax are relative to the origin.
bool SegmentMeetsCylinder( const float a[3], const float b[3], const float origin[3], float radius, float zMin, float zMax );

enum class BoxClass : unsigned char { Core, Limb, Shield };	// head, chest, stomach and generic -> Core, arms and legs -> Limb, the CS shield -> Shield (evidence tables)
BoxClass ClassOf( int group );
}
