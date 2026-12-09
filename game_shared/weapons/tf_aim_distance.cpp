/*
tf_aim_distance.cpp - Tactical Force P15ad: the dev aim-distance tool, the pure part (see tf_aim_distance.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_aim_distance.h"
#include <math.h>
#include <stdio.h>

namespace tf_aim_distance
{
Source SourceFor( tf_weapon_registry::WeaponClass weaponClass, bool hasWeapon, bool hasMuzzleCapture, int muzzleAgeFrames )
{
	using tf_weapon_registry::WeaponClass;
	if( !hasWeapon || weaponClass == WeaponClass::Grenade || weaponClass == WeaponClass::Equipment || weaponClass == WeaponClass::Melee )	// P15as: the knife has no muzzle (its attachments 0-2 are the camera bone's)
		return Source::Hand;
	if( !hasMuzzleCapture || muzzleAgeFrames < 0 || muzzleAgeFrames > kMaxMuzzleAgeFrames )
		return Source::Hand;
	return Source::Muzzle;
}

const char *SourceName( Source s ) { return s == Source::Muzzle ? "muzzle" : "hand"; }

V3 HandPoint( const V3 &eye, const V3 &forward, const V3 &right, const V3 &up )
{
	return { eye.x + forward.x * kHandForward + right.x * kHandRight + up.x * kHandUp,
		eye.y + forward.y * kHandForward + right.y * kHandRight + up.y * kHandUp,
		eye.z + forward.z * kHandForward + right.z * kHandRight + up.z * kHandUp };
}

float UnitsToMeters( float units ) { return units * kMetersPerUnit; }

int FormatReadout( char *out, int outSize, bool hit, float units )
{
	if( !out || outSize <= 0 )
		return 0;
	int n;
	if( hit && units >= 0.0f && isfinite( units ))
		n = snprintf( out, outSize, "%d Unit - %.2f meter", (int)lroundf( units ), UnitsToMeters( units ));
	else
		n = snprintf( out, outSize, "--- Unit - --- meter" );
	out[outSize - 1] = '\0';
	if( n < 0 )
		n = 0;
	return n < outSize ? n : outSize - 1;
}

float Distance( const V3 &a, const V3 &b )
{
	const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
	return sqrtf( dx * dx + dy * dy + dz * dz );
}

V3 Midpoint( const V3 &a, const V3 &b ) { return { ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f, ( a.z + b.z ) * 0.5f }; }

MeterClick OnClick( MeterPoints &p, bool hit, const V3 &aim )
{
	if( p.count >= 2 )
	{
		p = MeterPoints();
		return MeterClick::Cleared;
	}
	if( !hit )
		return MeterClick::Ignored;
	if( p.count == 0 )
	{
		p.a = aim;
		p.count = 1;
		return MeterClick::PlacedA;
	}
	p.b = aim;
	p.count = 2;
	return MeterClick::PlacedB;
}

const char *MeterClickName( MeterClick c )
{
	switch( c )
	{
	case MeterClick::PlacedA: return "A";
	case MeterClick::PlacedB: return "B";
	case MeterClick::Cleared: return "clear";
	default: return "ignored";
	}
}

MeterReadout ReadoutFor( const MeterPoints &p, bool liveHit, const V3 &liveAim, const V3 &start )
{
	if( p.count >= 2 )
		return { MeterReadout::Pair::AToB, true, Distance( p.a, p.b ) };
	if( p.count == 1 )
		return { MeterReadout::Pair::AToAim, liveHit, Distance( p.a, liveAim ) };
	return { MeterReadout::Pair::StartToAim, liveHit, Distance( start, liveAim ) };
}

bool ReadoutUnderCrosshair( const MeterPoints &p ) { return p.count < 2; }
bool LabelOnSegment( const MeterPoints &p ) { return p.count >= 2; }

int PickLabelSample( const bool *ok, const float *sx, const float *sy, int n, int labelW, int labelH, int screenW, int screenH )
{
	if( !ok || !sx || !sy || n <= 0 )
		return -1;
	auto fits = [&]( int i )
	{
		return ok[i] && sx[i] - labelW * 0.5f >= 2.0f && sx[i] + labelW * 0.5f <= (float)( screenW - 2 ) && sy[i] - labelH * 0.5f >= 2.0f && sy[i] + labelH * 0.5f <= (float)( screenH - 2 );
	};
	const int mid = ( n - 1 ) / 2;
	for( int d = 0; d <= n; d++ )
	{
		if( mid - d >= 0 && fits( mid - d ))
			return mid - d;
		if( mid + d < n && fits( mid + d ))
			return mid + d;
	}
	return -1;
}

int TextTopOffset( int crosshairExtentPx )
{
	const int below = ( crosshairExtentPx > 0 ? crosshairExtentPx : 0 ) + 8;
	return below > kMinTextTop ? below : kMinTextTop;
}
}
