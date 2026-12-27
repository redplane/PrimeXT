/*
tf_occlusion.h - Tactical Force P13q: anti-wallhack, the pure rules (no engine calls)
The server does not send a player or an item to a client that cannot see it (server/tf_occlusion.cpp applies these rules in AddToFullPack). A target is sent when a
line from one of a few viewer points (the eye, where the eye will be, a sideways peek) to one of a few target points (the box centre, the head, the corners of the
box swept by the look-ahead and expanded by a margin) is clear. Everything here is plain math so the client self-test can check it. Vec3 is a plain struct on purpose.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_occlusion
{
struct Vec3 { float x, y, z; };
inline Vec3 MakeVec3( float x, float y, float z ) { Vec3 v = { x, y, z }; return v; }

enum class CullClass : int { None = 0, Player = 1, Item = 2, Npc = 3 };	// Npc (P15cm.3, H24): a following hostage: the player visibility test, without the player shadow points

constexpr float kDefaultMargin = 8.0f;		// u, expansion of the target box
constexpr float kMarginMin = 0.0f, kMarginMax = 64.0f;
constexpr float kDefaultLeadMax = 0.5f;		// s, look-ahead cap
constexpr float kLeadMaxMin = 0.0f, kLeadMaxMax = 1.0f;
constexpr float kLeadExtra = 0.05f;		// s, added to ping + lerp + recheck
constexpr float kMaxLerp = 0.25f;		// s, clamp of the client's lerp
constexpr float kDefaultSidePeek = 16.0f;	// u, sideways viewer points (0 disables)
constexpr float kSidePeekMin = 0.0f, kSidePeekMax = 32.0f;
constexpr float kDefaultLinger = 0.25f;		// s, still sent after the last clear trace
constexpr float kLingerMin = 0.1f, kLingerMax = 2.0f;
constexpr float kNearRadius = 48.0f;		// u, always sent
constexpr float kMinLeadMove = 4.0f;		// u, below it no lead viewer point
constexpr float kRecheckVisible = 0.1f;		// s
constexpr float kRecheckHiddenPlayer = 0.05f;	// s
constexpr float kRecheckHiddenItem = 0.2f;	// s
constexpr int kMaxViewerPoints = 4;
constexpr int kMaxTargetPoints = 10;
constexpr int kMaxTracesPerFrame = 1024;	// trace budget per server frame, then fail open

struct Params { float margin; float leadMax; float sidePeek; float linger; };
Params DefaultParams();
Params SanitizeParams( float margin, float leadMax, float sidePeek, float linger );	// each clamped; NaN / inf -> the default; linger never below kLingerMin

// activation: isPortalPass = the engine's merge-visibility (portal camera) pass
bool Applies( bool enabled, int maxClients, bool multiplayer, bool coop, bool psetNull, bool isPortalPass, bool isHost );

float RecheckHidden( CullClass c );	// kRecheckHiddenPlayer / kRecheckHiddenItem; None -> 0
float LeadTime( float pingSeconds, float lerpSeconds, float recheckSeconds, float leadMax );	// ping + lerp + recheck + kLeadExtra, negatives -> 0, clamped to 0 .. leadMax
float ClampLerp( float lerpMsec );	// msec -> s, clamped to 0 .. kMaxLerp
bool IsNear( const Vec3 &eye, const Vec3 &absmin, const Vec3 &absmax );	// the distance to the box centre is below kNearRadius

// [0] = eye, then the lead point (eye + velocity * lead, when it moves at least kMinLeadMove), then eye + right * sidePeek and eye - right * sidePeek (when sidePeek > 0); right at yaw 0 is -Y
int ViewerPoints( const Vec3 &eye, const Vec3 &velocity, float yawDegrees, float lead, float sidePeek, Vec3 out[kMaxViewerPoints] );
// [0] = the centre of the current box, [1] = head when hasHead, then the 8 corners of the box swept by velocity * lead and expanded by margin
int TargetPoints( const Vec3 &absmin, const Vec3 &absmax, const Vec3 &velocity, float lead, float margin, bool hasHead, const Vec3 &head, Vec3 out[kMaxTargetPoints] );

struct PairState { int serial; float nextCheck; float visibleUntil; unsigned char lastViewer; unsigned char lastPoint; };
bool BeginPair( PairState &s, int serial, float now );	// resets on a serial change (hidden, due); true when a recheck is due
bool CachedVisible( const PairState &s, float now );	// now < visibleUntil
void RecordClear( PairState &s, float now, float linger, int viewer, int point );	// visibleUntil = now + linger, nextCheck = now + kRecheckVisible
void RecordBlocked( PairState &s, float now, float recheckHidden );	// nextCheck = now + recheckHidden (visibleUntil is kept: the linger)
// the order to try the pairs: ( lastViewer, lastPoint ) first, then the rest row by row; index i -> ( viewer, point ). Every pair is visited once for i in 0 .. viewers * points - 1.
void CoherentPair( int i, int viewers, int points, int lastViewer, int lastPoint, int &viewer, int &point );
bool TakeBudget( int &usedThisFrame, int cost, int maxPerFrame );	// false when it would exceed (fail open), the counter is then unchanged

// P13q 4.8: lighting
constexpr int kRenderFxTfCameraOnly = 74;	// P15cg.2 (D2.2): a sent player that nobody draws: the camera of the Rebel spectator watching a hidden ghost (renderamt 0, no gear; HUD_AddEntity drops it)
constexpr int kRenderFxTfShadowOnly = 73;	// player state of a hidden player whose shadow falls where the host can see: draw into shadow maps only
constexpr int kRenderFxTfLowHealth = 75;	// P15ci.8: a visible living zombie below 20 % of his start health, for a viewer who may see it blink (a human or a viewer with no side): the client tints the body red
constexpr int kFxDynamicLight = 71, kFxCinemaLight = 72;	// = the engine kRenderFxDynamicLight / kRenderFxCinemaLight (common/const.h, checked by the self-test)
constexpr float kShadowReach = 160.0f;		// u, how far a shadow is followed from the player
constexpr float kShadowSurfaceBack = 2.0f;	// u, a shadow hit is moved this far back toward the light
constexpr int kMaxShadowLights = 4;
constexpr int kMaxShadowPoints = 12;
constexpr float kHiddenMuzzleForward = 24.0f, kHiddenMuzzleRight = 6.0f, kHiddenMuzzleDown = 4.0f;

enum class Decision : int { Culled = 0, ShadowOnly = 1, Full = 2 };
bool IsLightEntity( int renderfx, int effects, int projectedBit, int dynamicBit );	// renderfx 71 or 72, or an effects bit (EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT of const.h, passed by the caller): never culled
Vec3 ShadowSurfacePoint( const Vec3 &hit, const Vec3 &light, float back );		// the hit moved `back` units toward the light
// the muzzle estimate of a hidden shooter: the eye + forward * 24 + right * 6 - up * 4 (yaw and pitch from angles; the eye is origin + viewOfs)
Vec3 HiddenMuzzle( const Vec3 &origin, const Vec3 &angles, float viewOfsZ );
Vec3 HiddenMuzzleFromAxes( const Vec3 &eye, const Vec3 &forward, const Vec3 &right, const Vec3 &up );	// the same from the shooter's axes (the client has the event camera)
int MuzzleFlashType( int weaponId );							// the terror.mdl option of the weapon's sequence set; 10 when unknown
}
