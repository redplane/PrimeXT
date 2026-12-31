/*
tf_hostage_lost.cpp - Tactical Force P15cq.5, P15cv.2: the Lost hostage's rules (see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_lost.h"
#include <string.h>

namespace tf_hostage_lost
{
using tf_hostage_rules::Trait;

LostPlan LostPlanFor( Trait t )
{
	return t == Trait::Coward ? LostPlan::RandomRuns : LostPlan::CoverNearDeath;
}

const char *LostPlanName( LostPlan p )
{
	switch( p )
	{
	case LostPlan::CoverNearDeath: return "cover";
	case LostPlan::RandomRuns: return "runs";
	default: return "";
	}
}

bool RunLengthOk( float pathLen )
{
	return pathLen >= kCowardRunMin && pathLen <= kCowardRunMax;
}


bool ZoneInReach( bool lineOfSight, float straightU )
{
	return lineOfSight && straightU >= 0.0f && straightU <= kSeeReach;
}

bool RouteWithinCap( float routeU )
{
	return routeU >= 0.0f && routeU <= kRouteCap;
}

float QuietWindow( Trait t )
{
	switch( t )
	{
	case Trait::Brave: return kQuietBrave;
	case Trait::Coward: return kQuietCoward;
	default: return kQuietNeutral;
	}
}

const char *UnsafeWhy( Trait t, const SafetyIn &s )
{
	const float w = QuietWindow( t );
	if( s.sinceFight < w )
		return "fight";
	if( s.sinceRebelSeen < w )
		return "rebel-seen";
	if( s.nearestRebel <= kRebelHeard )
		return "rebel-near";
	if( s.routeWatched )
		return "route";
	return nullptr;
}

bool Safe( Trait t, const SafetyIn &s )
{
	return UnsafeWhy( t, s ) == nullptr;
}

HoldWhy HoldWhyFor( const RunIn &in, const char *unsafeWhy )
{
	using tf_hostage_control::Control;
	if( in.control != Control::Held && in.control != Control::Lost && in.control != Control::LedBySf )
		return HoldWhy::Control;
	if( in.cowerWalking )
		return HoldWhy::Control;
	if( in.blinded )
		return HoldWhy::Blinded;
	if( !in.lineOfSight )
		return HoldWhy::NotSeen;
	if( !ZoneInReach( true, in.straightU ) )
		return HoldWhy::Far;
	if( in.routeU < 0.0f || in.routeU != in.routeU )
		return HoldWhy::NoRoute;
	if( !RouteWithinCap( in.routeU ) )
		return HoldWhy::RouteLong;
	if( !in.safe )
	{
		if( unsafeWhy && !strcmp( unsafeWhy, "rebel-seen" ) )
			return HoldWhy::RebelSeen;
		if( unsafeWhy && !strcmp( unsafeWhy, "rebel-near" ) )
			return HoldWhy::RebelNear;
		if( unsafeWhy && !strcmp( unsafeWhy, "route" ) )
			return HoldWhy::Route;
		return HoldWhy::Fight;
	}
	return HoldWhy::None;
}

bool MayRun( const RunIn &in )
{
	return HoldWhyFor( in, nullptr ) == HoldWhy::None;
}

const char *HoldWhyName( HoldWhy w )
{
	switch( w )
	{
	case HoldWhy::None: return "";
	case HoldWhy::Control: return "control";
	case HoldWhy::Blinded: return "blinded";
	case HoldWhy::NotSeen: return "not-seen";
	case HoldWhy::Far: return "far";
	case HoldWhy::NoRoute: return "no-route";
	case HoldWhy::RouteLong: return "route-long";
	case HoldWhy::Fight: return "fight";
	case HoldWhy::RebelSeen: return "rebel-seen";
	case HoldWhy::RebelNear: return "rebel-near";
	case HoldWhy::Route: return "route";
	default: return "";
	}
}

AfterRunAhead AfterRunAheadFor( bool leaderAliveSf, float leaderDistU, bool leaderSeen )
{
	return ( leaderAliveSf && leaderSeen && leaderDistU >= 0.0f && leaderDistU <= kRejoinRadius ) ? AfterRunAhead::Rejoin : AfterRunAhead::Lost;
}

bool RunAheadFragTo( bool leaderConnected, bool leaderOnSf )
{
	return leaderConnected && leaderOnSf;
}

ZoneRunReaction ZoneRunReactionFor( Trait t, bool fightNearSelf, bool fightNearZone )
{
	if( !fightNearSelf && !fightNearZone )
		return ZoneRunReaction::Continue;
	return t == Trait::Coward ? ZoneRunReaction::CowardScatter : ZoneRunReaction::TakeCover;
}

ZoneRunReaction RunReaction( Trait t, bool fightNearSelf, bool fightNearZone, bool rebelSeenNear, bool routeOrZoneHeld )
{
	if( !fightNearSelf && !fightNearZone && !rebelSeenNear && !routeOrZoneHeld )
		return ZoneRunReaction::Continue;
	return t == Trait::Coward ? ZoneRunReaction::CowardScatter : ZoneRunReaction::TakeCover;
}

const char *ZoneRunReactionName( ZoneRunReaction r )
{
	switch( r )
	{
	case ZoneRunReaction::Continue: return "continue";
	case ZoneRunReaction::TakeCover: return "cover";
	case ZoneRunReaction::CowardScatter: return "scatter";
	default: return "";
	}
}

bool CowardPicksTowardShooter( float roll )
{
	return roll < kTowardShooterChance;
}
}
