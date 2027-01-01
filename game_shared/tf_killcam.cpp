/*
tf_killcam.cpp - Tactical Force P15ca.14: the killcam rules (pure)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_killcam.h"
#include "tf_round_rules.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_attach_net.h"
#include "tf_ghost_rules.h"
#include "tf_hostage_hp.h"
#include <math.h>
#include <string.h>
#include <algorithm>

namespace tf_killcam
{
int ReplaySoundEntity( int ) { return kShotEntity; }
float ReplaySoundGain( float distance, float attenuation )
{
	const float g = 1.0f - distance * attenuation / 1000.0f;
	return g > 0.0f ? g : 0.0f;
}

SkipWhy Eligible( const KillFacts &f )
{
	if( !f.enabled ) return SkipWhy::Off;
	if( !f.multiplayer ) return SkipWhy::SinglePlayer;
	if( f.victimIsBot ) return SkipWhy::BotVictim;
	if( f.inflictorIsBomb ) return SkipWhy::Bomb;
	if( f.killerIsNpc ) return SkipWhy::Npc;
	if( f.killerIsVictim ) return SkipWhy::Suicide;
	if( !f.killerIsPlayer ) return SkipWhy::World;
	if( f.killerHistory < kMinWindow ) return SkipWhy::ShortHistory;
	return SkipWhy::None;
}

const char *SkipName( SkipWhy w )
{
	switch( w )
	{
	case SkipWhy::None: return "none";
	case SkipWhy::Off: return "off";
	case SkipWhy::SinglePlayer: return "singleplayer";
	case SkipWhy::BotVictim: return "bot-victim";
	case SkipWhy::Suicide: return "suicide";
	case SkipWhy::World: return "world";
	case SkipWhy::Npc: return "npc";
	case SkipWhy::Bomb: return "bomb";
	case SkipWhy::ShortHistory: return "short-history";
	}
	return "none";
}

static bool RoundEndByKill( int why )
{
	using W = tf_round_rules::Why;
	return why == (int)W::SfEliminated || why == (int)W::RebelsEliminated || why == (int)W::AllDead || why == (int)W::VipAssassinated;
}

FinalKind FinalEligible( const FinalFacts &f )
{
	if( !f.enabled || !f.multiplayer || !f.anyHuman ) return FinalKind::None;
	if( !f.killerIsPlayer || f.killerIsVictim || f.killerIsNpc || f.inflictorIsBomb ) return FinalKind::None;
	if( f.killerHistory < kMinWindow ) return FinalKind::None;
	if( f.roundEndWhy == 0 )
		return f.matchWinningKill ? FinalKind::Match : FinalKind::None;
	if( !RoundEndByKill( f.roundEndWhy ) ) return FinalKind::None;
	if( !f.victimWasLastOrVip ) return FinalKind::None;
	if( f.lastKillAge < 0.0f || f.lastKillAge > kFinalKillMatch ) return FinalKind::None;
	return FinalKind::Round;
}

float FinalEnd( float killTime, float windowLength ) { return killTime + kFinalDelay + windowLength; }
float FinalHoldUntil( float finalEnd ) { return finalEnd + kFinalTail; }
float RestartAt( float todaysRestart, float holdUntil ) { return holdUntil > todaysRestart ? holdUntil : todaysRestart; }

Window MakeWindow( float killTime, float killerSpawnTime )
{
	Window w;
	w.killTime = killTime;
	w.from = std::max( killTime - kBefore, killerSpawnTime );
	w.to = killTime + kAfter;
	return w;
}

std::vector<Interval> MergeIntervals( const std::vector<float> &visibleTimes, float linger, float from, float to )
{
	std::vector<float> t( visibleTimes );
	std::sort( t.begin(), t.end() );
	std::vector<Interval> out;
	for( float v : t )
	{
		Interval i = { std::max( v - linger, from ), std::min( v + linger, to ) };
		if( i.from > i.to ) continue;
		if( !out.empty() && i.from <= out.back().to ) out.back().to = std::max( out.back().to, i.to );
		else out.push_back( i );
	}
	return out;
}

bool InIntervals( const std::vector<Interval> &iv, float t )
{
	for( const Interval &i : iv )
		if( t >= i.from && t <= i.to ) return true;
	return false;
}

static float WrapDeg( float a )
{
	a = fmodf( a, 360.0f );
	if( a > 180.0f ) a -= 360.0f;
	if( a < -180.0f ) a += 360.0f;
	return a;
}

bool InViewCone( float viewerYawDeg, const float eye[3], const float target[3], float coneDeg )
{
	float dx = target[0] - eye[0], dy = target[1] - eye[1];
	if( dx == 0.0f && dy == 0.0f ) return true;
	float yaw = atan2f( dy, dx ) * 180.0f / 3.14159265f;
	return fabsf( WrapDeg( yaw - viewerYawDeg )) <= coneDeg * 0.5f;
}

float PlayStartAt( float now, float killTime, bool streamDone, bool clientReady )
{
	float hold = killTime + kDeathHold;
	if( now < hold || !streamDone ) return 0.0f;
	(void)clientReady;
	return now;
}

Phase PhaseAt( float now, float killTime, bool streamDone, bool clientReady, float playStart, float length )
{
	if( now < killTime ) return Phase::None;
	if( playStart > 0.0f )
		return now >= playStart + length ? Phase::Done : Phase::Playing;
	if( now < killTime + kDeathHold ) return Phase::Hold;
	(void)clientReady;	// a client that never confirms plays once the hold is over and the stream is sent
	return streamDone ? Phase::Playing : Phase::Streaming;
}

// ---- wire ----
static void PutU8( unsigned char *&p, int v ) { *p++ = (unsigned char)v; }
static void PutU16( unsigned char *&p, int v ) { *p++ = (unsigned char)( v & 255 ); *p++ = (unsigned char)(( v >> 8 ) & 255 ); }
static void PutU24( unsigned char *&p, int v ) { PutU16( p, v ); *p++ = (unsigned char)(( v >> 16 ) & 255 ); }
static int GetU8( const unsigned char *&p ) { return *p++; }
static int GetU16( const unsigned char *&p ) { int v = p[0] | ( p[1] << 8 ); p += 2; return v; }
static int GetU24( const unsigned char *&p ) { int v = p[0] | ( p[1] << 8 ) | ( p[2] << 16 ); p += 3; return v; }

static int Clamp( int v, int lo, int hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }
static int QPos( float v ) { return Clamp( (int)floorf( v * 8.0f + 0.5f ) + 0x400000, 0, 0xFFFFFF ); }		// 1/8 u, offset binary, +-524288 u
static float DPos( int q ) { return (float)( q - 0x400000 ) / 8.0f; }
static int QAng( float a ) { return (int)floorf( WrapDeg( a ) / 360.0f * 65536.0f + 0.5f ) & 0xFFFF; }
static float DAng( int q ) { float a = (float)q * 360.0f / 65536.0f; return a > 180.0f ? a - 360.0f : a; }
static int QMs( float t ) { return Clamp( (int)floorf( t * 1000.0f + 0.5f ), 0, 65535 ); }
static int QMsSigned( float t ) { return Clamp( (int)floorf( t * 1000.0f + 0.5f ), -32768, 32767 ) & 0xFFFF; }	// a time that may lie before the window start
static int QFixed( float v ) { return Clamp( (int)floorf( v * 256.0f + 0.5f ), -32768, 32767 ) & 0xFFFF; }	// 8.8
static float DFixed( int q ) { return (float)(short)q / 256.0f; }
// P15ca.18.2: unsigned 10.6 for a frame (the 0..255 studio frame needs the full range: 8.8 signed clamped it at 128; a gait frame is 0..numframes)
static int QFrame( float v ) { return Clamp( (int)floorf( v * 64.0f + 0.5f ), 0, 65535 ); }
static float DFrame( int q ) { return (float)q / 64.0f; }

static const int kHeaderBytes = 1 + 5 + 4 + 2 + 2 + 2;

int EncodeHeader( const Header &h, unsigned char *out, int cap )
{
	if( cap < kHeaderBytes ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::Begin );
	PutU8( p, h.killer ); PutU8( p, h.victim ); PutU8( p, h.weaponId ); PutU8( p, h.killerTeam ); PutU8( p, h.flags );
	PutU16( p, QMs( h.windowLength )); PutU16( p, QMs( h.killOffset ));
	PutU16( p, 0 ); PutU16( p, h.tracks ); PutU16( p, h.shots );
	return (int)( p - out );
}

bool DecodeHeader( const unsigned char *in, int len, Header &h )
{
	if( len < kHeaderBytes || in[0] != (unsigned char)MsgType::Begin ) return false;
	const unsigned char *p = in + 1;
	h.killer = GetU8( p ); h.victim = GetU8( p ); h.weaponId = GetU8( p ); h.killerTeam = GetU8( p ); h.flags = GetU8( p );
	h.windowLength = GetU16( p ) / 1000.0f; h.killOffset = GetU16( p ) / 1000.0f;
	GetU16( p );
	h.tracks = GetU16( p ); h.shots = GetU16( p );
	return true;
}

// sample: ms(2) origin(9) pitch(2) yaw(2) viewHeight(2) seq(2) gait(2) frame(2) rate(2) gaitframe(2) wmodel(2) vmodel(2) anim(1) animStartMs(2) flags(1) team(1) bodyYaw(2) blending(2) controller(4) fov(1) weaponId(1) = 46 (P15cc.4; flags bit 2 = on ground)
static const int kSampleBytes = 46;
static const int kTrackHead = 1 + 1 + 2;

int PackRenderAmt( int a )
{
	if( a <= 0 ) return 0;
	if( a >= 255 ) return 31;
	if( a == 102 ) return 30;
	return a > 29 ? 29 : a;
}
int UnpackRenderAmt( int code )
{
	code &= 31;
	return code == 31 ? 255 : ( code == 30 ? 102 : code );
}

int EncodeTrackChunk( int slot, const Sample *s, int count, float windowStart, unsigned char *out, int cap, int &written )
{
	written = 0;
	int fit = ( cap - kTrackHead ) / kSampleBytes;
	if( fit > count ) fit = count;
	if( fit <= 0 ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::Track ); PutU8( p, slot ); PutU16( p, fit );
	for( int i = 0; i < fit; i++ )
	{
		const Sample &a = s[i];
		PutU16( p, QMs( a.time - windowStart ));
		PutU24( p, QPos( a.origin[0] )); PutU24( p, QPos( a.origin[1] )); PutU24( p, QPos( a.origin[2] ));
		PutU16( p, QAng( a.pitch )); PutU16( p, QAng( a.yaw )); PutU16( p, QFixed( a.viewHeight ));
		PutU16( p, a.sequence ); PutU16( p, a.gaitSequence );
		PutU16( p, QFrame( a.frame )); PutU16( p, QFixed( a.framerate )); PutU16( p, QFrame( a.gaitFrame ));
		PutU16( p, a.weaponModel ); PutU16( p, a.viewModel );
		PutU8( p, a.weaponAnim ); PutU16( p, QMsSigned( a.weaponAnimStart - windowStart ));
		PutU8( p, ( a.alive ? 1 : 0 ) | ( a.ducking ? 2 : 0 ) | ( a.onGround ? 4 : 0 ) | ( PackRenderAmt( a.renderAmt ) << 3 )); PutU8( p, a.team );
		PutU16( p, QAng( a.bodyYaw ));
		for( int k = 0; k < 2; k++ ) PutU8( p, a.blending[k] );
		for( int k = 0; k < 4; k++ ) PutU8( p, a.controller[k] );
		PutU8( p, a.fov ); PutU8( p, tf_attach_net::PackWeaponByte( a.weaponId, (tf_weapon_attach::ItemId)a.attach ));
	}
	written = fit;
	return (int)( p - out );
}

bool DecodeTrackChunk( const unsigned char *in, int len, float windowStart, int &slot, std::vector<Sample> &appendTo )
{
	if( len < kTrackHead || in[0] != (unsigned char)MsgType::Track ) return false;
	const unsigned char *p = in + 1;
	slot = GetU8( p );
	int n = GetU16( p );
	if( len < kTrackHead + n * kSampleBytes ) return false;
	for( int i = 0; i < n; i++ )
	{
		Sample a;
		a.time = windowStart + GetU16( p ) / 1000.0f;
		a.origin[0] = DPos( GetU24( p )); a.origin[1] = DPos( GetU24( p )); a.origin[2] = DPos( GetU24( p ));
		a.pitch = DAng( GetU16( p )); a.yaw = DAng( GetU16( p )); a.viewHeight = DFixed( GetU16( p ));
		a.sequence = (short)GetU16( p ); a.gaitSequence = (short)GetU16( p );
		a.frame = DFrame( GetU16( p )); a.framerate = DFixed( GetU16( p )); a.gaitFrame = DFrame( GetU16( p ));
		a.weaponModel = (short)GetU16( p ); a.viewModel = (short)GetU16( p );
		a.weaponAnim = (unsigned char)GetU8( p ); a.weaponAnimStart = windowStart + (short)GetU16( p ) / 1000.0f;
		int fl = GetU8( p ); a.alive = ( fl & 1 ) != 0; a.ducking = ( fl & 2 ) != 0; a.onGround = ( fl & 4 ) != 0; a.renderAmt = (unsigned char)UnpackRenderAmt( fl >> 3 );
		a.team = (unsigned char)GetU8( p );
		a.bodyYaw = DAng( GetU16( p ));
		for( int k = 0; k < 2; k++ ) a.blending[k] = (unsigned char)GetU8( p );
		for( int k = 0; k < 4; k++ ) a.controller[k] = (unsigned char)GetU8( p );
		a.fov = (unsigned char)GetU8( p );
		{ int wid = 0; tf_weapon_attach::ItemId hand = tf_weapon_attach::ItemId::None; tf_attach_net::UnpackWeaponByte( GetU8( p ), wid, hand ); a.weaponId = (unsigned char)wid; a.attach = (unsigned char)hand; }
		a.animTime = a.time;
		appendTo.push_back( a );
	}
	return true;
}

static const int kShotBytes = 3;
static const int kShotHead = 1 + 1 + 2;

int EncodeShots( int slot, const Shot *s, int count, float windowStart, unsigned char *out, int cap, int &written )
{
	written = 0;
	int fit = ( cap - kShotHead ) / kShotBytes;
	if( fit > count ) fit = count;
	if( fit <= 0 ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::Shots ); PutU8( p, slot ); PutU16( p, fit );
	for( int i = 0; i < fit; i++ ) { PutU16( p, QMs( s[i].time - windowStart )); PutU8( p, s[i].weaponId ); }
	written = fit;
	return (int)( p - out );
}

bool DecodeShots( const unsigned char *in, int len, float windowStart, int &slot, std::vector<Shot> &appendTo )
{
	if( len < kShotHead || in[0] != (unsigned char)MsgType::Shots ) return false;
	const unsigned char *p = in + 1;
	slot = GetU8( p );
	int n = GetU16( p );
	if( len < kShotHead + n * kShotBytes ) return false;
	for( int i = 0; i < n; i++ )
	{
		Shot s;
		s.time = windowStart + GetU16( p ) / 1000.0f;
		s.weaponId = (unsigned char)GetU8( p );
		appendTo.push_back( s );
	}
	return true;
}

float LerpGaitFrame( float a, float b, float f, float gaitFrames )
{
	if( b >= a ) return a + ( b - a ) * f;
	if( gaitFrames <= 0.0f || a - b < gaitFrames * 0.5f ) return a + ( b - a ) * f;	// unknown length, or a small step back: no wrap
	float v = a + ( b + gaitFrames - a ) * f;
	return v >= gaitFrames ? v - gaitFrames : v;
}

float LerpBodyYaw( float a, float b, float f )
{
	float d = WrapDeg( b - a );
	if( fabsf( d ) > kBodyYawSnapDeg ) return a;
	return WrapDeg( a + d * f );
}

BodyPose PuppetBodyPose( const Sample &s, bool viewYawCompat )
{
	BodyPose bp;
	if( viewYawCompat )
	{
		bp.yaw = s.yaw;
		bp.blending[0] = bp.blending[1] = 127;
		for( int k = 0; k < 4; k++ ) bp.controller[k] = 127;
		return bp;
	}
	bp.yaw = s.bodyYaw;
	for( int k = 0; k < 2; k++ ) bp.blending[k] = s.blending[k];
	for( int k = 0; k < 4; k++ ) bp.controller[k] = s.controller[k];
	return bp;
}

bool ReplayScoped( int weaponId, int fov, int attachItem )
{
	return tf_scope::ScopeFor( weaponId, (tf_weapon_attach::ItemId)attachItem ) != nullptr && tf_scope::IsZoomedFov( (float)fov );
}

int ReplayFov( int recordedFov, int watcherDefaultFov )
{
	return recordedFov > 0 ? recordedFov : watcherDefaultFov;
}

bool SampleAt( const std::vector<Sample> &track, float t, Sample &out, float gaitFrames )
{
	if( track.empty() || t < track.front().time || t > track.back().time ) return false;
	size_t i = 0;
	while( i + 1 < track.size() && track[i + 1].time <= t ) i++;
	const Sample &a = track[i];
	out = a;
	out.animTime = a.time;
	if( i + 1 >= track.size() ) return true;
	const Sample &b = track[i + 1];
	float span = b.time - a.time;
	if( span <= 0.0f ) return true;
	if( a.renderAmt != 0 && span > tf_ghost_rules::kGhostGapSeconds )	// P15cf.7: a ghost's samples were cut between these two (the watcher may not see him there): not drawn across the cut (tf_ghost_rules::kGhostGapSeconds)
	{
		out.renderAmt = 255;
		return true;
	}
	float f = ( t - a.time ) / span;
	out.time = t;
	out.animTime = a.time;
	for( int k = 0; k < 3; k++ ) out.origin[k] = a.origin[k] + ( b.origin[k] - a.origin[k] ) * f;
	out.pitch = a.pitch + WrapDeg( b.pitch - a.pitch ) * f;
	out.yaw = WrapDeg( a.yaw + WrapDeg( b.yaw - a.yaw ) * f );
	out.viewHeight = a.viewHeight + ( b.viewHeight - a.viewHeight ) * f;
	if( fabsf( WrapDeg( b.bodyYaw - a.bodyYaw )) <= kBodyYawSnapDeg )	// no gait flip: the body pose is interpolated, else it is the earlier sample's (they flip together)
	{
		out.bodyYaw = LerpBodyYaw( a.bodyYaw, b.bodyYaw, f );
		for( int k = 0; k < 2; k++ ) out.blending[k] = (unsigned char)( a.blending[k] + ( b.blending[k] - a.blending[k] ) * f + 0.5f );
		for( int k = 0; k < 4; k++ ) out.controller[k] = (unsigned char)( a.controller[k] + ( b.controller[k] - a.controller[k] ) * f + 0.5f );
	}
	if( a.gaitSequence == b.gaitSequence ) out.gaitFrame = LerpGaitFrame( a.gaitFrame, b.gaitFrame, f, gaitFrames );
	return true;
}
float MarkerHeadHeight( bool alive, bool ducking )
{
	if( !alive ) return kMarkerHeadDead;
	return ducking ? kMarkerHeadDucking : kMarkerHeadStanding;
}

MarkerLayout MarkerLayoutFor( int screenW, int screenH, int labelW, int labelH )
{
	MarkerLayout l;
	l.screenW = screenW; l.screenH = screenH; l.labelW = labelW; l.labelH = labelH;
	l.top = screenH / 12 + 48;			// under the two banner lines (DrawBanner: top = H / 12, second line at top + 20)
	l.bottom = screenH - screenH / 8 - 32;		// over "SPACE: skip" (H - H / 8 - 24) and the progress bar
	l.margin = 8;
	return l;
}

bool Puppeted( int slot, int killerSlot, int sampleCount )
{
	return slot > 0 && slot != killerSlot && sampleCount > 0;
}

static float ClampF( float v, float lo, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

Marker PlaceMarker( const MarkerLayout &l, float px, float py, bool behind )
{
	Marker m = {};
	const float hw = l.labelW * 0.5f, hh = l.labelH * 0.5f;
	if( !behind && px >= 0.0f && px <= l.screenW && py >= 0.0f && py <= l.screenH )
	{
		// on screen: the tag sits right over the head point, kept inside the safe band
		m.x = ClampF( px, l.margin + hw, l.screenW - l.margin - hw );
		m.y = ClampF( py - hh, l.top + hh, l.bottom - hh );
		return m;
	}
	// off screen or behind the camera: pinned on the border of the safe band, an arrow outside the tag pointing to him
	float dx = px - l.screenW * 0.5f, dy = py - l.screenH * 0.5f;
	float len = sqrtf( dx * dx + dy * dy );
	if( len < 0.001f ) { dx = 1.0f; dy = 0.0f; len = 1.0f; }
	dx /= len; dy /= len;
	const float pad = kMarkerArrowGap + kMarkerArrowSize * 2.0f;
	const float left = l.margin + hw + pad, right = l.screenW - l.margin - hw - pad;
	const float up = l.top + hh + pad, down = l.bottom - hh - pad;
	const float cx = ( left + right ) * 0.5f, cy = ( up + down ) * 0.5f, rw = ( right - left ) * 0.5f, rh = ( down - up ) * 0.5f;
	float t = 1.0e9f;
	if( fabsf( dx ) > 1.0e-4f ) t = rw / fabsf( dx );
	if( fabsf( dy ) > 1.0e-4f && rh / fabsf( dy ) < t ) t = rh / fabsf( dy );
	m.arrow = true;
	m.x = cx + dx * t;
	m.y = cy + dy * t;
	// the arrow sits just outside the tag along the direction (the distance from the tag centre to its box edge along the ray)
	float ext = 1.0e9f;
	if( fabsf( dx ) > 1.0e-4f ) ext = hw / fabsf( dx );
	if( fabsf( dy ) > 1.0e-4f && hh / fabsf( dy ) < ext ) ext = hh / fabsf( dy );
	m.arrowDirX = dx; m.arrowDirY = dy;
	m.arrowX = m.x + dx * ( ext + kMarkerArrowGap );
	m.arrowY = m.y + dy * ( ext + kMarkerArrowGap );
	return m;
}

bool LiveEntityReachesWatcher( const LiveEntityFacts &f )
{
	if( f.isHost ) return true;
	if( f.isPlayerOrNpc ) return false;
	if( f.isBrushModel ) return !f.hasOwner;
	if( f.movesFreely ) return false;
	return !f.hasOwner;
}

bool TempEntityNeedsSplit( bool broadcastDest, int msgType, bool anyWatcher )
{
	return anyWatcher && broadcastDest && msgType == kSvcTempEntity;
}

bool ClientDrawsTempEntity( bool killcamActive, unsigned short mark )
{
	return !killcamActive || mark == kReplayMark;
}

bool ClientRunsLiveEvent( bool killcamActive )
{
	return !killcamActive;
}

// ---- P15ca.18.4 ----
BrushClass BrushClassOf( const char *c )
{
	if( !c ) return BrushClass::None;
	if( !strcmp( c, "func_door" ) || !strcmp( c, "func_door_rotating" ) || !strcmp( c, "momentary_door" )) return BrushClass::Door;
	if( !strcmp( c, "func_plat" ) || !strcmp( c, "func_platrot" ) || !strcmp( c, "func_trackchange" )) return BrushClass::Lift;
	if( !strcmp( c, "func_train" ) || !strcmp( c, "func_tracktrain" )) return BrushClass::Train;
	if( !strcmp( c, "func_rotating" )) return BrushClass::Rotating;
	if( !strcmp( c, "func_pushable" )) return BrushClass::Pushable;
	if( !strcmp( c, "func_breakable" )) return BrushClass::Breakable;
	if( !strcmp( c, "func_button" ) || !strcmp( c, "func_rot_button" )) return BrushClass::Button;
	return BrushClass::None;
}

bool BrushStateDiffers( const BrushSample &a, const BrushSample &b )
{
	if( a.flags != b.flags || a.renderMode != b.renderMode || a.renderAmt != b.renderAmt ) return true;
	for( int k = 0; k < 3; k++ )
	{
		if( fabsf( a.origin[k] - b.origin[k] ) > 0.05f ) return true;
		if( fabsf( WrapDeg( a.angles[k] - b.angles[k] )) > 0.05f ) return true;
	}
	return false;
}

bool BrushRecordDue( const BrushSample &last, const BrushSample &cur, float minGap )
{
	if( !BrushStateDiffers( last, cur )) return false;
	if( last.flags != cur.flags || last.renderMode != cur.renderMode || last.renderAmt != cur.renderAmt ) return true;	// appears, breaks, turns solid: at once
	return cur.time - last.time >= minGap;
}

void BrushPrune( std::vector<BrushSample> &s, float cutoff )
{
	size_t keep = 0;	// the index of the last sample older than the cutoff
	for( size_t i = 0; i < s.size(); i++ ) if( s[i].time < cutoff ) keep = i;
	if( keep > 0 ) s.erase( s.begin(), s.begin() + keep );
}

bool BrushNeedsSending( const std::vector<BrushSample> &s, float from )
{
	for( const BrushSample &x : s ) if( x.time >= from ) return true;
	return false;
}

void BrushWindow( const std::vector<BrushSample> &s, bool existedBefore, float from, float to, std::vector<BrushSample> &out )
{
	out.clear();
	if( s.empty()) return;
	int carry = -1;
	for( size_t i = 0; i < s.size(); i++ ) if( s[i].time <= from ) carry = (int)i;
	BrushSample lead;
	if( carry >= 0 ) lead = s[carry];
	else
	{
		lead = s[0];
		if( !existedBefore ) lead.flags = 0;	// created inside the history: nothing there before its first sample
	}
	lead.time = from;
	out.push_back( lead );
	for( size_t i = 0; i < s.size(); i++ )
		if( s[i].time > from && s[i].time <= to ) out.push_back( s[i] );
}

bool BrushAt( const std::vector<BrushSample> &s, float t, BrushSample &out )
{
	if( s.empty()) return false;
	if( t <= s.front().time ) { out = s.front(); return true; }
	size_t i = 0;
	while( i + 1 < s.size() && s[i + 1].time <= t ) i++;
	out = s[i];
	if( i + 1 >= s.size()) return true;
	const BrushSample &a = s[i], &b = s[i + 1];
	const float span = b.time - a.time;
	if( span <= 0.0f || !( a.flags & kBrushExists ) || !( b.flags & kBrushExists )) return true;
	const float f = ( t - a.time ) / span;
	for( int k = 0; k < 3; k++ )
	{
		out.origin[k] = a.origin[k] + ( b.origin[k] - a.origin[k] ) * f;
		out.angles[k] = WrapDeg( a.angles[k] + WrapDeg( b.angles[k] - a.angles[k] ) * f );
	}
	out.time = t;
	return true;
}

// chunk: type(1) key(2) index(2) model(2) class(1) n(2), then per sample ms(2) origin(3 x 3) angles(3 x 2) flags(1) rendermode(1) renderamt(1) = 20
static const int kBrushHead = 1 + 2 + 2 + 2 + 1 + 2, kBrushBytes = 20;

int EncodeBrushChunk( int key, int index, int modelIndex, BrushClass cls, const BrushSample *s, int count, float windowStart, unsigned char *out, int cap, int &written )
{
	written = 0;
	int fit = ( cap - kBrushHead ) / kBrushBytes;
	if( fit > count ) fit = count;
	if( fit <= 0 ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::Brush ); PutU16( p, key ); PutU16( p, index ); PutU16( p, modelIndex ); PutU8( p, (int)cls ); PutU16( p, fit );
	for( int i = 0; i < fit; i++ )
	{
		const BrushSample &a = s[i];
		PutU16( p, QMs( a.time - windowStart ));
		PutU24( p, QPos( a.origin[0] )); PutU24( p, QPos( a.origin[1] )); PutU24( p, QPos( a.origin[2] ));
		PutU16( p, QAng( a.angles[0] )); PutU16( p, QAng( a.angles[1] )); PutU16( p, QAng( a.angles[2] ));
		PutU8( p, a.flags ); PutU8( p, a.renderMode ); PutU8( p, a.renderAmt );
	}
	written = fit;
	return (int)( p - out );
}

bool DecodeBrushChunk( const unsigned char *in, int len, float windowStart, int &key, int &index, int &modelIndex, BrushClass &cls, std::vector<BrushSample> &appendTo )
{
	if( len < kBrushHead || in[0] != (unsigned char)MsgType::Brush ) return false;
	const unsigned char *p = in + 1;
	key = GetU16( p ); index = GetU16( p ); modelIndex = GetU16( p ); cls = (BrushClass)GetU8( p );
	const int n = GetU16( p );
	if( len < kBrushHead + n * kBrushBytes ) return false;
	for( int i = 0; i < n; i++ )
	{
		BrushSample a = {};
		a.time = windowStart + GetU16( p ) / 1000.0f;
		a.origin[0] = DPos( GetU24( p )); a.origin[1] = DPos( GetU24( p )); a.origin[2] = DPos( GetU24( p ));
		a.angles[0] = DAng( GetU16( p )); a.angles[1] = DAng( GetU16( p )); a.angles[2] = DAng( GetU16( p ));
		a.flags = (unsigned char)GetU8( p ); a.renderMode = (unsigned char)GetU8( p ); a.renderAmt = (unsigned char)GetU8( p );
		appendTo.push_back( a );
	}
	return true;
}

// sound: type(1) key(2) ms(2) channel(1) volume(1) attenuation(1) len(1) name
int EncodeBrushSound( int key, const BrushSound &s, float windowStart, unsigned char *out, int cap )
{
	const int len = (int)s.name.size() > 60 ? 60 : (int)s.name.size();
	if( cap < 9 + len ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::BrushSound ); PutU16( p, key ); PutU16( p, QMs( s.time - windowStart ));
	PutU8( p, s.channel ); PutU8( p, s.volume ); PutU8( p, s.attenuation ); PutU8( p, len );
	for( int i = 0; i < len; i++ ) PutU8( p, (unsigned char)s.name[i] );
	return (int)( p - out );
}

bool DecodeBrushSound( const unsigned char *in, int len, float windowStart, int &key, BrushSound &out )
{
	if( len < 9 || in[0] != (unsigned char)MsgType::BrushSound ) return false;
	const unsigned char *p = in + 1;
	key = GetU16( p );
	out.time = windowStart + GetU16( p ) / 1000.0f;
	out.channel = (unsigned char)GetU8( p ); out.volume = (unsigned char)GetU8( p ); out.attenuation = (unsigned char)GetU8( p );
	const int n = GetU8( p );
	if( len < 9 + n ) return false;
	out.name.assign( (const char *)p, n );
	return true;
}

bool BrushSuppressLive( bool killcamActive, bool recorded ) { return killcamActive && recorded; }

bool BrushSoundReplayable( const char *name )
{
	return name && name[0] && name[0] != '!' && name[0] != '#' && name[0] != '*';	// not a sentence or a stream
}

int BrushSoundChannel( int channel ) { return channel == kChanStatic ? 4 : channel; }	// CHAN_BODY

bool StaticSoundNeedsSilencing( int channel, int soundFlags )
{
	return channel == kChanStatic && !( soundFlags & ( kSndStop | kSndChangeVol | kSndChangePitch ));
}

// silence: type(1) entity(2) channel(1) len(1) name
int EncodeSilence( int entIndex, int channel, const char *sample, unsigned char *out, int cap )
{
	const int len = sample ? (int)strlen( sample ) : 0;
	const int n = len > 80 ? 80 : len;
	if( n == 0 || cap < 5 + n ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::SilenceStatic ); PutU16( p, entIndex ); PutU8( p, channel ); PutU8( p, n );
	for( int i = 0; i < n; i++ ) PutU8( p, (unsigned char)sample[i] );
	return (int)( p - out );
}

bool DecodeSilence( const unsigned char *in, int len, int &entIndex, int &channel, std::string &sample )
{
	if( len < 5 || in[0] != (unsigned char)MsgType::SilenceStatic ) return false;
	const unsigned char *p = in + 1;
	entIndex = GetU16( p ); channel = GetU8( p );
	const int n = GetU8( p );
	if( len < 5 + n ) return false;
	sample.assign( (const char *)p, n );
	return true;
}

LiveMsgAction LiveMessageAction( LiveMsg k )
{
	switch( k )
	{
	case LiveMsg::TempEntity: case LiveMsg::Shake: case LiveMsg::Fade: case LiveMsg::Flash: case LiveMsg::Particle: case LiveMsg::BombSound: case LiveMsg::MusicFade:
		return LiveMsgAction::Drop;
	case LiveMsg::Decal: case LiveMsg::PostFx:
		return LiveMsgAction::Defer;
	default:
		return LiveMsgAction::Pass;
	}
}

bool MessageNeedsSplit( bool broadcastDest, LiveMsgAction action, bool anyWatcher )
{
	return anyWatcher && broadcastDest && action != LiveMsgAction::Pass;
}

bool MessageHeldForWatcher( bool destIsOneClient, bool thatClientWatches, LiveMsgAction action )
{
	return destIsOneClient && thatClientWatches && action != LiveMsgAction::Pass;
}

bool GateOn( bool playing, bool skipped, bool graceOn, float graceUntil, float now )
{
	if( playing && !skipped ) return true;
	return graceOn && now < graceUntil;
}

bool HidesLiveEntities( bool hasView, bool final, bool playing, bool skipped, bool graceOn, float graceUntil, float now )
{
	if( hasView && playing && ( final || !skipped )) return true;
	return graceOn && now < graceUntil;
}

bool EventParkable( bool globalEvent, bool hasInvoker )
{
	return hasInvoker && !globalEvent;
}

bool VoiceListens( bool listenerWatches, int listener, int talker )
{
	return !listenerWatches || listener == talker;
}

// ---- P15cc.1: grenades ----
// chunk: type(1) key(2) weapon(1) model(2) sequence(2) flags(1) n(2), then per sample ms(2) origin(3 x 3) angles(3 x 2) flags(1) = 18
static const int kGrenHead = 1 + 2 + 1 + 2 + 2 + 1 + 2, kGrenBytes = 18;
// events: type(1) key(2) n(1), then per event ms(2) kind(1) origin(3 x 3) = 12
static const int kGrenEvHead = 1 + 2 + 1, kGrenEvBytes = 12;

int EncodeGrenadeChunk( int key, int weaponId, int modelIndex, int sequence, unsigned char flags, const BrushSample *s, int count, float windowStart, unsigned char *out, int cap, int &written )
{
	written = 0;
	int fit = ( cap - kGrenHead ) / kGrenBytes;
	if( fit > count ) fit = count;
	if( fit <= 0 ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::Grenade ); PutU16( p, key ); PutU8( p, weaponId ); PutU16( p, modelIndex ); PutU16( p, sequence ); PutU8( p, flags ); PutU16( p, fit );
	for( int i = 0; i < fit; i++ )
	{
		const BrushSample &a = s[i];
		PutU16( p, QMs( a.time - windowStart ));
		PutU24( p, QPos( a.origin[0] )); PutU24( p, QPos( a.origin[1] )); PutU24( p, QPos( a.origin[2] ));
		PutU16( p, QAng( a.angles[0] )); PutU16( p, QAng( a.angles[1] )); PutU16( p, QAng( a.angles[2] ));
		PutU8( p, a.flags );
	}
	written = fit;
	return (int)( p - out );
}

bool DecodeGrenadeChunk( const unsigned char *in, int len, float windowStart, int &key, int &weaponId, int &modelIndex, int &sequence, unsigned char &flags, std::vector<BrushSample> &appendTo )
{
	if( len < kGrenHead || in[0] != (unsigned char)MsgType::Grenade ) return false;
	const unsigned char *p = in + 1;
	key = GetU16( p ); weaponId = GetU8( p ); modelIndex = GetU16( p ); sequence = GetU16( p ); flags = (unsigned char)GetU8( p );
	const int n = GetU16( p );
	if( len < kGrenHead + n * kGrenBytes ) return false;
	for( int i = 0; i < n; i++ )
	{
		BrushSample a = {};
		a.time = windowStart + GetU16( p ) / 1000.0f;
		a.origin[0] = DPos( GetU24( p )); a.origin[1] = DPos( GetU24( p )); a.origin[2] = DPos( GetU24( p ));
		a.angles[0] = DAng( GetU16( p )); a.angles[1] = DAng( GetU16( p )); a.angles[2] = DAng( GetU16( p ));
		a.flags = (unsigned char)GetU8( p );
		appendTo.push_back( a );
	}
	return true;
}

int EncodeGrenadeEvents( int key, const GrenadeEvent *e, int count, float windowStart, unsigned char *out, int cap, int &written )
{
	written = 0;
	int fit = ( cap - kGrenEvHead ) / kGrenEvBytes;
	if( fit > count ) fit = count;
	if( fit > 255 ) fit = 255;
	if( fit <= 0 ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::GrenadeEvents ); PutU16( p, key ); PutU8( p, fit );
	for( int i = 0; i < fit; i++ )
	{
		PutU16( p, QMs( e[i].time - windowStart )); PutU8( p, (int)e[i].kind );
		PutU24( p, QPos( e[i].origin[0] )); PutU24( p, QPos( e[i].origin[1] )); PutU24( p, QPos( e[i].origin[2] ));
	}
	written = fit;
	return (int)( p - out );
}

bool DecodeGrenadeEvents( const unsigned char *in, int len, float windowStart, int &key, std::vector<GrenadeEvent> &appendTo )
{
	if( len < kGrenEvHead || in[0] != (unsigned char)MsgType::GrenadeEvents ) return false;
	const unsigned char *p = in + 1;
	key = GetU16( p );
	const int n = GetU8( p );
	if( len < kGrenEvHead + n * kGrenEvBytes ) return false;
	for( int i = 0; i < n; i++ )
	{
		GrenadeEvent e = {};
		e.time = windowStart + GetU16( p ) / 1000.0f;
		e.kind = (GrenadeEventKind)GetU8( p );
		e.origin[0] = DPos( GetU24( p )); e.origin[1] = DPos( GetU24( p )); e.origin[2] = DPos( GetU24( p ));
		appendTo.push_back( e );
	}
	return true;
}

bool GrenadeSampleSent( bool killing, const std::vector<Interval> &visible, float t )
{
	return killing || InIntervals( visible, t );
}

void GrenadeGate( const std::vector<BrushSample> &w, bool killing, const std::vector<Interval> &visible, std::vector<BrushSample> &out )
{
	out.clear();
	bool prevIn = false;
	for( size_t i = 0; i < w.size(); i++ )
	{
		const bool in = GrenadeSampleSent( killing, visible, w[i].time );
		if( in && !prevIn && i > 0 )
		{
			BrushSample m = w[i];	// the run starts: not there until its first sample
			m.flags = 0; m.time = w[i].time - 0.001f;
			if( out.empty() || m.time > out.back().time ) out.push_back( m );
		}
		if( !in && prevIn && !out.empty())
		{
			BrushSample m = out.back();	// the run ended: it stays where it was seen, then is gone
			m.flags = 0; m.time = w[i].time;
			out.push_back( m );
		}
		if( in ) out.push_back( w[i] );
		prevIn = in;
	}
}

// ---- P15cq.8: hostages ----
// chunk: type(1) key(2) model(2) n(2), then per sample ms(2) origin(3 x 3) yaw(1) sequence(1) frame(1) framerate(1, signed, x 1/16) flags(1) bar(1) = 17
static const int kNpcHead = 1 + 2 + 2 + 2, kNpcBytes = 17;

int EncodeNpcChunk( int key, int modelIndex, const NpcSample *s, int count, float windowStart, unsigned char *out, int cap, int &written )
{
	written = 0;
	int fit = ( cap - kNpcHead ) / kNpcBytes;
	if( fit > count ) fit = count;
	if( fit <= 0 ) return 0;
	unsigned char *p = out;
	PutU8( p, (int)MsgType::Npc ); PutU16( p, key ); PutU16( p, modelIndex ); PutU16( p, fit );
	for( int i = 0; i < fit; i++ )
	{
		const NpcSample &a = s[i];
		PutU16( p, QMs( a.time - windowStart ));
		PutU24( p, QPos( a.origin[0] )); PutU24( p, QPos( a.origin[1] )); PutU24( p, QPos( a.origin[2] ));
		PutU8( p, (int)floorf( WrapDeg( a.yaw ) / 360.0f * 256.0f + 0.5f ) & 255 );
		PutU8( p, Clamp( (int)a.sequence, 0, 255 ));
		PutU8( p, Clamp( (int)floorf( a.frame + 0.5f ), 0, 255 ));
		PutU8( p, Clamp( (int)floorf( a.framerate * 16.0f + 0.5f ), -127, 127 ) & 255 );
		PutU8( p, a.flags );
		PutU8( p, a.bar > 100 ? 0 : a.bar );
	}
	written = fit;
	return (int)( p - out );
}

bool DecodeNpcChunk( const unsigned char *in, int len, float windowStart, int &key, int &modelIndex, std::vector<NpcSample> &appendTo )
{
	if( len < kNpcHead || in[0] != (unsigned char)MsgType::Npc ) return false;
	const unsigned char *p = in + 1;
	key = GetU16( p ); modelIndex = GetU16( p );
	const int n = GetU16( p );
	if( len < kNpcHead + n * kNpcBytes ) return false;
	for( int i = 0; i < n; i++ )
	{
		NpcSample a = {};
		a.time = windowStart + GetU16( p ) / 1000.0f;
		a.origin[0] = DPos( GetU24( p )); a.origin[1] = DPos( GetU24( p )); a.origin[2] = DPos( GetU24( p ));
		a.yaw = DAng( GetU8( p ) << 8 );
		a.sequence = (short)GetU8( p );
		a.frame = (float)GetU8( p );
		a.framerate = (float)(signed char)GetU8( p ) / 16.0f;
		a.flags = (unsigned char)GetU8( p );
		const int bar = GetU8( p );
		a.bar = bar > 100 ? 0 : (unsigned char)bar;
		a.animTime = a.time;
		appendTo.push_back( a );
	}
	return true;
}

NpcView WatcherView( int watcherTeam )
{
	return watcherTeam == 1 ? NpcView::Rebels : watcherTeam == 2 ? NpcView::SpecialForce : NpcView::Everyone;
}

unsigned char NpcBarFor( NpcView v, unsigned char ledTeam, unsigned char health )
{
	if( ledTeam > 2 || health == 0 ) return 0;
	const int viewer = v == NpcView::Everyone ? 2 : 1, team = v == NpcView::Rebels ? 1 : v == NpcView::SpecialForce ? 2 : 0;
	if( !tf_hostage_hp::Shows( viewer, team, (tf_hostage_hp::LedTeam)ledTeam )) return 0;
	return health > 100 ? 100 : health;
}

const char *NpcViewName( NpcView v )
{
	return v == NpcView::Rebels ? "rebels" : v == NpcView::Everyone ? "everyone" : "sf";
}

bool NpcSampleAt( const std::vector<NpcSample> &track, float t, NpcSample &out )
{
	if( track.empty() || t < track.front().time ) return false;
	size_t i = 0;
	while( i + 1 < track.size() && track[i + 1].time <= t ) i++;
	const NpcSample &a = track[i];
	out = a;
	out.animTime = a.time;
	if( i + 1 >= track.size() ) return true;
	const NpcSample &b = track[i + 1];
	const float span = b.time - a.time;
	const unsigned char both = kNpcExists | kNpcVisible;
	if( span <= 0.0f || ( a.flags & both ) != both || ( b.flags & both ) != both ) return true;
	const float f = ( t - a.time ) / span;
	out.time = t;
	for( int k = 0; k < 3; k++ ) out.origin[k] = a.origin[k] + ( b.origin[k] - a.origin[k] ) * f;
	out.yaw = WrapDeg( a.yaw + WrapDeg( b.yaw - a.yaw ) * f );
	return true;
}

void NpcGate( const std::vector<NpcSample> &w, const std::vector<Interval> &visible, std::vector<NpcSample> &out )
{
	out.clear();
	bool prevIn = false;
	for( size_t i = 0; i < w.size(); i++ )
	{
		const bool in = InIntervals( visible, w[i].time );
		if( in ) { NpcSample a = w[i]; a.flags |= kNpcVisible; out.push_back( a ); }
		else if( prevIn )
		{
			NpcSample m = out.back();	// the run ended: it stays where it was seen, then is gone
			m.flags = 0; m.time = w[i].time;
			out.push_back( m );
		}
		prevIn = in;
	}
}

int BannerWeapon( int inflictorGrenadeId, int activeWeaponId )
{
	return inflictorGrenadeId > 0 ? inflictorGrenadeId : activeWeaponId;
}
}
