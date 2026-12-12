/*
tf_shield.h - Tactical Force P15az.6: the shield's protection, pure rules and geometry (compiled into both DLLs, no engine calls)
The reduction rule (damage <= reduction -> 0, else damage - reduction), the oriented box of the p_ model's `shield` hitbox, the segment against a box, the pose
matrices (PrimeXT matrix3x4 layout m[4][3]: rows 0..2 the axes, row 3 the origin; world = parent x local, local applied first) and the carry state.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_shield
{
// D4: the damage left after a shield with `reduction` stops a hit of `damage` (both whole points). damage <= reduction -> 0; a negative damage counts as 0, a negative reduction as 0.
int ReduceDamage( int damage, int reduction );

// an oriented box in world space: centre, half sizes along its three axes, the axes (unit, orthogonal; rows of the matrix3x4 layout)
struct Box { float centre[3]; float half[3]; float axis[3][3]; };
// The box of the hitbox bounds `mins` / `maxs` (in the shield bone frame) under the bone's world matrix `bone`
Box BoxFromBone( const float bone[4][3], const float mins[3], const float maxs[3] );
// Segment start -> end against the box (slab test in the box frame). true + the fraction 0..1 of the entry point when it crosses; a start inside the box enters at 0.
bool SegmentHitsBox( const Box &b, const float start[3], const float end[3], float &fraction );
// world = parent x local (local applied first), the matrix3x4 ConcatTransforms
void Concat( const float parent[4][3], const float local[4][3], float out[4][3] );
// the matrix3x4( origin, angles ) of the engine angle order (pitch yaw roll)
void FromOriginAngles( const float origin[3], const float angles[3], float out[4][3] );
// the inverse of a rigid (rotation + translation) matrix
void InvertRigid( const float m[4][3], float out[4][3] );
// the world point of a local point
void TransformPoint( const float m[4][3], const float p[3], float out[3] );
// the 8 corners of a box (for the debug draw): corner bit 0 = +x axis, bit 1 = +y, bit 2 = +z
void BoxCorner( const Box &b, int corner, float out[3] );

enum class Carry : unsigned char { None = 0, InHand, OnBack };
// alive: the holder is alive and not an observer; carries: he owns a shield; active: the shield is the active weapon
Carry CarryOf( bool alive, bool carries, bool active );
const char *CarryName( Carry c );	// "none", "hand", "back"
enum class Kind : unsigned char { Bullet = 0, Melee, Blast };
const char *KindName( Kind k );		// "bullet", "melee", "blast"
// D1: which damage types the TakeDamage hook reduces (DMG_SLASH, DMG_CLUB, DMG_BLAST); the bits are passed in so the file needs no engine header. Bullets are handled in the bullet
// loop, never here (DMG_BULLET -> false), so a bullet is never reduced twice.
bool HookReduces( int bitsDamageType, int dmgBullet, int dmgSlash, int dmgClub, int dmgBlast );
// the kind of a hooked damage: Blast when DMG_BLAST is set, else Melee
Kind HookKind( int bitsDamageType, int dmgBlast );
}
