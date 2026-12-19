/*
tf_killcam.cpp - Tactical Force P15ca.14: the killcam rules (pure)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_killcam.h"
#include "tf_round_rules.h"
#include <math.h>
#include <string.h>
#include <algorithm>

namespace tf_killcam
{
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

// sample: ms(2) origin(9) pitch(2) yaw(2) viewHeight(2) seq(2) gait(2) frame(2) rate(2) wmodel(2) vmodel(2) anim(1) animStartMs(2) flags(1) team(1) = 34
static const int kSampleBytes = 34;
static const int kTrackHead = 1 + 1 + 2;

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
		PutU16( p, QFixed( a.frame )); PutU16( p, QFixed( a.framerate ));
		PutU16( p, a.weaponModel ); PutU16( p, a.viewModel );
		PutU8( p, a.weaponAnim ); PutU16( p, QMsSigned( a.weaponAnimStart - windowStart ));
		PutU8( p, ( a.alive ? 1 : 0 ) | ( a.ducking ? 2 : 0 )); PutU8( p, a.team );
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
		a.frame = DFixed( GetU16( p )); a.framerate = DFixed( GetU16( p ));
		a.weaponModel = (short)GetU16( p ); a.viewModel = (short)GetU16( p );
		a.weaponAnim = (unsigned char)GetU8( p ); a.weaponAnimStart = windowStart + (short)GetU16( p ) / 1000.0f;
		int fl = GetU8( p ); a.alive = ( fl & 1 ) != 0; a.ducking = ( fl & 2 ) != 0;
		a.team = (unsigned char)GetU8( p );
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

bool SampleAt( const std::vector<Sample> &track, float t, Sample &out )
{
	if( track.empty() || t < track.front().time || t > track.back().time ) return false;
	size_t i = 0;
	while( i + 1 < track.size() && track[i + 1].time <= t ) i++;
	const Sample &a = track[i];
	out = a;
	if( i + 1 >= track.size() ) return true;
	const Sample &b = track[i + 1];
	float span = b.time - a.time;
	if( span <= 0.0f ) return true;
	float f = ( t - a.time ) / span;
	out.time = t;
	for( int k = 0; k < 3; k++ ) out.origin[k] = a.origin[k] + ( b.origin[k] - a.origin[k] ) * f;
	out.pitch = a.pitch + WrapDeg( b.pitch - a.pitch ) * f;
	out.yaw = WrapDeg( a.yaw + WrapDeg( b.yaw - a.yaw ) * f );
	out.viewHeight = a.viewHeight + ( b.viewHeight - a.viewHeight ) * f;
	return true;
}
}
