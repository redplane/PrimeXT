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

#include <vector>

enum class MinimapMarkerType { Teammate, SpottedEnemy, Objective };

struct MinimapMarker
{
	MinimapMarkerType	type;
	int			entindex;	// 0 for objectives
	Vector			origin;
	char			label[4];	// objective letter ("A", "B", ...), empty otherwise
};

// a func_tf_zone brush: a named box
struct MinimapZone
{
	Vector	mins, maxs;
	char	name[48];
};

#define MINIMAP_MAX_RADAR_ENTRIES	64
#define MINIMAP_RADAR_ENTRY_SIZE	9	// short entindex, byte flags, 3 x short origin

class CMinimapZones
{
public:
	// 3x3 compass sector of the world rectangle ("North-West", "North", ..., "Middle")
	static const char *SectorName( const Vector2D &p, const Vector2D &worldMins, const Vector2D &worldMaxs );

	// func_tf_zone brushes (key zonename), from the BSP entity lump
	void ParseWorldEntities( const char *entities, const dmodel_t *submodels, int numSubmodels, const Vector2D &worldMins, const Vector2D &worldMaxs );
	// 1. the smallest zone that contains the feet, 2. "Bombsite X" within 384 units of an objective, 3. the compass sector
	const char *Resolve( const Vector &feet, const std::vector<MinimapMarker> &objectives ) const;
	void Reset();
private:
	std::vector<MinimapZone> m_zones;
	Vector2D m_worldMins, m_worldMaxs;
	mutable char m_name[64];
};

class CMinimapMarkers
{
public:
	// objectives: func_bomb_target (*N brush, centre of its bounds), info_bomb_target, info_tf_objective (key label)
	void ParseWorldEntities( const char *entities, const dmodel_t *submodels, int numSubmodels );
	// TFRadar message payload: byte count, then count x (short entindex, byte flags, 3 x short origin)
	int  ParseRadar( const byte *data, int size );
	int  MsgFunc_TFRadar( const char *name, int size, void *buf );
	// objectives plus the latest radar list (the PVS entity origin replaces the radar origin when it is newer)
	void Collect( std::vector<MinimapMarker> &out ) const;
	void Reset();
	int  NumObjectives() const { return (int)m_objectives.size(); }
	int  NumRadar() const { return (int)m_radar.size(); }
	const std::vector<MinimapMarker> &Objectives() const { return m_objectives; }
private:
	struct RadarEntry { int entindex; int flags; Vector origin; };
	std::vector<MinimapMarker> m_objectives;
	std::vector<RadarEntry> m_radar;
};

extern CMinimapMarkers g_MinimapMarkers;
extern CMinimapZones g_MinimapZones;

#endif // MINIMAP_MARKERS_H
