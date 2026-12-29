/*
tf_bot_zombie.cpp - Tactical Force P15ci.5: the human-side bots of a Zombie match (see tf_bot_zombie.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_zombie.h"
#include "tf_bot_profile.h"
#include "weapons/tf_trigger_mode.h"

namespace tf_bot
{
const char *ZombieTraitName( Personality p )
{
	return TraitName( p );		// P15cj.1: the one trait naming lives in tf_bot_profile
}

const char *HumanRoleName( HumanRole r )
{
	return r == HumanRole::Hunter ? "hunter" : r == HumanRole::Holder ? "holder" : "none";
}

Personality DriftedTrait( Personality base, int infectedRounds )
{
	return ( base == Personality::Normal && infectedRounds >= kDriftInfectedRounds ) ? Personality::Careful : base;
}

float CampSpotScore( float heightAboveSpawnU, int approaches, float pathU, float countdownLeft, float runSpeed )
{
	if( !( heightAboveSpawnU == heightAboveSpawnU ) || !( pathU == pathU ) || !( countdownLeft == countdownLeft ) || !( runSpeed == runSpeed ) || approaches < 0 || pathU < 0.0f || runSpeed <= 0.0f || countdownLeft <= 0.0f )
		return -1.0f;
	const float travel = pathU / runSpeed;
	if( travel > countdownLeft )
		return -1.0f;
	float h = heightAboveSpawnU < 0.0f ? 0.0f : ( heightAboveSpawnU > kCampHeightCapU ? kCampHeightCapU : heightAboveSpawnU );
	const int a = approaches > kCampApproachCap ? kCampApproachCap : approaches;
	return 0.1f + h / kCampHeightStepU + (float)( kCampApproachCap - a ) + ( 1.0f - travel / countdownLeft ) * 2.0f;
}

bool IsGrouped( int matesWithinRadius )
{
	return matesWithinRadius >= kGroupedMates;
}

bool BackAway( float nearestZombieU, bool floorBehind, bool zombieBehindWithin4m )
{
	if( !( nearestZombieU == nearestZombieU ) || nearestZombieU < 0.0f )
		return false;
	return nearestZombieU < kBackAwayM * kUnitsPerMeter && floorBehind && !zombieBehindWithin4m;
}

ModeWant ZombieModeWant( WeaponKind k, bool grouped, int mask, float roll )
{
	ModeWant w = { 0, 0 };
	if( k != WeaponKind::Rifle && k != WeaponKind::Smg )
		return w;
	if( grouped )
	{
		if( mask & tf_trigger::kFullAuto )
			w.mode = tf_trigger::kFullAuto;
		return w;
	}
	if( mask & tf_trigger::kBurst )
		w.mode = tf_trigger::kBurst;
	else if( mask & tf_trigger::kSemi )
		w.mode = tf_trigger::kSemi;
	else if( mask & tf_trigger::kFullAuto )
	{
		w.mode = tf_trigger::kFullAuto;
		w.shortBurst = ( roll == roll && roll < 0.5f ) ? kShortBurstMin : kShortBurstMax;
	}
	return w;
}

bool GrenadeHumanGuard( const float *humanDistU, int n, float radiusU )
{
	for( int i = 0; humanDistU && i < n; i++ )
		if( !( humanDistU[i] == humanDistU[i] ) || humanDistU[i] <= radiusU )
			return false;
	return true;
}

int MakeGroups( const GroupPos *p, int n, int *group )
{
	if( !p || !group || n <= 0 )
		return 0;
	for( int i = 0; i < n; i++ )
		group[i] = -1;
	int groups = 0;
	for( int i = 0; i < n; i++ )
	{
		if( group[i] >= 0 )
			continue;
		group[i] = groups;
		for( int m = 1; m < kGroupMax; m++ )
		{
			int best = -1;
			float bestD = 0.0f;
			for( int j = 0; j < n; j++ )
			{
				if( group[j] >= 0 )
					continue;
				const float dx = p[j].x - p[i].x, dy = p[j].y - p[i].y, dz = p[j].z - p[i].z;
				const float d = dx * dx + dy * dy + dz * dz;
				if( best < 0 || d < bestD )
				{
					best = j;
					bestD = d;
				}
			}
			if( best < 0 )
				break;
			group[best] = groups;
		}
		groups++;
	}
	return groups;
}

bool MeetingCentre( const GroupPos *p, int n, int seed, int mates, GroupPos &centre, int *used )
{
	if( !p || n <= 0 || seed < 0 || seed >= n || mates < 1 || mates > n - 1 || mates > kGroupMax - 1 )
		return false;
	bool taken[64] = {};
	if( n > 64 )
		return false;
	taken[seed] = true;
	float sx = p[seed].x, sy = p[seed].y, sz = p[seed].z;
	for( int m = 0; m < mates; m++ )
	{
		int best = -1;
		float bestD = 0.0f;
		for( int j = 0; j < n; j++ )
		{
			if( taken[j] )
				continue;
			const float dx = p[j].x - p[seed].x, dy = p[j].y - p[seed].y, dz = p[j].z - p[seed].z;
			const float d = dx * dx + dy * dy + dz * dz;
			if( !( d == d ))
				return false;
			if( best < 0 || d < bestD )
			{
				best = j;
				bestD = d;
			}
		}
		if( best < 0 )
			return false;
		taken[best] = true;
		sx += p[best].x;
		sy += p[best].y;
		sz += p[best].z;
	}
	const float k = 1.0f / (float)( mates + 1 );
	if( !( sx == sx ) || !( sy == sy ) || !( sz == sz ))
		return false;
	centre = { sx * k, sy * k, sz * k };
	if( used )
		*used = mates + 1;
	return true;
}

float SpotBudgetU( float runSpeed, float left )
{
	if( !( runSpeed == runSpeed ) || !( left == left ) || runSpeed <= 0.0f || left <= kSpotStartupS )
		return 0.0f;
	return runSpeed * kSpotTravelShare * ( left - kSpotStartupS );
}

bool ArrivedAtPlace( float distU, float speedU, float blockedForS, float arriveU )
{
	if( !( distU == distU ) || distU < 0.0f )
		return false;
	if( distU <= arriveU )
		return true;
	return speedU == speedU && blockedForS == blockedForS && distU <= kBlockedArriveM * kUnitsPerMeter && speedU < kBlockedSpeedU && blockedForS >= kBlockedArriveS;
}

int AssignSpots( const float *cost, int nBots, int nCands, const GroupPos *cand, const float *score, const float *budget, int maxPerSpot, float sep, const GroupPos *taken, int nTaken, int *spotOf )
{
	if( !cost || !cand || !score || !budget || !spotOf || nBots <= 0 || nCands <= 0 || maxPerSpot <= 0 || nBots > 64 || nCands > 1024 )
		return 0;
	enum { kMaxUsed = 128 };
	GroupPos used[kMaxUsed];
	int nUsed = 0;
	for( int i = 0; taken && i < nTaken && nUsed < kMaxUsed; i++ )
		used[nUsed++] = taken[i];
	bool candUsed[1024];
	for( int c = 0; c < nCands; c++ )
		candUsed[c] = false;
	for( int b = 0; b < nBots; b++ )
		if( spotOf[b] >= 0 && spotOf[b] < nCands )
			candUsed[spotOf[b]] = true;
	int assigned = 0;
	for( ;; )
	{
		int best = -1, bestN = 0;
		for( int c = 0; c < nCands; c++ )
		{
			if( candUsed[c] || !( score[c] == score[c] ) || score[c] < 0.0f )
				continue;
			bool near = false;
			for( int u = 0; u < nUsed && !near; u++ )
			{
				const float dx = cand[c].x - used[u].x, dy = cand[c].y - used[u].y, dz = cand[c].z - used[u].z;
				near = dx * dx + dy * dy + dz * dz < sep * sep;
			}
			if( near )
				continue;
			int n = 0;
			for( int b = 0; b < nBots; b++ )
			{
				const float k = cost[b * nCands + c];
				if( spotOf[b] < 0 && k == k && k >= 0.0f && k <= budget[b] )
					n++;
			}
			if( n > maxPerSpot )
				n = maxPerSpot;
			if( n > bestN || ( n == bestN && n > 0 && score[c] > score[best] ))
			{
				best = c;
				bestN = n;
			}
		}
		if( best < 0 )
			break;
		// the cheapest routes first
		for( int k = 0; k < bestN; k++ )
		{
			int pick = -1;
			float pickCost = 0.0f;
			for( int b = 0; b < nBots; b++ )
			{
				const float v = cost[b * nCands + best];
				if( spotOf[b] < 0 && v == v && v >= 0.0f && v <= budget[b] && ( pick < 0 || v < pickCost ))
				{
					pick = b;
					pickCost = v;
				}
			}
			if( pick < 0 )
				break;
			spotOf[pick] = best;
			assigned++;
		}
		candUsed[best] = true;
		if( nUsed < kMaxUsed )
			used[nUsed++] = cand[best];
	}
	return assigned;
}

// ---- P15ci.5c ----
float OverlookDropU( const float *drops, int n )
{
	float best = 0.0f;
	for( int i = 0; drops && i < n; i++ )
		if( drops[i] == drops[i] && drops[i] > best )
			best = drops[i];
	return best;
}

bool HasRoom( int with, int tested )
{
	return tested > 0 && with >= 0 && with <= tested && with >= kRoomMinPoints;
}

float WaysIn( int walkLinksIn, int jumpLinksIn )
{
	if( walkLinksIn < 0 || jumpLinksIn < 0 )
		return -1.0f;
	return (float)walkLinksIn + kJumpWayWeight * (float)jumpLinksIn;
}

bool FewWaysIn( float ways )
{
	return ways == ways && ways >= 0.0f && ways <= kHighWaysMax;
}

float HighGroundScore( float drop, float ways )
{
	if( !( drop == drop ) || !( ways == ways ) || drop < kHighGroundMinU || ways < 0.0f )
		return -1.0f;
	const float d = drop > kHighDropCapU ? kHighDropCapU : drop;
	const float w = ways > kWaysCap ? kWaysCap : ways;
	return d / kCampHeightStepU + ( kWaysCap - w );
}

int AssignHighSpots( const float *cost, int nBots, int nCands, const GroupPos *cand, const float *score, const float *budget, int maxPerSpot, float sep, const GroupPos *taken, int nTaken, int *spotOf )
{
	if( !cost || !cand || !score || !budget || !spotOf || nBots <= 0 || nCands <= 0 || maxPerSpot <= 0 || nBots > 64 || nCands > 1024 )
		return 0;
	enum { kMaxUsed = 128 };
	GroupPos used[kMaxUsed];
	int nUsed = 0;
	for( int i = 0; taken && i < nTaken && nUsed < kMaxUsed; i++ )
		used[nUsed++] = taken[i];
	bool candUsed[1024];
	for( int c = 0; c < nCands; c++ )
		candUsed[c] = false;
	for( int b = 0; b < nBots; b++ )
		if( spotOf[b] >= 0 && spotOf[b] < nCands )
			candUsed[spotOf[b]] = true;
	int assigned = 0;
	for( ;; )
	{
		// the best score first, among the spots at least one free bot reaches
		int best = -1;
		for( int c = 0; c < nCands; c++ )
		{
			if( candUsed[c] || !( score[c] == score[c] ) || score[c] < 0.0f || ( best >= 0 && score[c] <= score[best] ))
				continue;
			bool near = false;
			for( int u = 0; u < nUsed && !near; u++ )
			{
				const float dx = cand[c].x - used[u].x, dy = cand[c].y - used[u].y, dz = cand[c].z - used[u].z;
				near = dx * dx + dy * dy + dz * dz < sep * sep;
			}
			if( near )
				continue;
			bool reached = false;
			for( int b = 0; b < nBots && !reached; b++ )
			{
				const float k = cost[b * nCands + c];
				reached = spotOf[b] < 0 && k == k && k >= 0.0f && k <= budget[b];
			}
			if( reached )
				best = c;
		}
		if( best < 0 )
			break;
		for( int k = 0; k < maxPerSpot; k++ )
		{
			int pick = -1;
			float pickCost = 0.0f;
			for( int b = 0; b < nBots; b++ )
			{
				const float v = cost[b * nCands + best];
				if( spotOf[b] < 0 && v == v && v >= 0.0f && v <= budget[b] && ( pick < 0 || v < pickCost ))
				{
					pick = b;
					pickCost = v;
				}
			}
			if( pick < 0 )
				break;
			spotOf[pick] = best;
			assigned++;
		}
		candUsed[best] = true;
		if( nUsed < kMaxUsed )
			used[nUsed++] = cand[best];
	}
	return assigned;
}

int AssignNearestHighSpots( const float *costS, int nBots, int nCands, const GroupPos *cand, const float *score, const float *availS, int maxPerSpot, float sep, const GroupPos *taken, int nTaken, int *spotOf )
{
	if( !costS || !cand || !score || !availS || !spotOf || nBots <= 0 || nCands <= 0 || maxPerSpot <= 0 || nBots > 64 || nCands > 1024 )
		return 0;
	enum { kMaxUsed = 128 };
	GroupPos used[kMaxUsed];
	int nUsed = 0;
	for( int i = 0; taken && i < nTaken && nUsed < kMaxUsed; i++ )
		used[nUsed++] = taken[i];
	bool candUsed[1024];
	for( int c = 0; c < nCands; c++ )
		candUsed[c] = false;
	for( int b = 0; b < nBots; b++ )
		if( spotOf[b] >= 0 && spotOf[b] < nCands )
			candUsed[spotOf[b]] = true;
	auto Reaches = [&]( int b, int c ) { const float k = costS[b * nCands + c]; return spotOf[b] < 0 && k == k && k >= 0.0f && k <= availS[b]; };
	int assigned = 0;
	for( ;; )
	{
		// the cheapest pair (the nearest spot of a bot, in seconds) first; a better score wins an equal cost
		int bb = -1, bc = -1;
		for( int c = 0; c < nCands; c++ )
		{
			if( candUsed[c] || !( score[c] == score[c] ) || score[c] < 0.0f )
				continue;
			bool near = false;
			for( int u = 0; u < nUsed && !near; u++ )
			{
				const float dx = cand[c].x - used[u].x, dy = cand[c].y - used[u].y, dz = cand[c].z - used[u].z;
				near = dx * dx + dy * dy + dz * dz < sep * sep;
			}
			if( near )
				continue;
			for( int b = 0; b < nBots; b++ )
			{
				if( !Reaches( b, c ))
					continue;
				const float k = costS[b * nCands + c];
				if( bb < 0 || k < costS[bb * nCands + bc] || ( k == costS[bb * nCands + bc] && score[c] > score[bc] ))
				{
					bb = b;
					bc = c;
				}
			}
		}
		if( bb < 0 )
			break;
		spotOf[bb] = bc;
		assigned++;
		for( int k = 1; k < maxPerSpot; k++ )
		{
			int pick = -1;
			for( int b = 0; b < nBots; b++ )
				if( Reaches( b, bc ) && ( pick < 0 || costS[b * nCands + bc] < costS[pick * nCands + bc] ))
					pick = b;
			if( pick < 0 )
				break;
			spotOf[pick] = bc;
			assigned++;
		}
		candUsed[bc] = true;
		if( nUsed < kMaxUsed )
			used[nUsed++] = cand[bc];
	}
	return assigned;
}

bool KeepWalkingToSpot( float sinceEndS )
{
	return sinceEndS == sinceEndS && sinceEndS >= 0.0f && sinceEndS < kLateWalkS;
}

float HuntQuietFor( Personality p )
{
	return p == Personality::Rusher ? kHuntQuietS : kNeverHunt;
}

bool HuntDue( Personality p, float quietS, bool settled, float override )
{
	const float need = ( override == override && override > 0.0f ) ? override : HuntQuietFor( p );
	return settled && quietS == quietS && need >= 0.0f && p == Personality::Rusher && quietS >= need;
}

bool HuntOver( bool targetAlive, bool fought, float sinceSeenS, float huntAgeS )
{
	if( !targetAlive )
		return true;
	if( !fought )
		return huntAgeS == huntAgeS && huntAgeS >= kHuntGiveUpS;		// never got to fight: no route to the target, or a long way round
	return sinceSeenS == sinceSeenS && sinceSeenS >= kHuntOverLostS;
}

// ---- P15ci.6 ----
ZombiePhase ZombiePhaseFor( int zombiesAlive, int livingPlayers, ZombiePhase previous )
{
	const int z = zombiesAlive < 0 ? 0 : zombiesAlive, n = livingPlayers < 0 ? 0 : livingPlayers;
	if( n <= 0 )
		return ZombiePhase::Surprise;
	const float line = kSwarmShare * (float)n;
	if( previous == ZombiePhase::Swarm )
		return (float)z < line - 1.0f ? ZombiePhase::Surprise : ZombiePhase::Swarm;
	return (float)z >= line ? ZombiePhase::Swarm : ZombiePhase::Surprise;
}

const char *ZombiePhaseName( ZombiePhase p )
{
	return p == ZombiePhase::Swarm ? "swarm" : "surprise";
}

const char *ZombieStateName( ZombieState s )
{
	switch( s )
	{
	case ZombieState::Roam: return "roam";
	case ZombieState::Stalk: return "stalk";
	case ZombieState::Rush: return "rush";
	case ZombieState::Flee: return "flee";
	case ZombieState::Heal: return "heal";
	case ZombieState::LastStand: return "laststand";
	}
	return "?";
}

namespace
{
float PathKey( float p )
{
	return ( p == p && p >= 0.0f ) ? p : 1e30f;
}
}

int PickIsolatedHuman( const HumanSeen *h, int n )
{
	int best = -1;
	for( int i = 0; h && i < n; i++ )
	{
		if( best < 0 || h[i].matesWithin6m < h[best].matesWithin6m || ( h[i].matesWithin6m == h[best].matesWithin6m && PathKey( h[i].pathU ) < PathKey( h[best].pathU )))
			best = i;
	}
	return best < 0 ? -1 : h[best].id;
}

int PickSwarmTarget( const GroupSeen *g, int n )
{
	int best = -1;
	for( int i = 0; g && i < n; i++ )
	{
		if( g[i].humans < 1 )
			continue;
		if( best < 0 || g[i].humans < g[best].humans || ( g[i].humans == g[best].humans && PathKey( g[i].summedPathU ) < PathKey( g[best].summedPathU )))
			best = i;
	}
	return best < 0 ? -1 : g[best].id;
}

bool ZombieShouldFlee( int health, int startHealth )
{
	return startHealth > 0 && health > 0 && (long long)health * 100 < (long long)kFleePercent * startHealth;		// whole percent: no float edge at exactly 30 %
}

bool ZombieMayFlee( int health, int startHealth, ZombiePhase phase, int zombiesWithinPackM )
{
	return ZombieShouldFlee( health, startHealth ) && phase == ZombiePhase::Surprise && zombiesWithinPackM <= 0;
}

// ---- P15cp.5 ----
VisibleKit KitFromVisible( bool primaryInHand, bool primaryOnBack )
{
	return primaryInHand || primaryOnBack ? VisibleKit::Armed : VisibleKit::Light;
}

const char *VisibleKitName( VisibleKit k )
{
	return k == VisibleKit::Armed ? "armed" : "light";
}

bool HumanAlone( float nearestMateU, bool alreadyHighValue )
{
	if( !( nearestMateU == nearestMateU ))
		return false;
	return nearestMateU > ( alreadyHighValue ? kAloneKeepM : kAloneM ) * kUnitsPerMeter;
}

int PickHighValue( const HighValueSeen *h, int n )
{
	if( !h || n <= 0 )
		return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !h[i].seen || !h[i].reachable || !h[i].alone || !( h[i].distU == h[i].distU ))
			continue;
		const float range = ( h[i].kit == VisibleKit::Light ? kHighValueLightM : kHighValueArmedM ) * kUnitsPerMeter;
		if( h[i].distU > range )
			continue;
		if( best < 0 || h[i].kit < h[best].kit || ( h[i].kit == h[best].kit && h[i].distU < h[best].distU ))
			best = i;
	}
	return best < 0 ? -1 : h[best].id;
}

ZombiePlanOut ZombiePlanFor( const ZombiePlanIn &in )
{
	const bool swarm = in.phase == ZombiePhase::Swarm;
	auto within = []( float u, float m ) { return u == u && u <= m * kUnitsPerMeter; };
	// P15cp.5 D5.5: a lone human this bot sees (picked by PickHighValue) comes first, unless the bot is about to hit its current target (kKeepTargetM)
	if( in.highValueId > 0 && !( in.currentTargetU > 0.0f && in.currentTargetU <= kKeepTargetM * kUnitsPerMeter ))
		return { ZombieState::Rush, swarm, in.highValueKit == VisibleKit::Light ? "highvalue-light" : "highvalue-armed", false, true };
	// D2.2: a seen reachable human within kEngageM is attacked on the way, in either phase
	if( within( in.engageU, kEngageM ))
		return { ZombieState::Rush, swarm, "engage", true, false };
	if( swarm )
	{
		// D2.1: the whole team rushes the shared group at once; no group yet (or none reachable) -> it hunts the nearest human meanwhile
		if( in.swarmActive && in.swarmTargetReachable )
			return { ZombieState::Rush, true, "swarm", false };
		return { ZombieState::Roam, false, in.swarmActive ? "swarm-target-unreachable" : "no-target-yet", false };
	}
	if( !in.haveTarget )
		return { ZombieState::Roam, false, "no-target", false };
	if( in.current == ZombieState::Rush && !in.currentRushIsSwarm )
		return { ZombieState::Rush, false, "rush-on", false };
	if( within( in.targetU, kZombieRushM ))
		return { ZombieState::Rush, false, "within-20m", false };
	if( in.targetSeesMe )
		return { ZombieState::Rush, false, "seen", false };
	if( in.targetBusy )
		return { ZombieState::Rush, false, "unaware", false };
	if( in.hurtAgoS == in.hurtAgoS && in.hurtAgoS < 1.5f )
		return { ZombieState::Rush, false, "hit", false };
	if( !in.stalkPathFound )
		return { ZombieState::Rush, false, "no-hidden-path", false };
	return { ZombieState::Stalk, false, "isolated", false };
}

bool ZombieResume( int health, int startHealth, float nearestHumanU )
{
	if( !( nearestHumanU == nearestHumanU ) || nearestHumanU < kHealInterruptM * kUnitsPerMeter )
		return true;
	return startHealth > 0 && health >= tf_zombie_rules::HealCap( startHealth );	// P15cr.1: a zombie never heals above the cap, so the cap is where the heal ends
}

int PickNearestReachable( const NemesisTargetIn *h, int n )
{
	if( !h || n <= 0 )
		return -1;
	auto key = []( const NemesisTargetIn &t ) { return ( t.routeU == t.routeU && t.routeU >= 0.0f ) ? t.routeU : 3.0e38f; };		// an unknown route counts last
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !h[i].reachable )
			continue;
		if( best < 0 || key( h[i] ) < key( h[best] ) || ( key( h[i] ) == key( h[best] ) && h[i].id < h[best].id ))
			best = i;
	}
	return best < 0 ? -1 : h[best].id;
}

NemesisPlanOut NemesisPlanFor( const NemesisPlanIn &in )
{
	if( in.highValueId > 0 && !( in.currentTargetU > 0.0f && in.currentTargetU <= kKeepTargetM * kUnitsPerMeter ))
		return { ZombieState::Rush, "highvalue", false, true };
	if( in.engageU == in.engageU && in.engageU <= kEngageM * kUnitsPerMeter )
		return { ZombieState::Rush, "engage", true, false };
	if( in.haveNearest )
		return { ZombieState::Rush, "nearest", false, false };
	return { ZombieState::Roam, "no-reachable", false, false };
}

bool NemesisSkillUse( bool ready, bool haveTarget, ZombieState s )
{
	return ready && haveTarget && s != ZombieState::Heal;
}

bool ZombieResume( int health, int startHealth, float nearestHumanU, int capPercent )
{
	if( !( nearestHumanU == nearestHumanU ) || nearestHumanU < kHealInterruptM * kUnitsPerMeter )
		return true;
	return startHealth > 0 && health >= tf_zombie_rules::HealCap( startHealth, capPercent > 0 ? capPercent : kHealResumePercent );
}

LastStandWhy LastStand( bool fleeSpotFound, float pathPassesNearHumanU, float nearestHumanU, bool wayOutBlocked )
{
	if( !fleeSpotFound )
		return LastStandWhy::NoSpot;
	if( pathPassesNearHumanU == pathPassesNearHumanU && pathPassesNearHumanU < kNoFleePassM * kUnitsPerMeter )
		return LastStandWhy::Path;
	if( wayOutBlocked && nearestHumanU == nearestHumanU && nearestHumanU < kCorneredM * kUnitsPerMeter )
		return LastStandWhy::Cornered;
	return LastStandWhy::None;
}

const char *LastStandWhyName( LastStandWhy w )
{
	switch( w )
	{
	case LastStandWhy::NoSpot: return "nospot";
	case LastStandWhy::Path: return "path";
	case LastStandWhy::Cornered: return "cornered";
	default: return "none";
	}
}

bool SkillUseFor( int skillKind, ZombieState s, bool swarmRush, float distToTargetU, int health, int startHealth, int cost, bool ready )
{
	if( skillKind != 1 || !ready || startHealth <= 0 || cost < 0 )
		return false;
	const int after = health - cost;
	if( s == ZombieState::Flee )
		return after >= 1;
	if( cost > 0 && (long long)after * 100 < (long long)kFleePercent * startHealth )	// P15cr.1: a free skill asks nothing of the health
		return false;
	if( s != ZombieState::Rush )
		return false;
	if( swarmRush )
		return true;
	return distToTargetU == distToTargetU && distToTargetU <= kSprintRushM * kUnitsPerMeter;
}
// P15cp.1
float FragExpectedDamage( const LiveFrag *f, int n, float nearerU )
{
	if( !f || n <= 0 )
		return 0.0f;
	const float nearer = nearerU > 0.0f ? nearerU : 0.0f;		// NaN and negative: no shift
	float sum = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		if( !( f[i].radiusU > 0.0f ) || !( f[i].maxDamage > 0.0f ))		// no radius, NaN or no damage
			continue;
		float d = f[i].distU - nearer;
		if( !( d > 0.0f ))
			d = 0.0f;		// the centre (also NaN and negative distances)
		if( d >= f[i].radiusU )
			continue;
		sum += f[i].maxDamage * ( 1.0f - d / f[i].radiusU );
	}
	return sum;
}

bool ZombieFragLethal( int health, float expectedDamage )
{
	if( health < 1 )
		return false;
	if( expectedDamage != expectedDamage )
		return true;
	return expectedDamage >= (float)health;
}
}
