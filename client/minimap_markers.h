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
#include "hud_style.h"
#include "tf_hostage_rules.h"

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
	constexpr float	kBorderAt1080 = 4.8f;		// P14u: ring width at 1080 HUD lines (4 px at 900; P14s was 10), scaled with the screen height
	constexpr int	kMinBorderPx = 2;		// P14u (was 4)
	constexpr float	kBorderOverlapPx = 0.0f;	// P14u: the ring starts exactly at the disc edge (was 1)
	constexpr float	kFeatherPx = 1.2f;		// soft outer edge of the ring
	constexpr hud_style::GreyRamp kRingRamp = { 200.0f, 128.0f };	// P14u: lighter, silvery ring (the panels keep 96 -> 32)
	constexpr float	kRingFeatherFrac = 0.4f;	// the outer feather is at most this fraction of the ring width (a 2 px ring keeps 1.2 px of body)
	constexpr float	kRingOpacity = 0.45f;		// P14u: ring opacity, carried by the ring texture alpha (the TriAPI ignores vertex alpha)
	constexpr float	kPinGapPx = 3.0f;		// marker margin when pinned to the rim
	// P15by.1: marker colours (RGB 0..1): teammates blue, enemies red
	constexpr float	kTeammateRgb[3] = { 0.25f, 0.55f, 1.0f };
	constexpr float	kEnemyRgb[3] = { 0.95f, 0.18f, 0.15f };
	// P15cq.7 (H75): a hostage is a light-yellow square with a white outline and a dark figure: team neutral, unlike the blue dot, the red diamond and the red-orange C4 square
	constexpr float	kHostageRgb[3] = { 1.0f, 0.92f, 0.45f };
	// P15cv.4 (C3): a rescue zone is a green outlined area in its real shape (2 px outline, 20 % fill of the same green), drawn under the markers
	constexpr float	kRescueZoneRgb[3] = { 60.0f / 255.0f, 220.0f / 255.0f, 90.0f / 255.0f };
	constexpr float	kRescueZoneFill = 0.20f;
	constexpr float	kRescueZoneLinePx = 2.0f;
	constexpr int	kRescueCircleSegments = 24;
	constexpr int	kMaxZonePolyVerts = 24;
	// the XY footprint of a zone in world units, counter-clockwise: Brush and Point = the 4 corners of its box, SpawnFallback = a circle of kSpawnRescueRadius round the box centre
	// (kRescueCircleSegments points). Returns the number of points written (0 for a bad argument).
	int		ZonePolygon( const tf_hostage_rules::Zone &z, Vector2D *out, int cap );
	constexpr int	kRadarBgR = 10, kRadarBgG = 15, kRadarBgB = 23;	// = the compose shader VOID_COLOR
	constexpr int	kRadarBgAlpha = 255;		// opaque

	float		Diameter( float sizeCvar, int screenH );	// sizeCvar <= 0: 0.24 * screenH; bounded 128..480
	int		BorderWidth( int screenH );			// max( kMinBorderPx, round( kBorderAt1080 * screenH / 1080 ))
	struct RadarLayout { float R, cx, cy, ringInner, ringOuter; int borderPx; };
	RadarLayout	Layout( float diameter, int borderPx );
	float		BorderGreyAt( const RadarLayout &L, float y, const hud_style::GreyRamp &ramp = kRingRamp );	// 0..255: hud_style::GradientGrey over the ring's height
	// ring cross-section alpha 0..1 at distFromOuterPx (0 at the outer edge, borderPx at the inner edge): opacity * min( 1, d / feather ), feather = min( kFeatherPx, kRingFeatherFrac * borderPx ),
	// 0 for d <= 0 or d > borderPx; opacity clamped to [0, 1]. No feather at the inner edge (it meets the opaque disc).
	float		RingProfileAlpha( float distFromOuterPx, int borderPx, float opacity );
}

#include <vector>

enum class MinimapMarkerType { Teammate, SpottedEnemy, Objective, Bomb, Hostage };	// Bomb (P15i): the C4, carried (on the carrier's marker), dropped or planted

struct MinimapMarker
{
	MinimapMarkerType	type;
	int			entindex;	// 0 for objectives
	Vector			origin;
	char			label[4];	// objective letter ("A", "B", ...), empty otherwise
	bool			isBombSite;	// P15b: func_bomb_target / info_bomb_target (shown only in bomb defuse), not info_tf_objective
	unsigned char		bombKind;	// P15i: tf_bomb_rules::BombKind (1 carried, 2 dropped, 3 planted) for a Bomb marker, 0 for the others
	bool			onEnemy;	// P15i: a carried bomb on a spotted enemy's diamond (Special Force view), not on a teammate's dot
	bool			isLocal;	// P15i: a Bomb marker of the local player (he carries it): drawn at the disc centre
	bool			lastKnown;	// P15by.1: an enemy heard firing: frozen at the firing position (the message origin, never the entity origin)
	bool			tracked;	// P15cs.3: a live enemy a living nemesis tracks (flags exactly SPOTTED): drawn at any distance, pinned to the rim when out of range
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
	// P15i: the bomb entries of the radar list become Bomb markers only in bomb defuse (the same SetBombSiteMode switch; off for a fresh object, so the
	// bomb bits of a message are ignored until the server says bomb defuse). Unknown bits stay ignored.
	// P15b (design 3.5): bomb sites are returned only in bomb defuse. mode = the TFMode wire value (tf_game_mode::Mode, 1 = bomb defuse).
	// A fresh object shows them (the world parse and its tests); the HUD hides them until the server says bomb defuse.
	// Applied at read time: no re-parse, the letters of the kept badges do not change.
	void SetBombSiteMode( int mode ) { SetModeObjectives( mode ); }	// the P15b name, kept
	// P15cv.4: the mode also decides the rescue zones: shown in hostage rescue (mode 7) for both teams and spectators, hidden in every other mode
	void SetModeObjectives( int mode );
	const std::vector<tf_hostage_rules::Zone> &RescueZones() const { return m_showRescueZones ? m_zones : m_noZones; }
	int  NumRescueZones() const { return m_showRescueZones ? (int)m_zones.size() : 0; }
	int  NumObjectives() const { return (int)m_visible.size(); }
	int  NumRadar() const { return (int)m_radar.size(); }
	const std::vector<MinimapMarker> &Objectives() const { return m_visible; }
private:
	void RefreshVisible( bool log );
	void LogBombEntries();
	int m_loggedBombKind = -1;
	int m_loggedHostages = -1;	// P15cq.7: hostage entries of the last logged list
	int m_loggedPlayers = -1;	// P15by.1: teammates * 1000 + enemies of the last logged list
	bool m_showBombSites = true;
	bool m_showBombRadar = false;
	bool m_showRescueZones = false;
	int m_zoneBrush = 0, m_zonePoint = 0, m_zoneFallback = 0;
	std::vector<tf_hostage_rules::Zone> m_zones, m_noZones;	// P15cv.4: built from the entity lump with the server's own rule (tf_hostage_rules::BuildZones)
	struct RadarEntry { int entindex; int flags; Vector origin; };
	std::vector<MinimapMarker> m_objectives;	// every parsed objective, in lump order
	std::vector<MinimapMarker> m_visible;		// m_objectives after the bomb-site mode filter
	std::vector<RadarEntry> m_radar;
};

extern CMinimapMarkers g_MinimapMarkers;

#endif // MINIMAP_MARKERS_H
