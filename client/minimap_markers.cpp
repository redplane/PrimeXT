/*
minimap_markers.cpp - minimap maths, zone names and marker data (Tactical Force P9)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "minimap_markers.h"
#include <math.h>

namespace MinimapMath
{

static float WrapDegrees( float deg )
{
	deg = fmodf( deg, 360.0f );
	if( deg < 0.0f ) deg += 360.0f;
	return deg;
}

float BearingFromYaw( float yawDeg )
{
	return WrapDegrees( 90.0f - yawDeg );
}

const char *Cardinal8( float bearingDeg )
{
	static const char *names[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
	int index = (int)floorf(( WrapDegrees( bearingDeg ) + 22.5f ) / 45.0f ) % 8;
	return names[index];
}

int BandIndex( float feetZ, float worldMinZ, float step )
{
	int band = (int)floorf(( feetZ - worldMinZ ) / step );
	return band < 0 ? 0 : band;
}

bool KeepBand( int band, float feetZ, float worldMinZ, float step, float hysteresis )
{
	float lower = worldMinZ + band * step - hysteresis;
	float upper = worldMinZ + ( band + 1 ) * step + hysteresis;

	// everything below the world belongs to band 0
	if( band == 0 )
		lower = -FLT_MAX;

	return feetZ >= lower && feetZ <= upper;
}

Vector2D WorldToUV( const Vector2D &w, const MinimapFrame &f )
{
	return Vector2D(( w.x - f.worldMins.x ) / f.worldSize.x, ( w.y - f.worldMins.y ) / f.worldSize.y );
}

static Vector2D Rotate( const Vector2D &v, float deg )
{
	float s = sinf( deg * (float)M_PI / 180.0f );
	float c = cosf( deg * (float)M_PI / 180.0f );
	return Vector2D( v.x * c - v.y * s, v.x * s + v.y * c );
}

Vector2D WorldToDisc( const Vector2D &w, const Vector2D &player, float thetaDeg, float zoom, float radiusPx )
{
	Vector2D off = Vector2D(( w.x - player.x ) / zoom * radiusPx, ( w.y - player.y ) / zoom * radiusPx );
	return Rotate( off, -thetaDeg );
}

Vector2D DiscToWorld( const Vector2D &disc, const Vector2D &player, float thetaDeg, float zoom, float radiusPx )
{
	Vector2D off = Rotate( disc, thetaDeg );
	return Vector2D( player.x + off.x * zoom / radiusPx, player.y + off.y * zoom / radiusPx );
}

Vector2D PinToRim( const Vector2D &discPos, float radiusPx, float marginPx, bool *pinned )
{
	float limit = radiusPx - marginPx;
	float len = sqrtf( discPos.x * discPos.x + discPos.y * discPos.y );

	if( len > limit && len > 0.0f )
	{
		if( pinned ) *pinned = true;
		return Vector2D( discPos.x / len * limit, discPos.y / len * limit );
	}

	if( pinned ) *pinned = false;
	return discPos;
}

} // namespace MinimapMath

const char *CMinimapZones::SectorName( const Vector2D &p, const Vector2D &worldMins, const Vector2D &worldMaxs )
{
	static const char *names[3][3] =
	{
		{ "North-West", "North", "North-East" },
		{ "West", "Middle", "East" },
		{ "South-West", "South", "South-East" },
	};

	float w = worldMaxs.x - worldMins.x;
	float h = worldMaxs.y - worldMins.y;
	int col = 1, row = 1;

	if( w > 0.0f ) col = (int)floorf(( p.x - worldMins.x ) / w * 3.0f );
	if( h > 0.0f ) row = 2 - (int)floorf(( p.y - worldMins.y ) / h * 3.0f ); // north (+Y) is the top row

	col = col < 0 ? 0 : ( col > 2 ? 2 : col );
	row = row < 0 ? 0 : ( row > 2 ? 2 : row );
	return names[row][col];
}
