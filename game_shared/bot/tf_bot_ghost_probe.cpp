/*
tf_bot_ghost_probe.cpp - Tactical Force P15cl.3: the pure rules of the probing fire (see tf_bot_ghost_probe.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_ghost_probe.h"
#include "weapons/tf_speed.h"
#include <math.h>

namespace tf_bot
{
namespace
{
float Roll01( float r )
{
	return ( r == r ) ? ( r < 0.0f ? 0.0f : ( r > 1.0f ? 1.0f : r )) : 0.0f;
}
}

GhostFocus FocusFor( NoticeWhy why, bool running )
{
	switch( why )
	{
	case NoticeWhy::Hit: return GhostFocus::Focus;
	case NoticeWhy::Sight:
	case NoticeWhy::Touch: return running ? GhostFocus::Focus : GhostFocus::Glimpse;
	default: return GhostFocus::None;
	}
}

const char *GhostFocusName( GhostFocus f )
{
	switch( f )
	{
	case GhostFocus::Glimpse: return "glimpse";
	case GhostFocus::Focus: return "focus";
	default: return "none";
	}
}

float ProbeGap( Difficulty d, bool evidenceNear, float roll )
{
	float gap = kProbeGapMin + kProbeGapSpan * Roll01( roll );
	if( evidenceNear )
		gap *= kProbeEvidenceFactor;
	if( d == Difficulty::Easy )
		gap *= kProbeEasyFactor;
	return gap;
}

float ScoreProbePoint( const ProbePointIn &in )
{
	if( !( in.distU == in.distU ) || in.distU < kProbeMinM * kUnitsPerMeter || in.distU > kProbeMaxM * kUnitsPerMeter )
		return -1.0f;
	if( !in.clearLine || in.nearTeammate || in.inTeammateLine || in.probedRecently )
		return -1.0f;
	float s = 1.0f;
	if( in.behind )
		s += 1.5f;
	if( in.nearEvidence )
		s += 2.0f;
	if( in.narrow )
		s += 0.5f;
	if( in.distU >= kProbeChargeNearM * kUnitsPerMeter && in.distU <= kProbeChargeFarM * kUnitsPerMeter )
		s += 0.5f;
	return s;
}

int PickProbePoint( const float *score, int n, float roll )
{
	if( !score || n <= 0 )
		return -1;
	int best[3] = { -1, -1, -1 };
	int count = 0;
	for( int k = 0; k < 3; k++ )
	{
		int bi = -1;
		for( int i = 0; i < n; i++ )
		{
			if( !( score[i] > 0.0f ) || i == best[0] || i == best[1] )
				continue;
			if( bi < 0 || score[i] > score[bi] )
				bi = i;
		}
		if( bi < 0 )
			break;
		best[count++] = bi;
	}
	if( count == 0 )
		return -1;
	float total = 0.0f;
	for( int k = 0; k < count; k++ )
		total += score[best[k]];
	float t = Roll01( roll ) * total;
	for( int k = 0; k < count; k++ )
	{
		t -= score[best[k]];
		if( t < 0.0f )
			return best[k];
	}
	return best[count - 1];
}

int ProbeShots( WeaponKind k, float roll )
{
	if( k == WeaponKind::Shotgun )
		return 1;
	return ( roll == roll && roll < 0.5f ) ? 1 : 2;
}

bool ProbeAllowed( int clip, int magazine )
{
	if( clip < 1 || magazine < 1 )
		return false;
	return clip >= ( magazine + 2 ) / 3;
}

float GuessRadius( float ageSeconds )
{
	if( !( ageSeconds == ageSeconds ))
		return kGuessMaxU;
	const float age = ageSeconds < 0.0f ? 0.0f : ageSeconds;
	const float r = kGuessBaseU + tf_speed::kMinMaxSpeed * age;
	return r > kGuessMaxU ? kGuessMaxU : r;
}

Vec3 GuessPoint( const Vec3 &lastKnown, float ageSeconds, float rollA, float rollB )
{
	const float r = GuessRadius( ageSeconds ) * sqrtf( Roll01( rollA ));
	const float a = 6.2831853f * Roll01( rollB );
	return Vec3{ lastKnown.x + r * cosf( a ), lastKnown.y + r * sinf( a ), lastKnown.z };
}

int GuessBurst( WeaponKind k, float roll )
{
	const bool hi = roll == roll && roll >= 0.5f;
	switch( k )
	{
	case WeaponKind::Rifle:
	case WeaponKind::Smg: return hi ? 3 : 2;
	case WeaponKind::Pistol: return hi ? 2 : 1;
	default: return 1;
	}
}
}
