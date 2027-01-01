/*
tf_bot_ghost_sneak.cpp - Tactical Force P15cu.6: ghost bots sneak and play the mission (see tf_bot_ghost_sneak.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_ghost_sneak.h"
#include <math.h>

namespace tf_bot
{
namespace
{
bool Nan( float v ) { return !( v == v ); }

// the best of the candidates that pass `want` (fewest watchers, then the shortest path); -1 none
template<class F> int BestOf( const GhostTargetCand *c, int n, F want )
{
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		if( !c[i].known || !want( c[i] ))
			continue;
		if( best < 0 || c[i].watchersOfWay < c[best].watchersOfWay || ( c[i].watchersOfWay == c[best].watchersOfWay && c[i].pathU < c[best].pathU ))
			best = i;
	}
	return best;
}
}

int PickGhostTarget( const GhostTargetIn &in, const GhostTargetCand *c, int n, GhostTargetWhy &why )
{
	why = GhostTargetWhy::None;
	if( !c || n <= 0 )
	{
		why = in.mission == GhostMission::None ? GhostTargetWhy::Ambush : GhostTargetWhy::None;
		if( in.mission == GhostMission::Bomb && in.iCarryC4 && !in.bombPlanted )
			why = GhostTargetWhy::Plant;
		return -1;
	}
	if( in.mission == GhostMission::Bomb && in.iCarryC4 && !in.bombPlanted )
	{
		why = GhostTargetWhy::Plant;		// the carrier walks to the site and plants: no target
		return -1;
	}
	int pick = -1;
	if( in.mission == GhostMission::Vip )
	{
		pick = BestOf( c, n, []( const GhostTargetCand &t ) { return t.isVip; } );
		if( pick >= 0 )
		{
			why = GhostTargetWhy::Vip;
			return pick;
		}
	}
	else if( in.mission == GhostMission::Bomb )
	{
		if( in.bombPlanted )
		{
			pick = BestOf( c, n, []( const GhostTargetCand &t ) { return t.defusing; } );
			if( pick >= 0 )
			{
				why = GhostTargetWhy::Defuser;
				return pick;
			}
		}
		if( in.iAmPlantCover )
		{
			pick = BestOf( c, n, []( const GhostTargetCand &t ) { return t.pathU <= kAmbushMaxM * kUnitsPerMeter; } );
			why = GhostTargetWhy::PlantCover;
			return pick;		// -1 when nobody is near the site: the cover bot holds
		}
	}
	else if( in.mission == GhostMission::Hostage )
	{
		pick = BestOf( c, n, []( const GhostTargetCand &t ) { return t.leadsHostages; } );
		if( pick >= 0 )
		{
			why = GhostTargetWhy::Escort;
			return pick;
		}
	}
	pick = BestOf( c, n, []( const GhostTargetCand & ) { return true; } );
	if( pick < 0 )
	{
		why = in.mission == GhostMission::None ? GhostTargetWhy::Ambush : GhostTargetWhy::None;
		return -1;
	}
	int known = 0;
	for( int i = 0; i < n; i++ )
		known += c[i].known ? 1 : 0;
	why = ( known > 1 && c[pick].watchersOfWay == 0 ) ? GhostTargetWhy::Lone : GhostTargetWhy::Nearest;
	return pick;
}

const char *GhostTargetWhyName( GhostTargetWhy w )
{
	switch( w )
	{
	case GhostTargetWhy::Vip: return "vip";
	case GhostTargetWhy::Plant: return "plant";
	case GhostTargetWhy::PlantCover: return "plant-cover";
	case GhostTargetWhy::Defuser: return "defuser";
	case GhostTargetWhy::Escort: return "escort";
	case GhostTargetWhy::HostageHunt: return "hostage-hunt";
	case GhostTargetWhy::Ambush: return "ambush";
	case GhostTargetWhy::Lone: return "lone";
	case GhostTargetWhy::Nearest: return "nearest";
	default: return "none";
	}
}

AttackSide AttackSideFor( ShieldCarry carry, bool backWatched, bool leftNearer )
{
	const AttackSide near = leftNearer ? AttackSide::Left : AttackSide::Right;
	switch( carry )
	{
	case ShieldCarry::InHand: return backWatched ? near : AttackSide::Back;
	case ShieldCarry::OnBack: return backWatched ? near : AttackSide::Front;		// "backWatched" is read as "the preferred face (his front) is watched" for a shield on the back
	default: return AttackSide::Back;
	}
}

bool InSideArc( AttackSide s, float off )
{
	if( Nan( off ))
		return false;
	const float a = fabsf( off );
	switch( s )
	{
	case AttackSide::Back: return a >= 135.0f;
	case AttackSide::Front: return a <= 45.0f;
	case AttackSide::Left: return off >= 45.0f && off <= 135.0f;
	case AttackSide::Right: return off <= -45.0f && off >= -135.0f;
	}
	return false;
}

void SidePoint( const float target[3], float yawDeg, AttackSide s, float standOffU, float out[3] )
{
	float off = 0.0f;		// degrees from his facing, + = his left
	switch( s )
	{
	case AttackSide::Back: off = 180.0f; break;
	case AttackSide::Left: off = 90.0f; break;
	case AttackSide::Right: off = -90.0f; break;
	case AttackSide::Front: off = 0.0f; break;
	}
	const float a = ( yawDeg + off ) * 0.017453292519943295f;
	out[0] = target[0] + cosf( a ) * standOffU;
	out[1] = target[1] + sinf( a ) * standOffU;
	out[2] = target[2];
}

const char *AttackSideName( AttackSide s )
{
	switch( s )
	{
	case AttackSide::Left: return "left";
	case AttackSide::Right: return "right";
	case AttackSide::Front: return "front";
	default: return "back";
	}
}

const char *ShieldCarryName( ShieldCarry c )
{
	return c == ShieldCarry::InHand ? "hand" : ( c == ShieldCarry::OnBack ? "back" : "none" );
}

bool MayStartApproach( int watchersOfWay, bool targetBlindOrBusy )
{
	return watchersOfWay < kGroupWatchers || targetBlindOrBusy;
}

SneakPace PaceFor( const PaceIn &in )
{
	if( in.fleeing || in.rush || in.finalDash || in.targetBlindOrBusy )
		return SneakPace::Run;
	if( Nan( in.distU ))
		return SneakPace::Walk;
	if( in.distU > kSneakM * kUnitsPerMeter )
		return in.farSafeRun ? SneakPace::Run : SneakPace::Walk;
	return ( in.inHisViewNear || in.otherSeers > 0 ) ? SneakPace::Crouch : SneakPace::Walk;
}

const char *SneakPaceName( SneakPace p )
{
	return p == SneakPace::Run ? "run" : ( p == SneakPace::Crouch ? "crouch" : "walk" );
}

bool IsHeld( float movedU, float sinceS, bool busy )
{
	if( busy || Nan( movedU ) || Nan( sinceS ))
		return false;
	return sinceS >= kHeldS && movedU < kHeldMoveU;
}

bool FlankEntryOk( float off )
{
	return !Nan( off ) && fabsf( off ) >= kFlankEntryMinDeg;
}

float AmbushScore( const AmbushCand &c )
{
	if( Nan( c.distToRouteU ) || Nan( c.nearestMateU ))
		return -1.0f;
	const float lo = kAmbushMinM * kUnitsPerMeter, hi = kAmbushMaxM * kUnitsPerMeter;
	if( c.distToRouteU < lo || c.distToRouteU > hi || c.seenFromRoute || c.nearestMateU < kAmbushSpreadM * kUnitsPerMeter )
		return -1.0f;
	return 1.0f + ( c.corner ? 1.0f : 0.0f ) + ( hi - c.distToRouteU ) / ( hi - lo );
}

bool FrozenInFront( float distU, bool targetFacing, float heldS )
{
	if( Nan( distU ) || Nan( heldS ))
		return false;
	return distU <= kFreezeM * kUnitsPerMeter && targetFacing && heldS >= kFreezeS;
}

bool HostageHuntMayGo( int watchersOfWay )
{
	return MayStartApproach( watchersOfWay, false );
}

bool WantsBackArc( float blindLeftS, bool planting )
{
	if( planting )
		return true;
	return !Nan( blindLeftS ) && blindLeftS >= kBlindArcMinS;
}

bool InStrikeArc( AttackSide s, float off )
{
	if( Nan( off ))
		return false;
	if( s == AttackSide::Back )
		return fabsf( off ) >= 180.0f - kStrikeBackHalfDeg;
	return InSideArc( s, off );
}

bool HostageIsNear( const NearHostageIn &in )
{
	if( !in.living || !in.clearLine || Nan( in.distU ) || Nan( in.routeU ) || in.routeU < 0.0f )
		return false;
	return in.distU <= kNearHostageM * 39.37f && in.routeU <= kNearHostageRouteM * 39.37f;
}

GhostFirst GhostFirstTarget( bool nearHostage, bool sfTarget )
{
	return nearHostage ? GhostFirst::Hostage : ( sfTarget ? GhostFirst::SfPlayer : GhostFirst::None );
}

bool NearHostageMayGo( bool throwing )
{
	return !throwing;
}

bool HostageDash( float distU, bool anySfSeesGhost )
{
	if( Nan( distU ) )
		return true;
	return anySfSeesGhost || distU <= kHostageDashM * 39.37f;
}

float GhostRouteSpotScore( const AmbushCand &c, float toHostageStartU, bool insideZone, bool escortRoute )
{
	if( !escortRoute || insideZone || Nan( toHostageStartU ) || toHostageStartU < kGhostKeepAwayM * 39.37f )
		return -1.0f;
	return AmbushScore( c );
}
}
