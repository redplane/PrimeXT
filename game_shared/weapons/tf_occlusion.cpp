/*
tf_occlusion.cpp - Tactical Force P13q: see tf_occlusion.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "weapons/tf_occlusion.h"
#include <math.h>

namespace tf_occlusion
{
namespace
{
float Clamp( float v, float lo, float hi, float def )
{
	if( !( v == v ) || v > 1e30f || v < -1e30f ) return def;	// NaN, inf
	return v < lo ? lo : ( v > hi ? hi : v );
}
}

Params DefaultParams()
{
	Params p = { kDefaultMargin, kDefaultLeadMax, kDefaultSidePeek, kDefaultLinger };
	return p;
}

Params SanitizeParams( float margin, float leadMax, float sidePeek, float linger )
{
	Params p;
	p.margin = Clamp( margin, kMarginMin, kMarginMax, kDefaultMargin );
	p.leadMax = Clamp( leadMax, kLeadMaxMin, kLeadMaxMax, kDefaultLeadMax );
	p.sidePeek = Clamp( sidePeek, kSidePeekMin, kSidePeekMax, kDefaultSidePeek );
	p.linger = Clamp( linger, kLingerMin, kLingerMax, kDefaultLinger );
	return p;
}

bool Applies( bool enabled, int maxClients, bool multiplayer, bool coop, bool psetNull, bool isPortalPass, bool isHost )
{
	return enabled && maxClients > 1 && multiplayer && !coop && !psetNull && !isPortalPass && !isHost;
}

float RecheckHidden( CullClass c )
{
	switch( c )
	{
	case CullClass::Player: return kRecheckHiddenPlayer;
	case CullClass::Npc: return kRecheckHiddenPlayer;
	case CullClass::Item: return kRecheckHiddenItem;
	default: return 0.0f;
	}
}

float LeadTime( float pingSeconds, float lerpSeconds, float recheckSeconds, float leadMax )
{
	const float p = pingSeconds > 0.0f ? pingSeconds : 0.0f;
	const float l = lerpSeconds > 0.0f ? lerpSeconds : 0.0f;
	const float r = recheckSeconds > 0.0f ? recheckSeconds : 0.0f;
	const float t = p + l + r + kLeadExtra;
	const float cap = leadMax > 0.0f ? leadMax : 0.0f;
	return t > cap ? cap : t;
}

float ClampLerp( float lerpMsec )
{
	const float s = lerpMsec * 0.001f;
	if( !( s > 0.0f )) return 0.0f;
	return s > kMaxLerp ? kMaxLerp : s;
}

bool IsNear( const Vec3 &eye, const Vec3 &absmin, const Vec3 &absmax )
{
	const float dx = eye.x - ( absmin.x + absmax.x ) * 0.5f;
	const float dy = eye.y - ( absmin.y + absmax.y ) * 0.5f;
	const float dz = eye.z - ( absmin.z + absmax.z ) * 0.5f;
	return dx * dx + dy * dy + dz * dz < kNearRadius * kNearRadius;
}

int ViewerPoints( const Vec3 &eye, const Vec3 &velocity, float yawDegrees, float lead, float sidePeek, Vec3 out[kMaxViewerPoints] )
{
	int n = 0;
	out[n++] = eye;
	const float mx = velocity.x * lead, my = velocity.y * lead, mz = velocity.z * lead;
	if( sqrtf( mx * mx + my * my + mz * mz ) >= kMinLeadMove )
		out[n++] = MakeVec3( eye.x + mx, eye.y + my, eye.z + mz );
	if( sidePeek > 0.0f )
	{
		const float yaw = yawDegrees * 3.14159265f / 180.0f;
		const float rx = sinf( yaw ), ry = -cosf( yaw );	// right at yaw 0 is -Y
		out[n++] = MakeVec3( eye.x + rx * sidePeek, eye.y + ry * sidePeek, eye.z );
		out[n++] = MakeVec3( eye.x - rx * sidePeek, eye.y - ry * sidePeek, eye.z );
	}
	return n;
}

int TargetPoints( const Vec3 &absmin, const Vec3 &absmax, const Vec3 &velocity, float lead, float margin, bool hasHead, const Vec3 &head, Vec3 out[kMaxTargetPoints] )
{
	int n = 0;
	out[n++] = MakeVec3(( absmin.x + absmax.x ) * 0.5f, ( absmin.y + absmax.y ) * 0.5f, ( absmin.z + absmax.z ) * 0.5f );
	if( hasHead ) out[n++] = head;
	const float dx = velocity.x * lead, dy = velocity.y * lead, dz = velocity.z * lead;
	const float lo[3] = { fminf( absmin.x, absmin.x + dx ) - margin, fminf( absmin.y, absmin.y + dy ) - margin, fminf( absmin.z, absmin.z + dz ) - margin };
	const float hi[3] = { fmaxf( absmax.x, absmax.x + dx ) + margin, fmaxf( absmax.y, absmax.y + dy ) + margin, fmaxf( absmax.z, absmax.z + dz ) + margin };
	for( int i = 0; i < 8; i++ )
		out[n++] = MakeVec3(( i & 1 ) ? hi[0] : lo[0], ( i & 2 ) ? hi[1] : lo[1], ( i & 4 ) ? hi[2] : lo[2] );
	return n;
}

bool BeginPair( PairState &s, int serial, float now )
{
	if( s.serial != serial )
	{
		s.serial = serial;
		s.nextCheck = 0.0f;
		s.visibleUntil = 0.0f;
		s.lastViewer = 0;
		s.lastPoint = 0;
		return true;
	}
	return now >= s.nextCheck;
}

bool CachedVisible( const PairState &s, float now )
{
	return now < s.visibleUntil;
}

void RecordClear( PairState &s, float now, float linger, int viewer, int point )
{
	s.visibleUntil = now + linger;
	s.nextCheck = now + kRecheckVisible;
	s.lastViewer = (unsigned char)viewer;
	s.lastPoint = (unsigned char)point;
}

void RecordBlocked( PairState &s, float now, float recheckHidden )
{
	s.nextCheck = now + recheckHidden;
}

void CoherentPair( int i, int viewers, int points, int lastViewer, int lastPoint, int &viewer, int &point )
{
	const bool valid = lastViewer >= 0 && lastViewer < viewers && lastPoint >= 0 && lastPoint < points;
	int idx = i;
	if( valid )
	{
		const int last = lastViewer * points + lastPoint;
		if( i == 0 ) idx = last;
		else
		{
			idx = i - 1;
			if( idx >= last ) idx++;	// skip the pair already tried first
		}
	}
	viewer = points > 0 ? idx / points : 0;
	point = points > 0 ? idx % points : 0;
}

bool TakeBudget( int &usedThisFrame, int cost, int maxPerFrame )
{
	if( usedThisFrame + cost > maxPerFrame ) return false;
	usedThisFrame += cost;
	return true;
}

bool IsLightEntity( int renderfx, int effects, int projectedBit, int dynamicBit )
{
	return renderfx == kFxDynamicLight || renderfx == kFxCinemaLight || ( effects & ( projectedBit | dynamicBit )) != 0;
}

Vec3 ShadowSurfacePoint( const Vec3 &hit, const Vec3 &light, float back )
{
	const float dx = light.x - hit.x, dy = light.y - hit.y, dz = light.z - hit.z;
	const float len = sqrtf( dx * dx + dy * dy + dz * dz );
	if( len < 1e-4f ) return hit;
	const float k = back / len;
	return MakeVec3( hit.x + dx * k, hit.y + dy * k, hit.z + dz * k );
}

Vec3 HiddenMuzzle( const Vec3 &origin, const Vec3 &angles, float viewOfsZ )
{
	const float pitch = angles.x * 3.14159265f / 180.0f, yaw = angles.y * 3.14159265f / 180.0f;
	const float cp = cosf( pitch ), sp = sinf( pitch ), cy = cosf( yaw ), sy = sinf( yaw );
	const Vec3 fwd = MakeVec3( cp * cy, cp * sy, -sp );	// pitch positive looks down, as the engine angle vectors
	const Vec3 right = MakeVec3( sy, -cy, 0.0f );
	const Vec3 up = MakeVec3( sp * cy, sp * sy, cp );
	return HiddenMuzzleFromAxes( MakeVec3( origin.x, origin.y, origin.z + viewOfsZ ), fwd, right, up );
}

Vec3 HiddenMuzzleFromAxes( const Vec3 &eye, const Vec3 &fwd, const Vec3 &right, const Vec3 &up )
{
	return MakeVec3( eye.x + fwd.x * kHiddenMuzzleForward + right.x * kHiddenMuzzleRight - up.x * kHiddenMuzzleDown,
		eye.y + fwd.y * kHiddenMuzzleForward + right.y * kHiddenMuzzleRight - up.y * kHiddenMuzzleDown,
		eye.z + fwd.z * kHiddenMuzzleForward + right.z * kHiddenMuzzleRight - up.z * kHiddenMuzzleDown );
}

int MuzzleFlashType( int weaponId )
{
	switch( weaponId )
	{
	case 16: case 26: case 30: case 41: case 45: case 46: case 48: return 10;	// HK USP, Colt Python, the dev primary, Desert Eagle (P15ay.1), Five-seveN (P15bl.1), Beretta M9 (P15ca.8), P228 (P15ca.13): pistols
	case 22: case 23: case 17: case 19: case 28: case 29: case 33: case 36: case 39: case 40: case 42: case 44: return 30;	// MP7, P90, FAMAS, AUG, AK-47, MAC-10, SG 552 (P15q), M4A1 (P15ao), MP5 (P15au.2), TMP (P15aw), Galil (P15ay.2), UMP-45 (P15bf.1): SMG / assault rifle flash
	case 20: case 18: case 24: case 37: return 40;		// AR-10, AWP, Dragunov, Scout (P15ap): rifle flash
	case 21: case 25: case 47: return 50;			// M3, XM1014, Serbu (P15ca.9): shotgun flash
	default: return 10;
	}
}
}
