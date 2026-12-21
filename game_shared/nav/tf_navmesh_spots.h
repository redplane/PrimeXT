/*
tf_navmesh_spots.h - Tactical Force P15cb.3: tactical spots of the generated navigation mesh (engine-free; the world sits behind IWorldQuery)
Original Tactical Force code. Written from the published description of the CS bot navigation mesh
(M. Booth, "The Official Counter-Strike Bot", GDC 2004): hiding (cover) spots and sniper spots found with line traces.
No ReGameDLL_CS, CS SDK or Source SDK code is used.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_navmesh_gen.h"
#include <unordered_map>

namespace tf_navmesh_spots
{
constexpr int kDirs = 8, kMaxCandidates = 9;

struct SpotParams
{
	float coverReach = 128.0f, sniperMin = 1024.0f, idealMin = 2048.0f, viewMax = 4096.0f, minSpacing = 64.0f;
	float eyeStand = 64.0f, eyeCrouch = 28.0f, inset = 16.0f, centreMinSide = 192.0f;
	int maxCoverPerArea = 2, minBlocked = 4;
};

// what one candidate looked like: the spot flags (SpotFlag bits, 0 = nothing), the blocked directions, the longest view
struct Look { uint8_t flags; int blocked; float longest; };
struct Scored { tf_nav::Vec3 pos; Look look; };

// D1: the 4 corners and the 4 edge midpoints pulled inward (the hull half width; less on a small area), plus the centre when the smaller side
// is at least centreMinSide. Floor points (x, y, the area's floor there); a point within 4 u of an earlier one is dropped. Before the hull-fit test.
int Candidates( const tf_navmesh::Area &a, tf_nav::Vec3 *out, int max, const SpotParams &p = SpotParams());

// D2, D3 from the 8 view lengths (a line trace every 45 degrees from the eye, at most viewMax; a length under coverReach is a blocked direction).
// Cover: at least minBlocked blocked and two of them adjacent (a corner, or a wall with a side). Sniper: cover and a view of at least sniperMin;
// ideal sniper: sniper with two such views or one of at least idealMin. Exposed (display only): at most one blocked and a view of at least sniperMin.
Look Classify( const float viewLen[kDirs], const SpotParams &p = SpotParams());

// the unit vector of direction i (0 = +x, counter-clockwise)
tf_nav::Vec3 Direction( int i );

// false when the hull does not fit at the floor point; else what the candidate looks like from its eye (crouch: the crouched hull and eye)
bool Evaluate( const tf_nav::Vec3 &floorPoint, bool crouch, const tf_navmesh_gen::IWorldQuery &w, const SpotParams &p, Scored &out );

// the floor points already taken, by 64 u cells, to keep the spots apart
class Spacing
{
public:
	void Clear( void ) { m_cells.clear(); }
	void Add( const tf_nav::Vec3 &p );
	bool Near( const tf_nav::Vec3 &p, float r ) const;
private:
	static int64_t Key( int cx, int cy ) { return ( (int64_t)cx << 32 ) ^ (int64_t)(uint32_t)cy; }
	std::unordered_multimap<int64_t, tf_nav::Vec3> m_cells;
};

// the spots an area keeps: cover (and sniper) spots, at most maxCoverPerArea, the most blocked first then the best view, none within minSpacing
// of one in `taken`; and one exposed spot (the longest view) when the area has no cover spot. Appends to out and to taken.
void Select( const Scored *cands, int n, const SpotParams &p, Spacing &taken, uint32_t area, std::vector<tf_navmesh::Spot> &out );

// the whole step for one area (tests and tools): candidates, evaluation, selection; appends to m.spots and sets the area's range. Returns the count.
// `taken` may be null (then the cover spots already in m.spots are used for the spacing).
int SpotsForArea( tf_navmesh::Mesh &m, int area, const tf_navmesh_gen::IWorldQuery &w, const SpotParams &p, Spacing *taken = nullptr );
}
