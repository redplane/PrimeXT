/*
tf_bot_learn.h - Tactical Force P15ci.5d: what the bots of a Zombie match learn about a map's climbs and high-ground trips (engine-free)
One store per map, shared by every bot, kept in maps/<map>.tfclimb (the P15cb.5 file pattern: the BSP's name, size and hash, a version, a checksum; anything unexpected
is discarded). Records: a LinkRec per tight climb link (tries, successes, seconds), a TripRec per (where from, which high spot, countdown or live) with the arrival time in
"seconds at 1 u/s" (so a slow bot expects a longer trip), and a walking factor of the map. Records fade with a half-life of an hour of play and their weight is capped.
The decisions that use them: when to go to a high spot, when to move up, when to give up.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <unordered_map>
#include <vector>

namespace tf_bot_learn
{
constexpr int kClimbModel = 1, kClimbTries = 3, kMaxLinkRecs = 1024, kMaxTripRecs = 4096, kFileVersion = 1;
constexpr float kLearnHalfLifeS = 3600.0f, kWeightCap = 20.0f, kForgetW = 0.05f, kClimbPriorS = 2.0f, kGoMinP = 0.6f, kGiveUpSlackS = 5.0f;
constexpr float kUpgradeQuietS = 15.0f, kLiveTripMaxS = 20.0f, kLivePriorP = 0.8f, kCloseP = 0.15f, kCloseMinW = 6.0f, kReopenS = 180.0f, kClimbLinkMaxS = 12.0f;
constexpr float kWalkFactorMin = 0.8f, kWalkFactorMax = 1.5f;		// the walking factor of the map stays within these (the prior is 1.0)
constexpr float kClosedCostU = 20000.0f, kTripSpeedShare = 0.8f, kStartCellU = 512.0f;
constexpr uint32_t kMaxFileBytes = 1u << 20;

enum class Phase : unsigned char { Countdown = 0, Live };
enum class TripResult : unsigned char { Arrived = 0, GaveUp, Infected, Killed, RoundEnd };
const char *TripResultName( TripResult r );
struct Key3 { int16_t x, y, z; bool operator==( const Key3 &o ) const { return x == o.x && y == o.y && z == o.z; } };
struct LinkKey { Key3 from, to; bool operator==( const LinkKey &o ) const { return from == o.from && to == o.to; } };
struct TripKey { Key3 origin; Key3 dest; Phase phase; unsigned char originKind; bool operator==( const TripKey &o ) const { return origin == o.origin && dest == o.dest && phase == o.phase && originKind == o.originKind; } };	// originKind 0 = a 512 u start cell, 1 = a high spot's floor
struct LinkEstimate { float pTry, pWithinTries, timeS; bool closed; };
struct TripRecView { float w, wOk, meanRunU, sdRunU; };
struct TripEstimate { float T, T80, P; bool fromRecord; };

Key3 FloorKey( float x, float y, float z );		// a floor point rounded to 1 u (the key of a graph node's floor)
Key3 StartCell( float x, float y, float z );		// the 512 u cell of a point
LinkKey MakeLinkKey( const Key3 &from, const Key3 &to );

class Store
{
public:
	Store();
	void Clear( void );
	void Advance( double playS );				// play time passes: negative or non-finite is ignored
	double Now( void ) const { return m_now; }
	void SetHalfLife( float s );				// tests / the test-build cvar; <= 0 = the default
	void AddTry( const LinkKey &k, bool ok, float tryS, int reporter );
	void AddLink( const LinkKey &k, float linkS );		// a link climbed (retries and queue included)
	void AddTrip( const TripKey &k, TripResult r, float runU );		// runU = seconds x run speed (arrivals only)
	void AddWalk( float observedS, float plannedS );
	LinkEstimate Link( const LinkKey &k ) const;
	float WalkFactor( void ) const;
	bool Trip( const TripKey &k, TripRecView &out ) const;
	bool LinkRecord( const LinkKey &k, float &w, float &wOk, int &reporters ) const;
	int LinkCount( void ) const { return (int)m_links.size(); }
	int TripCount( void ) const { return (int)m_trips.size(); }
	uint32_t Revision( void ) const { return m_rev; }
	// the file: Serialize (decayed to now) and Parse; Parse returns false and leaves the store untouched for anything unexpected (why set)
	std::vector<uint8_t> Serialize( const char *map, uint32_t bspSize, uint64_t bspHash ) const;
	bool Parse( const uint8_t *data, size_t size, const char *map, uint32_t bspSize, uint64_t bspHash, const char **why );
	static uint64_t Fnv1a64( const uint8_t *data, size_t size );
	static constexpr size_t kHeaderBytes = 8 + 4 + 4 + 32 + 4 + 8 + 8 + 4 + 4 + 4, kLinkBytes = 6 * 2 + 4 * 6 + 4 + 4 + 4 * 1, kTripBytes = 6 * 2 + 2 + 4 * 6, kWalkBytes = 8, kChecksumBytes = 8;
private:
	struct LinkRec { float w = 0, wOk = 0, wLink = 0, meanTryS = 0, meanLinkS = 0; double stamp = 0, closedUntil = 0; uint8_t rep[4] = { 0, 0, 0, 0 }; };
	struct TripRec { float w = 0, wOk = 0, wInf = 0, meanRunU = 0, s = 0; double stamp = 0; };
	struct KeyHash { size_t operator()( const LinkKey &k ) const; };
	struct TKeyHash { size_t operator()( const TripKey &k ) const; };
	float Factor( double stamp ) const;
	void Bring( LinkRec &r ) const;
	void Bring( TripRec &r ) const;
	static void CapLink( LinkRec &r );
	static void CapTrip( TripRec &r );
	void Prune( void );
	double m_now = 0.0;
	float m_halfLife = kLearnHalfLifeS;
	uint32_t m_rev = 0;
	std::unordered_map<LinkKey, LinkRec, KeyHash> m_links;
	std::unordered_map<TripKey, TripRec, TKeyHash> m_trips;
	float m_walkW = 0, m_walkMean = 1.0f;
	double m_walkStamp = 0;
};

// B3: the trip estimate from the route model and the record of the trip (null = none)
TripEstimate EstimateTrip( float routeCostU, float runSpeed, float walkFactor, const LinkEstimate *links, int nLinks, Phase ph, const TripRecView *rec );
float LinkExtraCostU( const LinkEstimate &e, float runSpeed );		// never negative; kClosedCostU when closed
bool GoNow( float P, float T80, float availS );			// P >= kGoMinP and T80 <= availS; NaN false
bool UpgradeLive( float P, float T80, float quietS );		// BC4: quiet >= 15 s, T80 <= 20 s, P >= kGoMinP
bool GiveUp( float elapsedS, float T80, int triesSpentOnALink );	// BC5: elapsed > T80 + 5 s, or a link spent kClimbTries
}
