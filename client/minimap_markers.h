/*
minimap_markers.h - minimap maths, marker data (Tactical Force P9)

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
	int		BandIndex( float feetZ, float worldMinZ, float step );
	bool		KeepBand( int band, float feetZ, float worldMinZ, float step, float hysteresis );
	Vector2D	WorldToUV( const Vector2D &w, const MinimapFrame &f );
	// world point -> disc offset in pixels (x right, y up); thetaDeg is the map rotation
	Vector2D	WorldToDisc( const Vector2D &w, const Vector2D &player, float thetaDeg, float zoom, float radiusPx );
	// disc offset in pixels -> world point (inverse of WorldToDisc)
	Vector2D	DiscToWorld( const Vector2D &disc, const Vector2D &player, float thetaDeg, float zoom, float radiusPx );
	Vector2D	PinToRim( const Vector2D &discPos, float radiusPx, float marginPx, bool *pinned );

	// P14s: radar layout and border style (pure, self-tested). All values are HUD pixels.
	constexpr float	kMarginPx = 16.0f;		// gap from the screen corner
	constexpr float	kBorderAt1080 = 10.0f;		// ring width at 1080 HUD lines, scaled with the screen height
	constexpr int	kMinBorderPx = 4;
	constexpr float	kBorderOverlapPx = 1.0f;	// the ring starts this far inside the map disc
	constexpr float	kPinGapPx = 3.0f;		// marker margin when pinned to the rim
	constexpr int	kRadarBgR = 10, kRadarBgG = 15, kRadarBgB = 23;	// = the compose shader VOID_COLOR
	constexpr int	kRadarBgAlpha = 255;		// opaque

	float		Diameter( float sizeCvar, int screenH );	// sizeCvar <= 0: 0.24 * screenH; bounded 128..480
	int		BorderWidth( int screenH );			// max( kMinBorderPx, round( kBorderAt1080 * screenH / 1080 ))
	struct RadarLayout { float R, cx, cy, ringInner, ringOuter; int borderPx; };
	RadarLayout	Layout( float diameter, int borderPx );
	float		BorderGreyAt( const RadarLayout &L, float y );	// 0..255: hud_style::GradientGrey over the ring's height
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

#define MINIMAP_MAX_RADAR_ENTRIES	64
#define MINIMAP_RADAR_ENTRY_SIZE	9	// short entindex, byte flags, 3 x short origin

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

#endif // MINIMAP_MARKERS_H
