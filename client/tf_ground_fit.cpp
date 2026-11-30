/*
tf_ground_fit.cpp - Tactical Force P13p: see tf_ground_fit.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_ground_fit.h"
#include <math.h>

namespace tf_ground_fit
{
void MatrixAngles( const matrix3x4 &m, float out[3] )
{
	const Vector f = m.GetForward(), l = m.GetRight(), u = m.GetUp();
	const float sp = -f.z;
	out[0] = asinf( fmaxf( -1.0f, fminf( 1.0f, sp ))) * 180.0f / 3.14159265f;
	out[1] = atan2f( f.y, f.x ) * 180.0f / 3.14159265f;
	out[2] = atan2f( l.z, u.z ) * 180.0f / 3.14159265f;
}

tf_ground_weapon::Row RowFromAxes( int weaponId, const tf_back_fit::WeaponAxes &ax, float gap )
{
	tf_ground_weapon::Row row;
	row.weaponId = weaponId;
	for( int k = 0; k < 3; k++ ) { row.origin[k] = 0.0f; row.angles[k] = 0.0f; }
	if( !ax.valid )
		return row;

	// wanted frame in the item frame: muzzle direction +y, the thin axis +z, the width axis N x D (right handed, l x w = t)
	const Vector D( 0.0f, 1.0f, 0.0f ), N( 0.0f, 0.0f, 1.0f );
	const Vector W( N.y * D.z - N.z * D.y, N.z * D.x - N.x * D.z, N.x * D.y - N.y * D.x );
	auto img = [&]( const Vector &v ) { return D * ( v.x * ax.l.x + v.y * ax.l.y + v.z * ax.l.z ) + W * ( v.x * ax.w.x + v.y * ax.w.y + v.z * ax.w.z ) + N * ( v.x * ax.t.x + v.y * ax.t.y + v.z * ax.t.z ); };
	const Vector rx = img( Vector( 1, 0, 0 )), ry = img( Vector( 0, 1, 0 )), rz = img( Vector( 0, 0, 1 ));
	const Vector cOwn = ax.l * ( 0.5f * ( ax.lMin + ax.lMax )) + ax.w * ( 0.5f * ( ax.wMin + ax.wMax )) + ax.t * ( 0.5f * ( ax.tMin + ax.tMax ));
	const Vector target( 0.0f, 0.0f, gap + 0.5f * ( ax.tMax - ax.tMin ));
	const Vector origin = target - img( cOwn );
	const matrix3x4 world( rx.x, rx.y, rx.z, ry.x, ry.y, ry.z, rz.x, rz.y, rz.z, origin.x, origin.y, origin.z );
	MatrixAngles( world, row.angles );
	row.origin[0] = origin.x; row.origin[1] = origin.y; row.origin[2] = origin.z;
	return row;
}

void PlacedBounds( const float *own3, int n, const tf_ground_weapon::Row &row, Vector &mins, Vector &maxs )
{
	const matrix3x4 m( Vector( row.origin[0], row.origin[1], row.origin[2] ), Vector( row.angles[0], row.angles[1], row.angles[2] ), Vector( 1.0f, 1.0f, 1.0f ));
	mins = Vector( 1e9f, 1e9f, 1e9f );
	maxs = Vector( -1e9f, -1e9f, -1e9f );
	for( int i = 0; i < n; i++ )
	{
		const Vector p = m.VectorTransform( Vector( own3[i * 3], own3[i * 3 + 1], own3[i * 3 + 2] ));
		for( int k = 0; k < 3; k++ )
		{
			if( p[k] < mins[k] ) mins[k] = p[k];
			if( p[k] > maxs[k] ) maxs[k] = p[k];
		}
	}
}
}
