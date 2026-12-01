/*
tf_npc_mission.cpp - Tactical Force P14f: the NPC mission rules (see tf_npc_mission.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_mission.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <vector>
#ifdef _MSC_VER
#define TF_STRNICMP _strnicmp
#else
#define TF_STRNICMP strncasecmp
#endif

namespace tf_npc_mission
{
namespace
{
const NameBit kNames[] = { { "hunt", kHunt }, { "patrol", kPatrol }, { "defend", kDefend }, { "idle", kIdle } };
const NameBit kZombieNames[] = { { "idle", kIdle }, { "hunt", kHunt }, { "patrol", kDefend } };		// P14r D7: the zombie's patrol is the Defend mission
const NameTable kDefaultTable = { kNames, 4 }, kZombieTable = { kZombieNames, 3 };

// One row per combination of the known bits. base = what it does with no hunt; hunts = a hunt may start; gated = only after huntAfter seconds
// without contact; needInArea = only for an enemy inside the area.
struct Rule { MissionMask mask; IdleGoal base; bool hunts, gated, needInArea; };
const Rule kRules[] = {
	{ 0,                          IdleGoal::Guard,        false, false, false },
	{ kPatrol,                    IdleGoal::Patrol,       false, false, false },
	{ kHunt,                      IdleGoal::Patrol,       true,  false, false },
	{ kHunt | kPatrol,            IdleGoal::Patrol,       true,  true,  false },
	{ kDefend,                    IdleGoal::Wander,       false, false, false },
	{ kDefend | kPatrol,          IdleGoal::PatrolInArea, false, false, false },
	{ kDefend | kHunt,            IdleGoal::Wander,       true,  false, true  },
	{ kDefend | kHunt | kPatrol,  IdleGoal::PatrolInArea, true,  true,  true  },
};

bool IsSep( char c ) { return c == '|' || c == ',' || c == ' ' || c == '\t'; }

int PickByRoll( const std::vector<int> &cand, float roll )
{
	if( cand.empty()) return -1;
	if( !( roll >= 0.0f )) roll = 0.0f;
	int pick = (int)( roll * (float)cand.size());
	if( pick >= (int)cand.size()) pick = (int)cand.size() - 1;
	return cand[pick];
}
}

const char *IdleGoalName( IdleGoal g )
{
	switch( g )
	{
	case IdleGoal::Guard: return "guard";
	case IdleGoal::Wander: return "wander";
	case IdleGoal::Patrol: return "patrol";
	case IdleGoal::PatrolInArea: return "patrol_area";
	case IdleGoal::Hunt: return "hunt";
	case IdleGoal::Idle: return "idle";
	}
	return "?";
}

const NameTable &DefaultNames( void ) { return kDefaultTable; }
const NameTable &ZombieNames( void ) { return kZombieTable; }

bool Parse( const char *text, MissionMask &out, bool *sawUnknown )
{
	return Parse( text, out, kDefaultTable, sawUnknown );
}

bool Parse( const char *text, MissionMask &out, const NameTable &names, bool *sawUnknown )
{
	if( sawUnknown ) *sawUnknown = false;
	if( !text ) return false;
	MissionMask mask = 0;
	bool any = false;
	const char *p = text;
	while( *p )
	{
		while( *p && IsSep( *p )) p++;
		if( !*p ) break;
		const char *s = p;
		while( *p && !IsSep( *p )) p++;
		const int len = (int)( p - s );
		bool digits = true;
		for( int i = 0; i < len; i++ )
			if( s[i] < '0' || s[i] > '9' ) { digits = false; break; }
		if( digits )
		{
			unsigned long long v = 0;
			bool overflow = false;
			for( int i = 0; i < len; i++ )
			{
				v = v * 10 + (unsigned)( s[i] - '0' );
				if( v > 0xFFFFFFFFull ) { overflow = true; break; }
			}
			if( overflow ) { if( sawUnknown ) *sawUnknown = true; continue; }
			mask |= (MissionMask)v;
			any = true;
			continue;
		}
		bool found = false;
		for( int ni = 0; ni < names.count; ni++ )
		{
			const NameBit &nb = names.rows[ni];
			if( (int)strlen( nb.name ) == len && !TF_STRNICMP( s, nb.name, len ))
			{
				mask |= nb.bit;
				any = true;
				found = true;
				break;
			}
		}
		if( !found && sawUnknown ) *sawUnknown = true;
	}
	if( !any ) return false;
	out = mask;
	return true;
}

int Format( MissionMask m, char *out, int size )
{
	return Format( m, kDefaultTable, out, size );
}

int Format( MissionMask m, const NameTable &names, char *out, int size )
{
	if( !out || size <= 0 ) return 0;
	out[0] = 0;
	int n = 0;
	auto add = [&]( const char *s )
	{
		for( ; *s && n < size - 1; s++ ) out[n++] = *s;
		out[n] = 0;
	};
	bool first = true;
	MissionMask named = 0;
	for( int ni = 0; ni < names.count; ni++ )
	{
		const NameBit &nb = names.rows[ni];
		named |= nb.bit;
		if( !( m & nb.bit )) continue;
		if( !first ) add( "|" );
		add( nb.name );
		first = false;
	}
	// P14r: a known bit this table has no name for is printed as its number (the default table names all four, so its output is unchanged)
	for( MissionMask bit = 1u; bit != 0 && bit <= kAllKnown; bit <<= 1 )
	{
		if(( kAllKnown & bit ) == 0 || ( m & bit ) == 0 || ( named & bit ) != 0 ) continue;
		char num[16];
		snprintf( num, sizeof( num ), "%u", (unsigned)bit );
		if( !first ) add( "|" );
		add( num );
		first = false;
	}
	if( first ) add( "none" );
	return n;
}

IdleGoal ChooseIdleGoal( const Inputs &in )
{
	if(( in.mask & ( kHunt | kPatrol )) == 0 && ( in.mask & kIdle ))
		return IdleGoal::Idle;		// P14q: Idle only decides when it is the only activity (alone, or with Defend: the spot is the anchor)
	const MissionMask k = in.mask & kKnown;
	const Rule *rule = &kRules[0];
	for( const Rule &r : kRules )
		if( r.mask == k ) { rule = &r; break; }
	if( !rule->hunts ) return rule->base;
	if( rule->gated && !( in.sinceContact >= in.huntAfter )) return rule->base;
	if( !in.huntTargetAvailable ) return rule->base;
	if( rule->needInArea && !in.huntTargetInArea ) return rule->base;
	return IdleGoal::Hunt;
}

float IdleLookDelay( float roll )
{
	if( !( roll == roll ) || roll < 0.0f ) roll = 0.0f;
	if( roll > 1.0f ) roll = 1.0f;
	return kIdleLookMin + roll * ( kIdleLookMax - kIdleLookMin );
}

float IdleLookYaw( float currentYaw, float rollSide, float rollTurn )
{
	if( !( rollSide == rollSide ) || rollSide < 0.0f ) rollSide = 0.0f;
	if( !( rollTurn == rollTurn ) || rollTurn < 0.0f ) rollTurn = 0.0f;
	if( rollTurn > 1.0f ) rollTurn = 1.0f;
	if( !( currentYaw == currentYaw )) currentYaw = 0.0f;
	const float turn = kIdleTurnMin + rollTurn * ( kIdleTurnMax - kIdleTurnMin );
	float yaw = fmodf( currentYaw + ( rollSide < 0.5f ? turn : -turn ), 360.0f );
	if( yaw < 0.0f ) yaw += 360.0f;
	if( yaw >= 360.0f ) yaw = 0.0f;
	return yaw;
}

bool IdleWantsReturn( float distToAnchor2d, bool idleHere )
{
	return distToAnchor2d > kIdleReturnDist && !idleHere;
}

MissionMask SettingMask( const char *text, float numericValue )
{
	MissionMask m = 0;
	if( Parse( text, m ))
		return m & kAllKnown;
	if( !( numericValue == numericValue ) || numericValue < 0.0f )
		return 0;
	const MissionMask n = numericValue >= 4294967295.0f ? 0xFFFFFFFFu : (MissionMask)numericValue;
	return n & kAllKnown;
}

float ClampRadius( float r )
{
	if( !( r == r )) return kDefaultRadius;
	return r < kMinRadius ? kMinRadius : ( r > kMaxRadius ? kMaxRadius : r );
}

float ClampHuntAfter( float s )
{
	if( !( s == s )) return kDefaultHuntAfter;
	return s < 0.0f ? 0.0f : ( s > kMaxHuntAfter ? kMaxHuntAfter : s );
}

bool InsideArea( const tf_nav::Vec3 &anchor, float radius, const tf_nav::Vec3 &p )
{
	return tf_nav::Dist2( anchor, p ) <= radius && fabsf( p.z - anchor.z ) <= kDefendHeight;
}

float LeashRadius( MissionMask m, float radius )
{
	return ( m & kDefend ) ? radius + kLeashMargin : 1.0e9f;
}

int ClampGoal( const tf_nav::Graph &g, const tf_nav::Vec3 &anchor, float radius, int desired, tf_nav::AbilityMask am )
{
	const bool valid = g.Valid( desired ) && g.NodeAllowed( desired, am );
	if( valid && InsideArea( anchor, radius, g.At( desired ).floor ))
		return desired;
	const tf_nav::Vec3 ref = valid ? g.At( desired ).floor : anchor;
	int best = -1;
	float bestDist = 0.0f;
	for( int i = 0; i < g.Count(); i++ )
	{
		if( !g.NodeAllowed( i, am ) || !InsideArea( anchor, radius, g.At( i ).floor ))
			continue;
		const float d = tf_nav::Dist3( g.At( i ).floor, ref );
		if( best < 0 || d < bestDist ) { best = i; bestDist = d; }
	}
	return best;
}

int PickWanderNode( const tf_nav::Graph &g, int from, tf_nav::AbilityMask am, const tf_nav::Vec3 &anchor, float radius, float minDist, float maxDist, float roll )
{
	if( !g.Valid( from ) || !g.NodeAllowed( from, am )) return -1;
	std::vector<int> comp;
	g.Components( am, comp );
	std::vector<int> inRange, anyArea;
	for( int i = 0; i < g.Count(); i++ )
	{
		if( i == from || comp[i] != comp[from] || !InsideArea( anchor, radius, g.At( i ).floor )) continue;
		const float d = tf_nav::Dist3( g.At( i ).floor, g.At( from ).floor );
		anyArea.push_back( i );
		if( d >= minDist && d <= maxDist ) inRange.push_back( i );
	}
	return PickByRoll( inRange.empty() ? anyArea : inRange, roll );
}

int BlurNode( const tf_nav::Graph &g, int node, tf_nav::AbilityMask am, float radius, float roll )
{
	if( !g.Valid( node ) || !g.NodeAllowed( node, am )) return -1;
	std::vector<int> comp;
	g.Components( am, comp );
	std::vector<int> cand;
	for( int i = 0; i < g.Count(); i++ )
		if( comp[i] == comp[node] && tf_nav::Dist3( g.At( i ).floor, g.At( node ).floor ) <= radius )
			cand.push_back( i );
	return PickByRoll( cand, roll );
}

int ChooseHuntTarget( const HuntCandidate *c, int n, bool requireInArea )
{
	if( !c || n <= 0 ) return -1;
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !c[i].reachable || !( c[i].pathCost >= 0.0f ) || ( requireInArea && !c[i].inArea )) continue;
		if( best < 0 || c[i].pathCost < c[best].pathCost || ( c[i].pathCost == c[best].pathCost && c[i].entIndex < c[best].entIndex ))
			best = i;
	}
	return best;
}
}
