/*
minimap_markers.h - minimap maths, zone names and marker data (Tactical Force P9)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#ifndef MINIMAP_MARKERS_H
#define MINIMAP_MARKERS_H

#include "gl_minimap.h"

// pure helper maths: world north = +Y, east = +X, bearing 0 = north, 90 = east
namespace MinimapMath
{
	float		BearingFromYaw( float yawDeg );			// (90 - yaw) mod 360
	const char	*Cardinal8( float bearingDeg );			// "N","NE",...
	int		BandIndex( float feetZ, float worldMinZ, float step );
	bool		KeepBand( int band, float feetZ, float worldMinZ, float step, float hysteresis );
	Vector2D	WorldToUV( const Vector2D &w, const MinimapFrame &f );
	// world point -> disc offset in pixels (x right, y up); thetaDeg is the map rotation
	Vector2D	WorldToDisc( const Vector2D &w, const Vector2D &player, float thetaDeg, float zoom, float radiusPx );
	// disc offset in pixels -> world point (inverse of WorldToDisc)
	Vector2D	DiscToWorld( const Vector2D &disc, const Vector2D &player, float thetaDeg, float zoom, float radiusPx );
	Vector2D	PinToRim( const Vector2D &discPos, float radiusPx, float marginPx, bool *pinned );
}

class CMinimapZones
{
public:
	// 3x3 compass sector of the world rectangle ("North-West", "North", ..., "Middle")
	static const char *SectorName( const Vector2D &p, const Vector2D &worldMins, const Vector2D &worldMaxs );
};

#endif // MINIMAP_MARKERS_H
