/*
tf_bot_route_ambush.h - Tactical Force P15cx.3 (H141, H143, H155, H158): the Rebel route ambush and the zone alarm (engine-free, pure; compiled into both DLLs)
A Rebel bot of a hostage round waits 3-12 m from a route Special Force will take, at a spot that sees at most 15 m down the route (15-40 m only when a route has no shorter spot,
40 m or more is refused), at least 15 m from every hostage start and outside every zone. It opens fire only inside its weapon's useful range (self-defence first). A Rebel bot that sees
a Special Force player leading a hostage within 30 m of a zone raises an alarm and the nearest free Rebel bots go to that zone. Shared with the ghost ambush (task 72).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "bot/tf_bot_weapon_tactics.h"

namespace tf_bot_route_ambush
{
constexpr float kUnitsPerMeter = 39.37f;
constexpr float kSpotMinU = 3.0f * kUnitsPerMeter, kSpotMaxU = 12.0f * kUnitsPerMeter;		// H155: the spot's distance to the route
constexpr float kHostageKeepAwayU = 15.0f * kUnitsPerMeter;					// H141: from every hostage start position
constexpr float kSightPreferU = 15.0f * kUnitsPerMeter, kSightRefuseU = 40.0f * kUnitsPerMeter;	// H155: the sight down the route toward where Special Force come from
constexpr float kSpreadU = 8.0f * kUnitsPerMeter;						// two ambushers' spots at least this apart
constexpr float kMinWeight = 0.1f;								// H158: a route nobody used still counts this much

struct SpotCand
{
	float distToRouteU;	// to the route polyline
	float sightDownRouteU;	// along the route from the spot's projection toward the Special Force side, up to the first blocked sample
	float toHostageStartU;	// to the nearest hostage start position
	bool insideZone;	// in or within 1 m of a rescue zone box
	bool coverNode;		// kNodeCamp
	float nearestMateU;	// to the nearest spot a teammate holds (1e30 none)
};
// < 0 = refused (outside 3-12 m, sight >= 40 m, hostage start < 15 m, inside a zone, a mate within 8 m, any NaN). Else: 2 when sight <= 15 m, 1 when 15-40 m, + 0.5 cover node
// + 0.5 x ( 1 - sight / 40 m ) + 0.25 x nearness to the route inside the band. Every spot that sees at most 15 m scores above every spot that sees 15-40 m (H155).
float SpotScore( const SpotCand &c );
bool SpotPreferred( const SpotCand &c );	// the spot is usable and sees at most 15 m

// the ambushers dealt over the routes: every route one first in weight order (the route with the most Special Force traffic first, ties: the lower index) while bots last, then the route with the
// fewest ambushers per weight (ties: the lower index); a route with no spot gets none and its share goes on. weight = the route's use by Special Force in past rounds (floored at kMinWeight).
// Returns the bots dealt (< bots when no route has a spot).
int DealAmbushers( const float *weight, const bool *routeHasSpot, int routes, int bots, int *outPerRoute );

// ---- H155: the fire gate of an ambusher ----
constexpr float kPistolUsefulM = 20.0f;
float UsefulRangeU( tf_bot::WeaponKind k );	// Shotgun 15 m, Smg 30 m, Pistol 20 m, anything else 1e30 (no gate)
// hold the shot while the target is beyond the weapon's useful range, unless the bot was hit or shot at in the last 2 s (selfDefence), the contact already started (fightStarted) or the target is a hostage (H127)
bool AmbushHoldsFire( tf_bot::WeaponKind k, float targetDistU, bool selfDefence, bool fightStarted, bool targetIsHostage );

// ---- H143: the zone alarm ----
constexpr float kAlarmZoneU = 30.0f * kUnitsPerMeter;	// a Special Force player leading at least one hostage this near a zone
constexpr float kAlarmGapS = 15.0f;			// one alarm per zone per 15 s
constexpr float kAlarmLingerS = 10.0f;			// the answerers stay while the escort is there plus 10 s
bool AlarmRaised( bool seenByOwnSight, bool leadsHostage, float toZoneU, float sinceLastAlarmS );
int AlarmAnswerers( int rebelBotsAlive );		// <= 0: 0; 1-3: 1; 4 or more: 2
struct AnswerCand { float routeToZoneU; bool inFight; bool answering; bool alive; };
// the nearest by route among the living candidates that are not in a fight and not answering; up to `want`; the indices in out, the count returned (a negative or NaN distance counts as very far)
int PickAnswerers( const AnswerCand *c, int n, int want, int *out );
bool AlarmStillOn( float sinceEscortNearS );		// < kAlarmLingerS
// P15cx.10 (H189): the Rebel zone keepers: one per rescue-zone cluster, at most 2, at most half of the living Rebel bots (rounded down), at least 1 with 2 or more Rebel bots; 0 for fewer than 2 bots or no cluster
int KeeperCount( int rebelBots, int zoneClusters );
}
