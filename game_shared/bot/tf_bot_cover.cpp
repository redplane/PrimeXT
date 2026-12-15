/*
tf_bot_cover.cpp - Tactical Force P15bb.7: see tf_bot_cover.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_cover.h"
#include <math.h>

namespace tf_bot
{
int PickFollower( const FollowCand *c, int n )
{
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		const FollowCand &f = c[i];
		if( f.d != Difficulty::Hard && f.d != Difficulty::Expert )
			continue;
		if( !f.alive || !f.teammate || f.isHolder || f.isVip || f.onBombTask || f.carriesC4 || f.following )
			continue;
		if( f.sinceReleased < kRepickWait )
			continue;
		if( !( f.pathLen <= kRecruitPathMax ))		// above the limit or NaN
			continue;
		if( best < 0 || f.pathLen < c[best].pathLen || ( f.pathLen == c[best].pathLen && f.ent < c[best].ent ))
			best = i;
	}
	return best;
}

bool FollowActive( const FollowActiveIn &in )
{
	if( !in.holderAlive || !in.holderHasShield )
		return false;
	return in.fightNear || in.knownNear || in.holderAdvancing;
}

Vec3 FollowSlot( const Vec3 &holderPos, float coverYaw, int side, float back, float sideOff )
{
	if( !( coverYaw == coverYaw ))		// NaN
		return holderPos;
	const float r = coverYaw * 3.14159265f / 180.0f;
	const float dx = cosf( r ), dy = sinf( r );		// the cover direction
	const float rx = dy, ry = -dx;		// to the right of it
	const float s = side > 0 ? 1.0f : ( side < 0 ? -1.0f : 0.0f );
	Vec3 v = { holderPos.x - dx * back + rx * s * sideOff, holderPos.y - dy * back + ry * s * sideOff, holderPos.z };
	return v;
}

FollowEnd FollowCheck( bool holderAlive, bool holderHasShield, float dist, bool reachable, bool active, bool missionTask )
{
	if( !holderAlive )
		return FollowEnd::Dead;
	if( !holderHasShield )
		return FollowEnd::NoShield;
	if( !reachable || !( dist <= kReleaseRadius ))		// unreachable, too far, or NaN
		return FollowEnd::Far;
	if( missionTask )
		return FollowEnd::Mission;
	if( !active )
		return FollowEnd::Inactive;
	return FollowEnd::None;
}

const char *FollowEndName( FollowEnd e )
{
	switch( e )
	{
	case FollowEnd::Dead: return "dead";
	case FollowEnd::NoShield: return "no-shield";
	case FollowEnd::Far: return "far";
	case FollowEnd::Inactive: return "inactive";
	case FollowEnd::Mission: return "mission";
	case FollowEnd::HolderLeft: return "holder-left";
	default: return "none";
	}
}

bool ShouldFlipSide( float heldFor, float sinceFlip )
{
	return heldFor >= kSideFlipHold && sinceFlip >= kSideFlipGap;
}
}
