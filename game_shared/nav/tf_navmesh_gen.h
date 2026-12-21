/*
tf_navmesh_gen.h - Tactical Force P15cb.2: the navigation mesh generator (engine-free; the engine sits behind IWorldQuery)
Original Tactical Force code. Written from the published description of the CS bot navigation mesh
(M. Booth, "The Official Counter-Strike Bot", GDC 2004): sampling the walkable floor, merging samples into areas, linking them.
No ReGameDLL_CS, CS SDK or Source SDK code is used.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_navmesh_types.h"
#include <vector>
#include <unordered_map>
#include <memory>

namespace tf_navmesh_gen
{
enum class Hull : uint8_t { Stand, Crouch };			// 32 x 32 x 72 and 32 x 32 x 36; trace points are the hull centre
struct HullTrace { float fraction; tf_nav::Vec3 end; tf_nav::Vec3 normal; bool startSolid, allSolid; };
enum class Contents : uint8_t { Empty, Solid, Water, Slime, Lava };
struct Box { tf_nav::Vec3 mins, maxs; };
enum class ZoneKind : uint8_t { BombSite, VipZone, Rescue, SpawnT, SpawnCT };
struct Zone { Box box; ZoneKind kind; };

constexpr int kMaxSeeds = 4096, kMaxHazards = 512, kMaxLadderBoxes = 512, kMaxZones = 1024;
constexpr int kMaxSamples = 262144;

class IWorldQuery
{
public:
	virtual ~IWorldQuery() {}
	virtual HullTrace Trace( const tf_nav::Vec3 &start, const tf_nav::Vec3 &end, Hull h ) const = 0;	// hull origin = hull centre
	virtual Contents PointContents( const tf_nav::Vec3 &p ) const = 0;
	virtual int Hazards( Box *out, int max ) const = 0;		// damaging trigger_hurt boxes
	virtual int Ladders( Box *out, int max ) const = 0;		// func_ladder boxes
	virtual int Zones( Zone *out, int max ) const = 0;
	virtual int Seeds( tf_nav::Vec3 *out, int max ) const = 0;	// spawn / armoury origins (hull centres, not yet dropped to the floor)
	// P15cb.3: a point trace (a line, no hull): the distance from `from` along the unit vector `dir` to the first solid, or maxLen when nothing is hit
	virtual float LineLength( const tf_nav::Vec3 &from, const tf_nav::Vec3 &dir, float maxLen ) const = 0;
};

class IClock { public: virtual ~IClock() {} virtual double Seconds( void ) const = 0; };

tf_navmesh::Params ParamsFromMovevars( float stepsize, float gravity );

enum class Phase : uint8_t { Seed, Sample, Merge, Connect, Ladders, Zones, Spots, Done, Failed };
enum class Status : uint8_t { Running, Done, Failed };
enum class FailWhy : uint8_t { None, NoSeed, Empty };

const char *PhaseName( Phase p );		// "seed", "sample", "merge", "connect", "ladders", "zones", "spots", "done", "failed"; "?" out of range

class Job
{
public:
	Job();
	// the world and the clock must outlive the job
	void Begin( const tf_navmesh::Params &p, const IWorldQuery &w, const IClock &c );
	// does whole units of work (one sample, one area, one ladder ...) until the budget is spent; always at least one unit
	Status Step( double budgetSeconds );
	Phase CurrentPhase( void ) const { return m_phase; }
	float Progress( void ) const { return m_progress; }		// 0..1, never decreases
	FailWhy Why( void ) const { return m_why; }
	const tf_navmesh::Mesh &Result( void ) const { return m_mesh; }		// valid after Done; empty after Failed / Abort
	void Abort( void );

private:
	enum : uint8_t { kSCrouch = 1, kSWater = 2 };
	struct Sample { int ix, iy; float z; uint8_t flags; int32_t to[4]; uint8_t kind[4]; int32_t area; };
	struct Floor { float z; uint8_t flags; tf_nav::Vec3 normal; };

	void Unit( void );
	void SetPhase( Phase p );
	void SetProgress( float phaseStart, float phaseWeight, float frac );
	bool FindFloor( float x, float y, float fromZ, float lowZ, const float *lifts, int nLifts, Floor &out ) const;
	bool MoveClear( float x0, float y0, float x1, float y1, float bottomZ, bool crouch ) const;
	int FindSample( int ix, int iy, float z ) const;
	int AddSample( int ix, int iy, float z, uint8_t flags );
	float CellX( int ix ) const { return m_ox + (float)ix * m_p.sampleStep; }
	float CellY( int iy ) const { return m_oy + (float)iy * m_p.sampleStep; }
	void UnitSeed( void );
	void UnitSample( void );
	void UnitMerge( void );
	void UnitConnect( void );
	void UnitLadders( void );
	void UnitZones( void );
	void UnitSpots( void );
	void Finish( void );
	int Walk2( int a, int dir ) const;		// the sample reached by a walk link both ways, or -1

	tf_navmesh::Params m_p;
	const IWorldQuery *m_w;
	const IClock *m_clock;
	Phase m_phase;
	FailWhy m_why;
	float m_progress;
	size_t m_cursor;				// the unit cursor of the current phase
	bool m_entered;					// the current phase's lazy set-up is done
	float m_ox, m_oy;
	std::vector<tf_nav::Vec3> m_seeds;
	std::vector<Box> m_hazards, m_ladderBoxes;
	std::vector<Zone> m_zones;
	std::vector<Sample> m_samples;
	std::unordered_multimap<uint64_t, int> m_cells;
	size_t m_head;
	std::vector<int> m_order;
	std::vector<int> m_areaCells;			// cell sample indices of every area, in area order
	std::vector<uint32_t> m_areaFirst, m_areaCount;
	int m_seedsUsed, m_truncated;
	tf_navmesh::Mesh m_mesh;
	struct SpotState;
	double m_spotSeconds;			// how long the Spots phase took (GenStats::spotSeconds)
	std::shared_ptr<SpotState> m_spot;			// the Spots phase's working state (the candidates of the current area, the spacing hash)
};
}
