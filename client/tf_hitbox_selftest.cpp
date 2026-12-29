/*
tf_hitbox_selftest.cpp - tf_hitbox_selftest console command (Tactical Force P15ct.9)
Compiled only when TF_DEV_TESTS is defined. Exercises the pure rules behind the hit boxes that follow the drawn pose: the lag compensation times (tf_hitbox_lag), the reconstruction of what a client drew
(tf_drawn_view), the shared pose (tf_drawn_pose, with the installed player models) and the CS shield box / shot scope rules (tf_hitbox_rules). The live stages are tf_test_hitbox on the server.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "bs_defs.h"
#include "tf_drawn_pose.h"
#include "tf_drawn_view.h"
#include "tf_hitbox_lag.h"
#include "tf_hitbox_rules.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

namespace
{
int g_passed, g_failed, g_skipped;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.001f ) { return fabsf( a - b ) <= eps; }

using namespace tf_hitbox_lag;

In MpIn( void )
{
	In in;
	memset( &in, 0, sizeof( in ));
	in.maxClients = 8; in.gameAllows = true; in.svUnlag = 1.0f; in.clientLc = true; in.fakeClient = false; in.spawned = true;
	in.latency = 0.1f; in.lerpMsec = 100.0f; in.updateInterval = 0.05f; in.maxUnlag = 0.5f; in.unlagPush = 0.0f; in.now = 100.0;
	return in;
}

void TestHitboxLagTimes( void )
{
	In in = MpIn();
	Out o = Times( in );
	Check( o.rewind && Near( (float)o.clientTime, 99.9f ) && Near( (float)o.rootTime, 99.8f ), "P15ct.9 Times: clientTime = now - latency, rootTime = clientTime - lerp" );
	in = MpIn(); in.maxClients = 1;
	Check( !Times( in ).rewind, "P15ct.9 Times: single-player never rewinds" );
	in = MpIn(); in.svUnlag = 0.0f;
	bool off = !Times( in ).rewind;
	in = MpIn(); in.gameAllows = false; off = off && !Times( in ).rewind;
	in = MpIn(); in.clientLc = false; off = off && !Times( in ).rewind;
	in = MpIn(); in.fakeClient = true; off = off && !Times( in ).rewind;
	in = MpIn(); in.spawned = false; off = off && !Times( in ).rewind;
	Check( off, "P15ct.9 Times: sv_unlag 0, the game refusing, cl_lc 0, a fake client, a client not spawned: no rewind (the current pose)" );
	in = MpIn(); in.latency = 3.0f; in.maxUnlag = 0.0f;
	o = Times( in );
	Check( Near( (float)( in.now - o.clientTime ), 1.5f ), "P15ct.9 Times: latency clamped to 1.5 s" );
	in = MpIn(); in.latency = 0.4f; in.maxUnlag = 0.25f;
	o = Times( in );
	Check( Near( (float)( in.now - o.clientTime ), 0.25f ), "P15ct.9 Times: latency clamped to sv_maxunlag" );
	in = MpIn(); in.latency = 0.4f; in.maxUnlag = -1.0f;
	o = Times( in );
	Check( Near( (float)( in.now - o.clientTime ), 0.0f ), "P15ct.9 Times: a negative sv_maxunlag counts as 0" );
	in = MpIn(); in.lerpMsec = 500.0f;
	o = Times( in );
	Check( Near( (float)( o.clientTime - o.rootTime ), 0.1f ), "P15ct.9 Times: lerp clamped to 0.1 s" );
	in = MpIn(); in.lerpMsec = 5.0f; in.updateInterval = 0.0167f;
	o = Times( in );
	Check( Near( (float)( o.clientTime - o.rootTime ), 0.0167f, 0.0005f ), "P15ct.9 Times: lerp raised to the update interval" );
	in = MpIn(); in.unlagPush = 0.03f;
	o = Times( in );
	Check( Near( (float)o.rootTime, 99.83f ) && Near( (float)o.clientTime, 99.9f ), "P15ct.9 Times: sv_unlagpush moves rootTime only" );
	in = MpIn(); in.batchAge = 0.02f;
	o = Times( in );
	Check( Near( (float)o.clientTime, 99.88f ) && Near( (float)o.rootTime, 99.78f ), "P15ct.9 Times: a command older than the last of its packet by batchAge is rewound that much further" );
	in = MpIn(); in.unlagPush = 5.0f;
	o = Times( in );
	Check( o.rootTime <= in.now, "P15ct.9 Times: rootTime never above now" );
}

// a synthetic model: sequence 0 looping 11 frames at 30 fps, 1 non-looping 31 frames, 2 looping 20 frames fading 20 / 30, 3 a snap sequence
tf_drawn_view::SeqInfo g_seqs[4] = { { 10, 30.0f, true, false, 0, 0 }, { 30, 30.0f, false, false, 0, 0 }, { 19, 20.0f, true, false, 20, 30 }, { 5, 10.0f, false, true, 0, 0 } };

tf_drawn_view::ModelInfo SyntheticModel( bool poseParams = false )
{
	tf_drawn_view::ModelInfo m;
	memset( &m, 0, sizeof( m ));
	m.seqs = g_seqs; m.numSeq = 4; m.hasPoseParams = poseParams;
	return m;
}

tf_drawn_view::Received State( double time, int seq, float frame, float animtime )
{
	tf_drawn_view::Received r;
	memset( &r, 0, sizeof( r ));
	r.time = time; r.animtime = animtime; r.frame = frame; r.framerate = 1.0f; r.sequence = seq;
	return r;
}

void TestDrawnViewFrame( void )
{
	using namespace tf_drawn_view;
	Received r = State( 10.0, 0, 128.0f, 10.0f );
	const float base = EstimateFrame( r, g_seqs[0], 10.0 );
	Check( Near( base, 5.0f ), "P15ct.9 EstimateFrame: frame 128 of 256 on a 10 frame sequence = 5" );
	Check( Near( EstimateFrame( r, g_seqs[0], 10.1 ), 8.0f ), "P15ct.9 EstimateFrame: advances by (time - animtime) * framerate * fps" );
	const float wrapped = EstimateFrame( r, g_seqs[0], 10.5 );	// 5 + 15 = 20 -> wraps to 0 on a 10 frame loop
	Check( Near( wrapped, 0.0f ), "P15ct.9 EstimateFrame: a looping sequence wraps" );
	r.frame = 0.0f;
	r.framerate = -1.0f;
	const float neg = EstimateFrame( r, g_seqs[0], 10.1 );	// -3 -> +10 = 7
	Check( Near( neg, 7.0f ), "P15ct.9 EstimateFrame: a negative frame on a loop wraps to the end" );
	r = State( 10.0, 1, 250.0f, 10.0f );
	Check( Near( EstimateFrame( r, g_seqs[1], 11.0 ), 30.0f ), "P15ct.9 EstimateFrame: a non-looping sequence clamps at its last frame" );
	r.framerate = -5.0f;
	Check( Near( EstimateFrame( r, g_seqs[1], 11.0 ), 0.0f ), "P15ct.9 EstimateFrame: a non-looping sequence clamps at 0" );
	r = State( 10.0, 0, 128.0f, 10.0f );
	Check( Near( EstimateFrame( r, g_seqs[0], 9.0 ), 5.0f ), "P15ct.9 EstimateFrame: clientTime before animtime does not advance" );
	tf_drawn_view::SeqInfo one = { 1, 30.0f, true, false, 0, 0 };
	Check( Near( EstimateFrame( r, one, 10.5 ), 15.0f ), "P15ct.9 EstimateFrame: a one frame sequence is not wrapped (the renderer only wraps numframes > 1)" );
	r.framerate = 0.0f;
	Check( Near( EstimateFrame( r, g_seqs[0], 12.0 ), 5.0f ), "P15ct.9 EstimateFrame: framerate 0 holds the frame" );
}

void TestDrawnViewGait( void )
{
	using namespace tf_drawn_view;
	Received r = State( 10.0, 0, 0.0f, 10.0f );
	r.gaitFrame = 6.0f;
	Check( Near( EstimateGaitFrame( r, 4.0f, g_seqs[0], 1.0f ), 6.0f ), "P15ct.9 EstimateGaitFrame: dadt 1 = the current gait frame" );
	Check( Near( EstimateGaitFrame( r, 4.0f, g_seqs[0], 0.0f ), 4.0f ), "P15ct.9 EstimateGaitFrame: dadt 0 = the previous distinct gait frame" );
	Check( Near( EstimateGaitFrame( r, 4.0f, g_seqs[0], 0.5f ), 5.0f ), "P15ct.9 EstimateGaitFrame: halfway between them" );
	r.gaitFrame = 1.0f;
	const float seam = EstimateGaitFrame( r, 9.0f, g_seqs[0], 0.5f );	// 9 -> 1 across the seam of a 10 frame loop: 9.5 / 0.5 -> 10 -> wraps to 0
	Check( Near( seam, 0.0f, 0.01f ) || Near( seam, 10.0f, 0.01f ), "P15ct.9 EstimateGaitFrame: LoopingLerp crosses the loop seam" );
	r.gaitFrame = 29.5f;
	Check( Near( EstimateGaitFrame( r, 20.0f, g_seqs[1], 1.0f ), 30.0f - 1.001f ), "P15ct.9 EstimateGaitFrame: a non-looping gait sequence clamps at numFrames - 1.001" );
	Received a = State( 10.0, 0, 0.0f, 10.0f ), b = State( 10.1, 0, 0.0f, 10.1f ), c = State( 10.2, 0, 0.0f, 10.2f );
	Check( Near( Interpolant( b, &a, 10.15 ), 0.5f ), "P15ct.9 Interpolant: (clientTime - animtime) / 0.1" );
	Check( Near( Interpolant( b, &a, 12.0 ), 2.0f ) && Near( Interpolant( b, &a, 9.0 ), 0.0f ), "P15ct.9 Interpolant: clamped to [0, 2]" );
	c.animtime = a.animtime + 0.005f;
	Check( Near( Interpolant( c, &a, 10.5 ), 1.0f ), "P15ct.9 Interpolant: animtime not advanced by 0.01 s -> 1" );
	Check( Near( Interpolant( a, nullptr, 10.5 ), 1.0f ), "P15ct.9 Interpolant: no previous state -> 1" );
}

void TestDrawnViewBlends( void )
{
	using namespace tf_drawn_view;
	tf_drawn_pose::Inputs in;
	Received prev = State( 10.0, 0, 0.0f, 10.0f ), cur = State( 10.1, 0, 0.0f, 10.1f );
	prev.blending[0] = 0; cur.blending[0] = 200; prev.blending[1] = 100; cur.blending[1] = 100;
	ModelInfo m = SyntheticModel( false );
	Received st[2] = { prev, cur };
	bool ok = Reconstruct( st, 2, 10.15, 10.15, m, in );
	Check( ok && Near( in.poseParams[0], 100.0f / 255.0f, 0.002f ) && Near( in.poseParams[1], 100.0f / 255.0f, 0.002f ), "P15ct.9 Reconstruct: the blending bytes are lerped by dadt (a model without pose parameters)" );
	m = SyntheticModel( true );
	prev.poseParams[2] = 0.0f; cur.poseParams[2] = 1.0f;
	st[0] = prev; st[1] = cur;
	ok = Reconstruct( st, 2, 10.125, 10.125, m, in );
	Check( ok && Near( in.poseParams[2], 0.25f, 0.002f ), "P15ct.9 Reconstruct: a model with pose parameters reads poseParams, lerped by dadt" );
	m = SyntheticModel( false );
	m.numCtrls = 1; m.ctrls[0].index = 0; m.ctrls[0].j = 0; m.ctrls[0].rloop = false;
	prev.controller[0] = 0; cur.controller[0] = 100;
	st[0] = prev; st[1] = cur;
	Reconstruct( st, 2, 10.15, 10.15, m, in );
	Check( in.controllers[0] == 50, "P15ct.9 Reconstruct: controllers lerp and round" );
	m.ctrls[0].rloop = true;
	prev.controller[0] = 250; cur.controller[0] = 10;
	st[0] = prev; st[1] = cur;
	Reconstruct( st, 2, 10.15, 10.15, m, in );	// a = (10+128)%256 = 138, b = (250+128)%256 = 122 -> 130 - 128 = 2
	Check( in.controllers[0] == 2, "P15ct.9 Reconstruct: an RLOOP controller wraps past 128" );
	m.ctrls[0].rloop = false;
	prev.controller[0] = 255; cur.controller[0] = 255;
	st[0] = prev; st[1] = cur;
	Reconstruct( st, 2, 10.9, 10.9, m, in );
	Check( in.controllers[0] == 255, "P15ct.9 Reconstruct: controllers are bound to 0..255" );
	Check( !Reconstruct( st, 0, 10.0, 10.0, m, in ), "P15ct.9 Reconstruct: no states -> false" );
	Received bad = State( 10.0, 99, 0.0f, 10.0f );
	Check( !Reconstruct( &bad, 1, 10.0, 10.0, m, in ), "P15ct.9 Reconstruct: a sequence out of range -> false" );
}

void TestDrawnViewCrossFade( void )
{
	using namespace tf_drawn_view;
	tf_drawn_pose::Inputs in;
	ModelInfo m = SyntheticModel();
	Received a = State( 10.0, 0, 128.0f, 10.0f ), b = State( 10.1, 2, 0.0f, 10.1f );
	Received st[2] = { a, b };
	bool ok = Reconstruct( st, 2, 10.15, 10.15, m, in );
	// fade = min( fadeOut of seq 0 = 0, fadeIn of seq 2 = 20 / 100 ) = 0 -> 0.2 s
	Check( ok && in.blendCount == 1 && in.blends[0].sequence == 0 && !in.blends[0].gaitSeq, "P15ct.9 CrossFade: an upper sequence change adds a blend of the old sequence" );
	const float s = 1.0f - 0.05f / 0.2f;
	Check( ok && Near( in.blends[0].weight, 3.0f * s * s - 2.0f * s * s * s, 0.001f ), "P15ct.9 CrossFade: the weight is the spline 3s^2 - 2s^3 of the elapsed fade (0.2 s when the sequences name none)" );
	Check( ok && in.blends[0].cycle > 0.0f && in.blends[0].cycle <= 1.0f, "P15ct.9 CrossFade: the old sequence continues from its estimated cycle" );
	ok = Reconstruct( st, 2, 10.5, 10.5, m, in );
	Check( ok && in.blendCount == 0, "P15ct.9 CrossFade: an expired fade adds nothing" );
	a = State( 10.0, 2, 0.0f, 10.0f ); b = State( 10.1, 0, 0.0f, 10.1f );
	st[0] = a; st[1] = b;
	Reconstruct( st, 2, 10.12, 10.12, m, in );	// min( fadeOut 30 / 100, fadeIn 0 ) = 0 -> 0.2
	Check( in.blendCount == 1 && Near( in.blends[0].weight, 3.0f * 0.9f * 0.9f - 2.0f * 0.9f * 0.9f * 0.9f, 0.002f ), "P15ct.9 CrossFade: a zero fade time falls back to 0.2 s" );
	a = State( 10.0, 0, 0.0f, 10.0f ); b = State( 10.1, 0, 0.0f, 10.1f );
	a.gaitSequence = 1; b.gaitSequence = 2;
	st[0] = a; st[1] = b;
	Reconstruct( st, 2, 10.12, 10.12, m, in );
	Check( in.blendCount == 1 && in.blends[0].gaitSeq && in.blends[0].sequence == 1, "P15ct.9 CrossFade: a gait sequence change marks the blend as a gait blend" );
	b = State( 10.1, 3, 0.0f, 10.1f );
	a = State( 10.0, 0, 0.0f, 10.0f );
	st[0] = a; st[1] = b;
	Reconstruct( st, 2, 10.12, 10.12, m, in );
	Check( in.blendCount == 0, "P15ct.9 CrossFade: a STUDIO_SNAP sequence adds no blend" );
	b = State( 10.1, 2, 0.0f, 10.1f ); b.noInterp = true;
	st[0] = a; st[1] = b;
	Reconstruct( st, 2, 10.12, 10.12, m, in );
	Check( in.blendCount == 0, "P15ct.9 CrossFade: EF_NOINTERP adds no blend" );
	Received many[12];
	for( int i = 0; i < 12; i++ ) many[i] = State( 10.0 + i * 0.005, i & 1 ? 2 : 0, 0.0f, 10.0f + i * 0.005f );
	Reconstruct( many, 12, 10.07, 10.07, m, in );
	Check( in.blendCount <= tf_drawn_pose::kMaxBlends && in.blendCount > 0, "P15ct.9 CrossFade: at most 8 blends (the ring)" );
}

void TestDrawnViewRoot( void )
{
	using namespace tf_drawn_view;
	tf_drawn_pose::Inputs in;
	ModelInfo m = SyntheticModel();
	Received a = State( 10.0, 0, 0.0f, 10.0f ), b = State( 10.1, 0, 0.0f, 10.1f );
	a.angles[1] = 350.0f; b.angles[1] = 10.0f; a.angles[0] = 30.0f; b.angles[0] = 30.0f;
	Received st[2] = { a, b };
	Reconstruct( st, 2, 10.1, 10.05, m, in );
	Check( Near( in.angles[1], 360.0f, 0.01f ) || Near( in.angles[1], 0.0f, 0.01f ), "P15ct.9 Root: the yaw slerps the short way across 350 -> 10" );
	Check( Near( in.angles[0], 0.0f ), "P15ct.9 Root: pitch zeroed" );
	Reconstruct( st, 2, 10.1, 9.0, m, in );
	Check( Near( in.angles[1], 350.0f, 0.01f ), "P15ct.9 Root: rootTime before the oldest state -> the oldest" );
	b.noInterp = true;
	st[1] = b;
	Reconstruct( st, 2, 10.1, 10.05, m, in );
	Check( Near( in.angles[1], 10.0f, 0.01f ), "P15ct.9 Root: a snap state resets the history (the older states are forgotten)" );
	a.origin[0] = 0.0f; a.origin[1] = 0.0f; b = State( 10.1, 0, 0.0f, 10.1f );
	b.origin[0] = 100.0f; b.angles[1] = 10.0f;
	st[0] = a; st[1] = b;
	Reconstruct( st, 2, 10.2, 10.05, m, in );
	Check( Near( in.origin[0], 50.0f, 0.01f ), "P15ct.9 Root: the origin is interpolated on the animtime axis at rootTime" );
	Reconstruct( st, 2, 10.2, 10.6, m, in );
	Check( Near( in.origin[0], 120.0f, 0.01f ), "P15ct.9 Root: extrapolates at most 1.2 of the span" );
}

void TestDrawnViewNow( void )
{
	using namespace tf_drawn_view;
	tf_drawn_pose::Inputs in;
	ModelInfo m = SyntheticModel();
	Received r = State( 10.0, 0, 64.0f, 10.0f );
	r.gaitSequence = 1; r.gaitFrame = 15.0f; r.blending[0] = 128; r.origin[0] = 5.0f; r.angles[0] = 40.0f; r.angles[1] = 90.0f;
	const bool ok = FromCurrent( r, m, in );
	Check( ok && in.sequence == 0 && Near( in.cycle, 0.25f ) && in.gaitSequence == 1 && Near( in.gaitCycle, 0.5f ) && in.blendCount == 0, "P15ct.9 FromCurrent: dadt 1, no blends, the frame as sent" );
	Check( Near( in.poseParams[0], 128.0f / 255.0f, 0.001f ) && Near( in.origin[0], 5.0f ) && Near( in.angles[1], 90.0f ) && Near( in.angles[0], 0.0f ), "P15ct.9 FromCurrent: the blending byte, the root and the pitch forced to 0" );
}

void TestHitboxSkipLastBox( void )
{
	const int terror[4] = { 0, 1, 2, 8 }, zombie[4] = { 0, 0, 0, 0 }, mid[4] = { 8, 0, 0, 2 };
	Check( tf_hitbox_rules::SkipLastBox( terror, 4 ) == 1, "P15ct.9 SkipLastBox: the last box is group 8 -> 1" );
	Check( tf_hitbox_rules::SkipLastBox( zombie, 4 ) == 0, "P15ct.9 SkipLastBox: the last box is another group (the zombie's Bomb box) -> 0" );
	Check( tf_hitbox_rules::SkipLastBox( mid, 4 ) == 0 && tf_hitbox_rules::ShieldBoxNotLast( mid, 4 ) && !tf_hitbox_rules::ShieldBoxNotLast( terror, 4 ), "P15ct.9 SkipLastBox: a group 8 box that is not last -> 0, reported by ShieldBoxNotLast" );
	Check( tf_hitbox_rules::SkipLastBox( terror, 0 ) == 0 && tf_hitbox_rules::SkipLastBox( nullptr, 3 ) == 0, "P15ct.9 SkipLastBox: no boxes -> 0" );
}

void TestSegmentMeetsCylinder( void )
{
	const float o[3] = { 0, 0, 0 };
	const float a1[3] = { -50, 0, 10 }, b1[3] = { 50, 0, 10 };
	Check( tf_hitbox_rules::SegmentMeetsCylinder( a1, b1, o, 20.0f, -36.0f, 36.0f ), "P15ct.9 SegmentMeetsCylinder: a segment through the cylinder hits" );
	const float a2[3] = { -50, 30, 10 }, b2[3] = { 50, 30, 10 };
	Check( !tf_hitbox_rules::SegmentMeetsCylinder( a2, b2, o, 20.0f, -36.0f, 36.0f ), "P15ct.9 SegmentMeetsCylinder: a segment beside it misses" );
	const float a3[3] = { -50, 0, 60 }, b3[3] = { 50, 0, 60 }, a4[3] = { -50, 0, -60 }, b4[3] = { 50, 0, -60 };
	Check( !tf_hitbox_rules::SegmentMeetsCylinder( a3, b3, o, 20.0f, -36.0f, 36.0f ) && !tf_hitbox_rules::SegmentMeetsCylinder( a4, b4, o, 20.0f, -36.0f, 36.0f ), "P15ct.9 SegmentMeetsCylinder: above and below miss" );
	const float a5[3] = { 2, 2, 0 }, b5[3] = { -3, 1, 5 };
	Check( tf_hitbox_rules::SegmentMeetsCylinder( a5, b5, o, 20.0f, -36.0f, 36.0f ), "P15ct.9 SegmentMeetsCylinder: a segment inside hits" );
	const float p[3] = { 5, 5, 5 }, far1[3] = { 100, 0, 0 };
	Check( tf_hitbox_rules::SegmentMeetsCylinder( p, p, o, 20.0f, -36.0f, 36.0f ) && !tf_hitbox_rules::SegmentMeetsCylinder( far1, far1, o, 20.0f, -36.0f, 36.0f ), "P15ct.9 SegmentMeetsCylinder: a zero length segment is a point test" );
	const float a6[3] = { -50, 0, 100 }, b6[3] = { 50, 0, -100 };
	Check( tf_hitbox_rules::SegmentMeetsCylinder( a6, b6, o, 20.0f, -36.0f, 36.0f ), "P15ct.9 SegmentMeetsCylinder: a steep segment through the middle hits" );
}

void TestHitboxBoxClass( void )
{
	using tf_hitbox_rules::BoxClass;
	bool core = true, limb = true;
	for( int g : { 0, 1, 2, 3 } ) core = core && tf_hitbox_rules::ClassOf( g ) == BoxClass::Core;
	for( int g : { 4, 5, 6, 7 } ) limb = limb && tf_hitbox_rules::ClassOf( g ) == BoxClass::Limb;
	Check( core && limb && tf_hitbox_rules::ClassOf( 8 ) == BoxClass::Shield, "P15ct.9 ClassOf: groups 0-3 Core, 4-7 Limb, 8 Shield" );
}

const char *const kModels[4] = { "models/player/terror/terror.mdl", "models/player/sas/sas.mdl", "models/player/vip/vip.mdl", "models/player/zombie/zombie.mdl" };

int FindSeq( const studiohdr_t *hdr, const char *name )
{
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	for( int i = 0; i < hdr->numseq; i++ )
		if( !strcmp( sd[i].label, name )) return i;
	return -1;
}

int FindBone( const studiohdr_t *hdr, const char *name )
{
	const mstudiobone_t *b = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	for( int i = 0; i < hdr->numbones; i++ )
		if( !strcmp( b[i].name, name )) return i;
	return -1;
}

void TestDrawnPoseLive( void )
{
	static CStudioBoneSetup bs;
	bool anyLoaded = false, allSupported = true;
	for( int k = 0; k < 4; k++ )
	{
		int len = 0;
		byte *file = gEngfuncs.COM_LoadFile( kModels[k], 5, &len );
		if( !file )
		{
			g_skipped++;
			gEngfuncs.Con_Printf( "SKIP TestDrawnPoseLive: %s is not installed (run scripts\\import-dev-assets.bat)\n", kModels[k] );
			continue;
		}
		anyLoaded = true;
		const studiohdr_t *hdr = (const studiohdr_t *)file;
		allSupported = allSupported && tf_drawn_pose::Supported( hdr, 0, 0 );
		if( k == 0 )
		{
			static matrix3x4 w0[MAXSTUDIOBONES], w1[MAXSTUDIOBONES];
			const int run = FindSeq( hdr, "run" ), idle = FindSeq( hdr, "ref_aim_ak47" ) >= 0 ? FindSeq( hdr, "ref_aim_ak47" ) : 0, head = FindBone( hdr, "Bip01 Head" ), foot = FindBone( hdr, "Bip01 L Foot" );
			tf_drawn_pose::Inputs in;
			memset( &in, 0, sizeof( in ));
			for( int c = 0; c < 4; c++ ) in.controllers[c] = 127;
			in.sequence = idle; in.cycle = 0.3f;
			const bool b0 = tf_drawn_pose::Build( hdr, bs, in, w0, MAXSTUDIOBONES );
			if( run >= 0 )
			{
				in.gaitSequence = run; in.gaitCycle = 0.4f;
				const bool b1 = tf_drawn_pose::Build( hdr, bs, in, w1, MAXSTUDIOBONES );
				// the gait layer owns the pelvis and the legs: the head keeps its distance to the pelvis (the upper body is carried, not re-posed), the foot does not
				const int pelvis = FindBone( hdr, "Bip01 Pelvis" );
				const float head0 = ( w0[head].GetOrigin() - w0[pelvis].GetOrigin()).Length(), head1 = ( w1[head].GetOrigin() - w1[pelvis].GetOrigin()).Length();
				const float foot0 = ( w0[foot].GetOrigin() - w0[pelvis].GetOrigin()).Length(), foot1 = ( w1[foot].GetOrigin() - w1[pelvis].GetOrigin()).Length();
				Check( b0 && b1 && pelvis >= 0 && foot >= 0 && head >= 0 && fabsf( foot1 - foot0 ) > 0.5f && fabsf( head1 - head0 ) < 0.01f, "P15ct.9 Build live: a gait layer re-poses the legs (foot to pelvis) and not the upper body (head to pelvis)" );
				memcpy( w0, w1, sizeof( w0 ));
			}
			else
			{
				g_skipped++;
				gEngfuncs.Con_Printf( "SKIP TestDrawnPoseLive: terror.mdl has no `run` sequence\n" );
			}
			in.poseParams[0] = 0.0f;
			tf_drawn_pose::Build( hdr, bs, in, w0, MAXSTUDIOBONES );
			in.poseParams[0] = 1.0f;
			tf_drawn_pose::Build( hdr, bs, in, w1, MAXSTUDIOBONES );
			if( run >= 0 )
			{
				const Vector dHead = w1[head].GetOrigin() - w0[head].GetOrigin(), dFoot = w1[foot].GetOrigin() - w0[foot].GetOrigin();
				Check( dHead.Length() > 0.5f && dFoot.Length() < 0.01f, "P15ct.9 Build live: a pitch blend change moves the head and not the (gait) feet" );
			}
			// the reach covers every hit box corner of 500 random poses
			const tf_drawn_pose::Reach reach = tf_drawn_pose::ComputeReach( hdr, bs );
			const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
			const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
			bool covered = reach.horizontal > 10.0f;
			srand( 12345 );
			float worst = 0.0f;
			for( int n = 0; n < 500 && covered; n++ )
			{
				int s;
				do { s = rand() % hdr->numseq; } while( sd[s].seqgroup != 0 );
				memset( &in, 0, sizeof( in ));
				for( int c = 0; c < 4; c++ ) in.controllers[c] = 127;
				in.sequence = s;
				in.cycle = ( rand() % 1000 ) / 1000.0f;
				in.poseParams[0] = ( rand() % 256 ) / 255.0f;
				in.poseParams[1] = ( rand() % 256 ) / 255.0f;
				in.origin[2] = 0.0f;
				if( !tf_drawn_pose::Build( hdr, bs, in, w0, MAXSTUDIOBONES ))
					continue;
				for( int i = 0; i < hdr->numhitboxes; i++ )
					for( int cn = 0; cn < 8; cn++ )
					{
						const Vector p( ( cn & 1 ) ? hb[i].bbmax[0] : hb[i].bbmin[0], ( cn & 2 ) ? hb[i].bbmax[1] : hb[i].bbmin[1], ( cn & 4 ) ? hb[i].bbmax[2] : hb[i].bbmin[2] );
						const Vector w = w0[hb[i].bone].VectorTransform( p );
						const float h = sqrtf( w.x * w.x + w.y * w.y );
						if( h > worst ) worst = h;
						if( h > reach.horizontal || w.z < reach.zMin || w.z > reach.zMax ) covered = false;
					}
			}
			Check( covered, "P15ct.9 ComputeReach: covers every hit box corner of 500 random poses" );
			gEngfuncs.Con_Printf( "  terror reach: horizontal %.1f (random worst %.1f), z %.1f .. %.1f\n", reach.horizontal, worst, reach.zMin, reach.zMax );
		}
		gEngfuncs.COM_FreeFile( file );
	}
	if( anyLoaded )
		Check( allSupported, "P15ct.9 Supported: terror, sas, vip and zombie have no IK, jiggle or autoplay sequence" );
}

void HitboxSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = 0;
	TestHitboxLagTimes();
	TestDrawnViewFrame();
	TestDrawnViewGait();
	TestDrawnViewBlends();
	TestDrawnViewCrossFade();
	TestDrawnViewRoot();
	TestDrawnViewNow();
	TestHitboxSkipLastBox();
	TestSegmentMeetsCylinder();
	TestHitboxBoxClass();
	TestDrawnPoseLive();
	gEngfuncs.Con_Printf( "tf_hitbox_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}
}

void TF_Hitbox_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_hitbox_selftest", HitboxSelfTest_f );
}

#endif // TF_DEV_TESTS
