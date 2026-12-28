/*
tf_navmesh_types.h - Tactical Force P15cb.1: navigation mesh data model (engine-free)
Original Tactical Force code. Written from the published description of the CS bot navigation mesh
(M. Booth, "The Official Counter-Strike Bot", GDC 2004); no ReGameDLL_CS, CS SDK or Source SDK code is used.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_nav_types.h"
#include <vector>

namespace tf_navmesh
{
constexpr int kFileVersion = 2;						// 2 (P15cb.4): a connection carries its crossing points
constexpr int kGeneratorVersion = 5;				// bump when the generator's output changes (P15cb.2, P15cb.3: 4 = tactical spots; P15cm.9: 5 = doors are walked through)
constexpr int kMaxAreas = 65535, kMaxConnections = 1048576, kMaxLadders = 1024, kMaxSpots = 65535;
constexpr uint32_t kMaxFileBytes = 32u * 1024u * 1024u;

enum AreaAttr : uint16_t
{
	kAreaCrouch = 1u << 0, kAreaWater = 1u << 1, kAreaBombSite = 1u << 2, kAreaVipZone = 1u << 3,
	kAreaRescue = 1u << 4, kAreaSpawnT = 1u << 5, kAreaSpawnCT = 1u << 6
};
enum class ConnKind : uint8_t { Walk = 0, JumpUp = 1, Drop = 2, Ladder = 3, CrouchJump = 4 };	// CrouchJump (P15cb.6): a ledge above the standing jump, up to jump + 18 (a duck in the air lifts the feet)
enum SpotFlag : uint8_t { kSpotCover = 1u << 0, kSpotSniper = 1u << 1, kSpotIdealSniper = 1u << 2, kSpotExposed = 1u << 3 };

// z: corner floor heights nw, ne, se, sw. The index of an area in Mesh::areas is its id.
struct Area { tf_nav::Vec3 lo, hi; float z[4]; uint16_t attrs; uint32_t firstConn, connCount, firstSpot, spotCount; };
// outPos / inPos (when hasPos): the feet of the sample pair the link was found at, on the floor of `from` and of `to`: where a jump or a drop really starts
struct Connection { uint32_t from, to; ConnKind kind; float dz; tf_nav::Vec3 outPos, inPos; uint8_t hasPos; };
struct Ladder { tf_nav::Vec3 bottom, top; uint32_t bottomArea, topArea; };
struct Spot { tf_nav::Vec3 pos; uint8_t flags; uint32_t area; };
struct Params { float sampleStep, stepHeight, jumpUp, maxDrop, minNormalZ, standHeight, crouchHeight, halfWidth; int maxAreaSamples; float crouchJumpUp; };
struct GenStats { int samples, areas, connections, jumpUp, drops, ladders, crouch, water, spots, seeds, truncated, crouchJumps; float seconds; float spotSeconds; };

struct Mesh
{
	std::vector<Area> areas;
	std::vector<Connection> conns;
	std::vector<Ladder> ladders;
	std::vector<Spot> spots;
	GenStats stats;
	Mesh() : stats() {}
	void Clear( void ) { areas.clear(); conns.clear(); ladders.clear(); spots.clear(); stats = GenStats(); }
};

// centre x, y; z = mean of the 4 corners
inline tf_nav::Vec3 AreaCentre( const Area &a )
{
	return tf_nav::MakeVec3(( a.lo.x + a.hi.x ) * 0.5f, ( a.lo.y + a.hi.y ) * 0.5f, ( a.z[0] + a.z[1] + a.z[2] + a.z[3] ) * 0.25f );
}

// bilinear over the corners (nw = lo.x, hi.y; ne = hi.x, hi.y; se = hi.x, lo.y; sw = lo.x, lo.y), clamped to the rectangle
inline float AreaFloorZ( const Area &a, float x, float y )
{
	const float w = a.hi.x - a.lo.x, h = a.hi.y - a.lo.y;
	float u = w > 0.0f ? ( x - a.lo.x ) / w : 0.5f;
	float v = h > 0.0f ? ( y - a.lo.y ) / h : 0.5f;
	u = u < 0.0f ? 0.0f : ( u > 1.0f ? 1.0f : u );
	v = v < 0.0f ? 0.0f : ( v > 1.0f ? 1.0f : v );
	const float north = a.z[0] + ( a.z[1] - a.z[0] ) * u;	// y = hi
	const float south = a.z[3] + ( a.z[2] - a.z[3] ) * u;	// y = lo
	return south + ( north - south ) * v;
}
}
