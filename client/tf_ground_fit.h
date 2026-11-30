/*
tf_ground_fit.h - Tactical Force P13p: the automatic ground row of a weapon (pure vector math, tested by the client self-test)
A p_ model is posed for the hand (it sits 44 to 61 units above its origin). This computes the row that lays a mesh with the principal axes `ax` (tf_back_fit::ComputeWeaponAxes, in the
model's posed frame) on its side on the floor of the item frame: the thin axis to +z, the long axis (pointing to the muzzle) to +y, the box centre at x = y = 0 and the lowest point
at z = gap. Hand-tuned rows in data/weapons/<class>.json replace it; it is the starting point of tf_dev_groundweapon_start and the fallback for a weapon without a row.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "tf_back_fit.h"
#include "weapons/tf_ground_weapon.h"

namespace tf_ground_fit
{
// PrimeXT matrix3x4( origin, angles ) angles (pitch yaw roll, degrees) of a rotation matrix (the inverse of that constructor)
void MatrixAngles( const matrix3x4 &m, float out[3] );
tf_ground_weapon::Row RowFromAxes( int weaponId, const tf_back_fit::WeaponAxes &ax, float gap );
// The vertices (model space) transformed by a row: the bounds of the placed mesh (self-test and dev print).
void PlacedBounds( const float *own3, int n, const tf_ground_weapon::Row &row, Vector &mins, Vector &maxs );
}
