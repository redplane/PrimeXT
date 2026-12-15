/*
tf_bot_spacing.cpp - Tactical Force P15bb.5: see tf_bot_spacing.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_spacing.h"
#include <math.h>

namespace tf_bot
{
bool SpacerDifficulty( Difficulty d ) { return d == Difficulty::Hard || d == Difficulty::Expert; }

bool SpacingActive( const SpacingActiveIn &in )
{
	if( !SpacerDifficulty( in.d ) || in.exemptTask || in.onLadderOrSwim )
		return false;
	const bool fight = in.fightTask || in.sinceSeen <= kSpacingFightSeen || in.sinceHit <= kSpacingFightHit;
	return fight || in.knownNear;
}

float SpacingRadius( float freeWidth, int linkStyle )
{
	if( linkStyle >= 2 && linkStyle <= 6 )
		return kSpacingNarrow;
	if( !( freeWidth >= kNarrowWidth ))		// below the limit, negative or NaN
		return kSpacingNarrow;
	return kSpacingDist;
}

namespace
{
struct Flat { float x, y, len; };
Flat Horiz( const Vec3 &from, const Vec3 &to )
{
	Flat f;
	f.x = to.x - from.x;
	f.y = to.y - from.y;
	f.len = sqrtf( f.x * f.x + f.y * f.y );
	return f;
}
}

int NearestTooClose( const Vec3 &self, float radius, const Mate *mates, int n )
{
	int best = -1;
	float bestLen = radius;
	for( int i = 0; i < n; i++ )
	{
		if( mates[i].exempt )
			continue;
		const Flat f = Horiz( self, mates[i].pos );
		if( f.len < bestLen )
		{
			bestLen = f.len;
			best = i;
		}
	}
	return best;
}

SpacingWalkOut SpacingWalk( const SpacingWalkIn &in )
{
	SpacingWalkOut out = { false, -1, 0.0f };
	const float rad = in.walkYaw * ( 3.14159265f / 180.0f );
	const float dx = cosf( rad ), dy = sinf( rad );
	const float rx = dy, ry = -dx;		// the walk direction's right
	float lat = 0.0f;
	float bestWaitLen = in.radius;
	for( int i = 0; i < in.n; i++ )
	{
		const Mate &m = in.mates[i];
		if( m.exempt )
			continue;
		const Flat f = Horiz( in.self, m.pos );
		if( f.len >= in.radius || f.len < 1.0f )
			continue;
		const float dot = ( f.x * dx + f.y * dy ) / f.len;
		if( dot > 0.7f )
		{
			if( in.selfLeads )
				continue;
			if( in.waitedFor && in.waitedFor[i] >= kSpacingWaitMax )
				continue;
			if( m.waiting && in.selfEnt < m.ent )
				continue;		// no mutual waits: the lower index never waits on a mate that is itself waiting
			if( m.spacer && in.selfEnt < m.ent )
				continue;		// two spacers in each other's way: the higher entity index waits, the lower walks
			if( f.len < bestWaitLen )
			{
				bestWaitLen = f.len;
				out.waitFwd = true;
				out.waitOn = i;
			}
		}
		else if( dot > -0.7f )
		{
			const float side = ( f.x * rx + f.y * ry ) / f.len;		// > 0: the mate is on the right
			float mag = ( in.radius - f.len ) / ( in.radius * 0.5f );
			mag = mag > 1.0f ? 1.0f : ( mag < 0.3f ? 0.3f : mag );
			lat += side > 0.0f ? -mag : mag;
		}
	}
	out.lateral = lat > 1.0f ? 1.0f : ( lat < -1.0f ? -1.0f : lat );
	return out;
}

bool SpacingSlide( const Vec3 &self, const Vec3 &aimDir, float radius, const Mate *mates, int n, Vec3 &dirOut, float &needOut )
{
	dirOut = Vec3{ 0, 0, 0 };
	needOut = 0.0f;
	if( NearestTooClose( self, radius, mates, n ) < 0 )
		return false;
	float ax = aimDir.x, ay = aimDir.y;
	const float al = sqrtf( ax * ax + ay * ay );
	if( al < 0.001f )
	{
		ax = 1.0f;
		ay = 0.0f;
	}
	else
	{
		ax /= al;
		ay /= al;
	}
	const float px = -ay, py = ax;		// perpendicular to the aim
	float bestScore = -1.0f;
	float bestSign = 1.0f;
	for( int s = 0; s < 2; s++ )
	{
		const float sg = s == 0 ? 1.0f : -1.0f;
		const Vec3 cand = Vec3{ self.x + px * sg * kSpacingSlideMax, self.y + py * sg * kSpacingSlideMax, self.z };
		float score = 1.0e9f;
		for( int i = 0; i < n; i++ )
		{
			if( mates[i].exempt )
				continue;
			const Flat f = Horiz( cand, mates[i].pos );
			if( f.len < score )
				score = f.len;
		}
		if( score > bestScore + 0.5f )		// a tie keeps the first side
		{
			bestScore = score;
			bestSign = sg;
		}
	}
	const float dx = px * bestSign, dy = py * bestSign;
	float need = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		if( mates[i].exempt )
			continue;
		const Flat f = Horiz( self, mates[i].pos );
		if( f.len >= radius )
			continue;
		const float along = f.x * dx + f.y * dy;		// the mate's place along the slide direction
		const float q = f.x * ax + f.y * ay;		// ... and along the aim
		const float r2 = radius * radius - q * q;
		const float t = along + ( r2 > 0.0f ? sqrtf( r2 ) : 0.0f );
		if( t > need )
			need = t;
	}
	needOut = need > kSpacingSlideMax ? kSpacingSlideMax : ( need < 0.0f ? 0.0f : need );
	dirOut = Vec3{ dx, dy, 0.0f };
	return true;
}
}
