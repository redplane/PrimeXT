/*
tf_nav_danger.h - Tactical Force P15cb.5: runtime learning of danger (engine-free)
A sparse store of "heat" per world cell (128 x 128 x 96 u): where players and bots died or were hurt (risk, per victim team) and where a kill was
made from (win, per killer team). The heat decays with play time (half-life one hour by default) so a place that became safe cools down. The store
is keyed to the world, not to a graph, so it serves a waypoint graph and a mesh graph alike and survives a graph change. The file format
(`maps/<map>.tfdanger`) is versioned, checksummed and parsed defensively: anything unexpected is discarded, never trusted.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_nav_types.h"
#include <stdint.h>
#include <unordered_map>
#include <vector>

namespace tf_nav_danger
{
constexpr int kTeams = 3;							// 0 unassigned (free for all, SP), 1 Rebel, 2 Special Force
constexpr float kCellXY = 128.0f, kCellZ = 96.0f;
constexpr int kMaxCells = 8192;
constexpr int kFileVersion = 1;
constexpr uint32_t kMaxFileBytes = 1u << 20;
constexpr int kNoDanger = -2;						// the "team" of an agent that ignores the learned danger (NPCs, human decision 2026-12-22): its links cost nothing extra

struct Params
{
	float halfLife = 3600.0f;		// seconds of play for the heat to halve
	float deathWeight = 1.0f;		// heat of one death in the victim's cell
	float hurtWeight = 0.3f;		// heat of 100 damage taken
	float winWeight = 0.5f;			// heat of one kill in the killer's cell (for the killer's team)
	float heatCap = 6.0f;			// per channel and cell
	float neighbour = 0.3f;			// the share of a neighbour cell (the 8 around in the same floor band) that reads into a point
	float costScale = 1.0f;			// path cost: extra = length * costScale * min( risk, costCap )
	float costCap = 4.0f;
	float minHeat = 0.02f;			// below this a cell is forgotten
};

struct Cell { float risk[kTeams]; float win[kTeams]; };

struct CellKey { int16_t x, y, z; bool operator==( const CellKey &o ) const { return x == o.x && y == o.y && z == o.z; } };
struct CellKeyHash { size_t operator()( const CellKey &k ) const { return (size_t)( (uint32_t)(uint16_t)k.x * 73856093u ^ (uint32_t)(uint16_t)k.y * 19349663u ^ (uint32_t)(uint16_t)k.z * 83492791u ); } };

CellKey KeyOf( const tf_nav::Vec3 &p );
tf_nav::Vec3 CentreOf( const CellKey &k );		// the cell's centre (x, y; z = the cell's floor band middle)
int TeamIndex( int team );					// any int -> 0, 1 or 2 (out of range: 0)

class Store
{
public:
	Store();
	void Clear( void );					// forgets everything (play time back to 0), keeps the params
	void SetParams( const Params &p ) { m_p = p; }
	const Params &GetParams( void ) const { return m_p; }
	void Advance( double seconds );		// play time passes (decay); negative or non-finite is ignored
	double Now( void ) const { return m_now; }

	// events (positions are floor points, feet)
	void AddDeath( const tf_nav::Vec3 &victim, int victimTeam, bool hasKiller, const tf_nav::Vec3 &killer, int killerTeam );
	void AddHurt( const tf_nav::Vec3 &victim, int victimTeam, float damage );

	// the heat read at a point: its cell plus a share of the 8 neighbours. team < 0: the sum over every team's channel
	float Risk( const tf_nav::Vec3 &p, int team ) const;
	float Win( const tf_nav::Vec3 &p, int team ) const;
	float CellRisk( const CellKey &k, int team ) const;			// the decayed heat of one cell (no neighbours)
	// the hottest cells of a team's risk (team < 0: all), strongest first, at most max; returns how many
	int Hottest( int team, CellKey *out, float *heat, int max ) const;

	struct Entry { CellKey key; Cell cell; };
	int Snapshot( std::vector<Entry> &out ) const;			// every cell with its heat decayed to now (cells under minHeat left out)

	int CellCount( void ) const { return (int)m_cells.size(); }
	uint32_t Revision( void ) const { return m_revision; }		// raised by every change
	uint32_t Events( void ) const { return m_events; }
	void Prune( void );					// drops cells under minHeat and the coolest above kMaxCells

	// the extra cost of a link of `length` u whose ends read `risk`
	float LinkExtra( float length, float risk ) const;
	float LinkExtraForTeam( int team, float length, float risk ) const { return team == kNoDanger ? 0.0f : LinkExtra( length, risk ); }

	// ---- the file ----
	struct Key { char mapName[32]; int32_t bspSize; uint64_t bspHash; };
	enum class Check : uint8_t { Valid, Stale, Corrupt };
	enum class Why : uint8_t { None, Magic, FileVersion, MapName, BspSize, BspHash, Counts, Truncated, NonFinite, Checksum, TooBig };
	static constexpr size_t kHeaderBytes = 64, kCellBytes = 6 + 4 * 2 * kTeams, kChecksumBytes = 8;
	void Serialize( const Key &k, std::vector<uint8_t> &out ) const;		// the decayed heat as of now
	// fills this store only when Valid (play time 0); otherwise it is left untouched. Never reads outside data[0..size).
	Check Parse( const uint8_t *data, size_t size, const Key &expected, Why *why );
	static const char *WhyName( Why w );
	static uint64_t Fnv1a64( const uint8_t *data, size_t size, uint64_t seed = 0xcbf29ce484222325ull );

private:
	struct Rec { Cell c; double stamp; };
	void Decay( Rec &r ) const;			// brings the record to now
	const Cell *Read( const CellKey &k, Cell &tmp ) const;
	Params m_p;
	double m_now;
	uint32_t m_revision, m_events;
	std::unordered_map<CellKey, Rec, CellKeyHash> m_cells;
};
}
