/*
tf_hostage_lost.cpp - Tactical Force P15cq.5: the Lost hostage's rules (see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_lost.h"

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

const char *GoHomeWhy( Trait t, const RebelNear &r )
{
	if( r.used )
		return "used";
	switch( t )
	{
	case Trait::Coward:
		if( r.dist <= kCowardRebelNear )
			return "near";
		if( r.seen && r.dist <= kCowardRebelSeen )
			return "seen";
		return nullptr;
	case Trait::Neutral:
		return ( r.seen && r.dist <= kNeutralRebelSeen ) ? "seen" : nullptr;
	case Trait::Brave:
		return r.aimedLongEnough ? "aim" : nullptr;
	default:
		return nullptr;
	}
}

bool GoesHome( Trait t, const RebelNear &r )
{
	return GoHomeWhy( t, r ) != nullptr;
}
float RunReach( Trait t )
{
	switch( t )
	{
	case Trait::Brave: return kRunReachBrave;
	case Trait::Coward: return kRunReachCoward;
	default: return kRunReachNeutral;
	}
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
	if( s.zoneHeld )
		return "zone";
	return nullptr;
}

bool Safe( Trait t, const SafetyIn &s )
{
	return UnsafeWhy( t, s ) == nullptr;
}

bool MayRun( const RunIn &in )
{
	using tf_hostage_control::Control;
	if( in.control != Control::Held && in.control != Control::Lost )
		return false;
	if( in.following || in.blinded || in.sfSeenNear || in.liveFor < kRoundStartHold )
		return false;
	return in.routeLen >= 0.0f && in.routeLen <= RunReach( in.trait ) && in.safe;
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
