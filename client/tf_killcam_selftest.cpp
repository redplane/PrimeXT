/*
tf_killcam_selftest.cpp - tf_killcam_selftest console command (Tactical Force P15ca.14)
Compiled only when TF_DEV_TESTS is defined. Checks the pure killcam module (game_shared/tf_killcam.*).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "tf_killcam.h"
#include "tf_round_rules.h"
#include "tf_viewmodel_opacity.h"
#include "weapons/tf_scope.h"
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/tf_weapon_attach.h"
#include "weapons/aug_a3.h"
#include "weapons/ak47.h"
#include "weapons/mp7.h"
#include "weapons/hk_usp.h"
#include <math.h>
#include <string.h>

using namespace tf_killcam;

static int g_passed, g_failed;
static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}
static bool Near( float a, float b, float eps = 0.001f ) { return fabsf( a - b ) <= eps; }
static float Wrap180( float a ) { while( a > 180.0f ) a -= 360.0f; while( a <= -180.0f ) a += 360.0f; return a; }

static KillFacts Good( void )
{
	KillFacts f = {};
	f.enabled = true; f.multiplayer = true; f.killerIsPlayer = true; f.killerHistory = 3.0f;
	return f;
}

static void TestEligible( void )
{
	KillFacts f = Good();
	Check( Eligible( f ) == SkipWhy::None, "Eligible start" );
	f = Good(); f.enabled = false; Check( Eligible( f ) == SkipWhy::Off, "Eligible off" );
	f = Good(); f.multiplayer = false; Check( Eligible( f ) == SkipWhy::SinglePlayer, "Eligible singleplayer" );
	f = Good(); f.victimIsBot = true; Check( Eligible( f ) == SkipWhy::BotVictim, "Eligible bot victim" );
	f = Good(); f.inflictorIsBomb = true; Check( Eligible( f ) == SkipWhy::Bomb, "Eligible bomb" );
	f = Good(); f.killerIsNpc = true; f.killerIsPlayer = false; Check( Eligible( f ) == SkipWhy::Npc, "Eligible npc" );
	f = Good(); f.killerIsVictim = true; Check( Eligible( f ) == SkipWhy::Suicide, "Eligible suicide" );
	f = Good(); f.killerIsPlayer = false; Check( Eligible( f ) == SkipWhy::World, "Eligible world" );
	f = Good(); f.killerHistory = 0.99f; Check( Eligible( f ) == SkipWhy::ShortHistory, "Eligible short history" );
	f = Good(); f.killerHistory = kMinWindow; Check( Eligible( f ) == SkipWhy::None, "Eligible history boundary" );
	Check( strcmp( SkipName( SkipWhy::Bomb ), "bomb" ) == 0 && strcmp( SkipName( SkipWhy::None ), "none" ) == 0, "SkipName" );
}

static void TestWindow( void )
{
	Window w = MakeWindow( 20.0f, 0.0f );
	Check( Near( w.from, 15.5f ) && Near( w.to, 20.5f ) && Near( w.killTime, 20.0f ), "MakeWindow normal" );
	w = MakeWindow( 20.0f, 18.0f );
	Check( Near( w.from, 18.0f ), "MakeWindow spawn inside" );
	w = MakeWindow( 20.0f, 19.5f );
	Check( ( 20.0f - w.from ) < kMinWindow, "MakeWindow kill at spawn + 0.5 s is short" );
}

static void TestIntervals( void )
{
	std::vector<float> none;
	Check( MergeIntervals( none, 0.25f, 0, 5 ).empty(), "MergeIntervals empty" );
	std::vector<float> one = { 2.0f };
	std::vector<Interval> r = MergeIntervals( one, 0.25f, 0, 5 );
	Check( r.size() == 1 && Near( r[0].from, 1.75f ) && Near( r[0].to, 2.25f ), "MergeIntervals one" );
	std::vector<float> ov = { 2.0f, 2.3f };
	r = MergeIntervals( ov, 0.25f, 0, 5 );
	Check( r.size() == 1 && Near( r[0].from, 1.75f ) && Near( r[0].to, 2.55f ), "MergeIntervals overlap" );
	std::vector<float> touch = { 1.0f, 1.5f };
	r = MergeIntervals( touch, 0.25f, 0, 5 );
	Check( r.size() == 1, "MergeIntervals touching" );
	std::vector<float> apart = { 1.0f, 3.0f };
	r = MergeIntervals( apart, 0.25f, 0, 5 );
	Check( r.size() == 2, "MergeIntervals apart" );
	std::vector<float> edge = { 0.1f, 4.9f };
	r = MergeIntervals( edge, 0.25f, 0, 5 );
	Check( r.size() == 2 && Near( r[0].from, 0.0f ) && Near( r[1].to, 5.0f ), "MergeIntervals clipped" );
	std::vector<float> uns = { 3.0f, 1.0f };
	r = MergeIntervals( uns, 0.25f, 0, 5 );
	Check( r.size() == 2 && r[0].from < r[1].from, "MergeIntervals unsorted" );
	Check( InIntervals( r, 1.0f ) && InIntervals( r, 1.25f ) && !InIntervals( r, 2.0f ) && InIntervals( r, 2.75f ) && !InIntervals( r, 3.3f ), "InIntervals borders" );
}

static void TestCone( void )
{
	float eye[3] = { 0, 0, 0 };
	float ahead[3] = { 100, 0, 0 }, behind[3] = { -100, 0, 0 };
	Check( InViewCone( 0, eye, ahead, 120 ), "InViewCone ahead" );
	Check( !InViewCone( 0, eye, behind, 120 ), "InViewCone behind" );
	float a59[3] = { 100 * cosf( 59 * 0.0174533f ), 100 * sinf( 59 * 0.0174533f ), 0 };
	float a61[3] = { 100 * cosf( 61 * 0.0174533f ), 100 * sinf( 61 * 0.0174533f ), 0 };
	Check( InViewCone( 0, eye, a59, 120 ), "InViewCone 59 degrees" );
	Check( !InViewCone( 0, eye, a61, 120 ), "InViewCone 61 degrees" );
	Check( InViewCone( 180, eye, behind, 120 ), "InViewCone yaw 180 looks at -x" );
	float m170[3] = { 100 * cosf( -170 * 0.0174533f ), 100 * sinf( -170 * 0.0174533f ), 0 };
	Check( InViewCone( 175, eye, m170, 120 ), "InViewCone wraps at 180" );
	Check( InViewCone( 0, eye, eye, 120 ), "InViewCone same spot" );
}

static void TestPhase( void )
{
	Check( PhaseAt( 9.0f, 10.0f, false, false, 0, 5 ) == Phase::None, "PhaseAt before kill" );
	Check( PhaseAt( 11.0f, 10.0f, true, true, 0, 5 ) == Phase::Hold, "PhaseAt hold" );
	Check( PhaseAt( 11.6f, 10.0f, false, false, 0, 5 ) == Phase::Streaming, "PhaseAt late stream" );
	Check( PhaseAt( 11.6f, 10.0f, true, false, 0, 5 ) == Phase::Playing, "PhaseAt never confirms plays at the hold" );
	Check( PhaseAt( 12.0f, 10.0f, true, true, 11.5f, 5 ) == Phase::Playing, "PhaseAt playing" );
	Check( PhaseAt( 16.5f, 10.0f, true, true, 11.5f, 5 ) == Phase::Done, "PhaseAt done" );
	Check( Near( PlayStartAt( 11.0f, 10.0f, true, true ), 0.0f ), "PlayStartAt during hold" );
	Check( Near( PlayStartAt( 12.0f, 10.0f, false, true ), 0.0f ), "PlayStartAt stream not done" );
	Check( Near( PlayStartAt( 12.0f, 10.0f, true, true ), 12.0f ), "PlayStartAt ready" );
}

static Sample MakeSample( float t, float x, float yaw )
{
	Sample s;
	memset( &s, 0, sizeof( s ) );
	s.time = t; s.origin[0] = x; s.origin[1] = -x * 0.5f; s.origin[2] = 36.125f;
	s.pitch = -12.5f; s.yaw = yaw; s.viewHeight = 28.0f; s.sequence = 7; s.gaitSequence = 3;
	s.frame = 12.5f; s.framerate = 1.0f; s.gaitFrame = 20.25f + x * 0.01f; s.weaponModel = 321; s.viewModel = 322; s.weaponAnim = 4;
	s.weaponAnimStart = t - 0.2f; s.alive = true; s.ducking = true; s.team = 2;
	return s;
}

static void TestWire( void )
{
	Header h = { 3, 1, 17, 2, 3, 5.0f, 4.5f, 4, 9 };
	unsigned char buf[64];
	int n = EncodeHeader( h, buf, sizeof( buf ));
	Header d = {};
	Check( n > 0 && DecodeHeader( buf, n, d ) && d.killer == 3 && d.victim == 1 && d.weaponId == 17 && d.killerTeam == 2 && d.flags == 3
		&& Near( d.windowLength, 5.0f ) && Near( d.killOffset, 4.5f ) && d.tracks == 4 && d.shots == 9, "header round trip" );
	Check( !DecodeHeader( buf, n - 1, d ), "header truncated rejected" );
	Check( EncodeHeader( h, buf, 4 ) == 0, "header too small buffer" );
	buf[0] = 9;
	Check( !DecodeHeader( buf, n, d ), "header wrong type rejected" );

	std::vector<Sample> in;
	for( int i = 0; i < 60; i++ ) in.push_back( MakeSample( 10.0f + i / 30.0f, 100.0f + i * 5.125f, -170.0f + i * 0.5f ));
	const float ws = 10.0f;
	std::vector<Sample> out;
	int pos = 0, chunks = 0, slot = 0;
	while( pos < (int)in.size() )
	{
		unsigned char chunk[kChunkBytes];
		int written = 0;
		int bytes = EncodeTrackChunk( 5, &in[pos], (int)in.size() - pos, ws, chunk, sizeof( chunk ), written );
		Check( bytes > 0 && bytes <= kChunkBytes && written > 0, "track chunk fits" );
		if( bytes <= 0 ) break;
		Check( DecodeTrackChunk( chunk, bytes, ws, slot, out ) && slot == 5, "track chunk decodes" );
		pos += written; chunks++;
	}
	Check( chunks >= 2, "track needs two chunks" );
	bool ok = out.size() == in.size();
	for( size_t i = 0; ok && i < in.size(); i++ )
	{
		ok = Near( out[i].time, in[i].time, 0.001f ) && Near( out[i].origin[0], in[i].origin[0], 0.125f ) && Near( out[i].origin[1], in[i].origin[1], 0.125f )
			&& Near( out[i].origin[2], in[i].origin[2], 0.125f ) && Near( out[i].yaw, in[i].yaw, 0.01f ) && Near( out[i].pitch, in[i].pitch, 0.01f )
			&& out[i].sequence == 7 && out[i].weaponModel == 321 && out[i].viewModel == 322 && out[i].weaponAnim == 4 && out[i].alive && out[i].ducking
			&& out[i].team == 2 && Near( out[i].frame, 12.5f, 0.01f ) && Near( out[i].gaitFrame, in[i].gaitFrame, 0.02f ) && Near( out[i].weaponAnimStart, in[i].weaponAnimStart, 0.001f );
	}
	Check( ok, "track samples keep order and precision" );
	{
		// P15ca.18.2: a studio frame runs 0..255 (a death sequence ends high), a gait frame 0..numframes: both survive the wire
		Sample hi = MakeSample( 10.5f, 0.0f, 0.0f );
		hi.frame = 250.5f; hi.gaitFrame = 0.0f;
		Sample lo = hi; lo.frame = 3.0f; lo.gaitFrame = 71.5f;
		Sample two[2] = { hi, lo };
		unsigned char chunk[kChunkBytes];
		int written = 0, sl = 0;
		int bytes = EncodeTrackChunk( 5, two, 2, ws, chunk, sizeof( chunk ), written );
		std::vector<Sample> back;
		Check( bytes > 0 && DecodeTrackChunk( chunk, bytes, ws, sl, back ) && back.size() == 2 && Near( back[0].frame, 250.5f, 0.02f ) && Near( back[0].gaitFrame, 0.0f, 0.02f )
			&& Near( back[1].frame, 3.0f, 0.02f ) && Near( back[1].gaitFrame, 71.5f, 0.02f ), "frame above 128 and gait frame round trip" );
	}
	{
		unsigned char chunk[kChunkBytes];
		int written = 0;
		int bytes = EncodeTrackChunk( 5, &in[0], 2, ws, chunk, sizeof( chunk ), written );
		std::vector<Sample> tmp;
		Check( !DecodeTrackChunk( chunk, bytes - 1, ws, slot, tmp ), "track truncated rejected" );
		Check( EncodeTrackChunk( 5, &in[0], 2, ws, chunk, 10, written ) == 0 && written == 0, "track too small buffer" );
	}

	std::vector<Shot> sin;
	for( int i = 0; i < 10; i++ ) { Shot s = { 10.0f + i * 0.4f, (unsigned char)( 20 + i ) }; sin.push_back( s ); }
	unsigned char sb[kChunkBytes];
	int written = 0;
	int bytes = EncodeShots( 8, &sin[0], 10, ws, sb, sizeof( sb ), written );
	std::vector<Shot> sout;
	Check( written == 10 && DecodeShots( sb, bytes, ws, slot, sout ) && slot == 8 && sout.size() == 10 && Near( sout[9].time, 13.6f, 0.001f ) && sout[9].weaponId == 29, "shots round trip" );
	Check( !DecodeShots( sb, bytes - 1, ws, slot, sout ), "shots truncated rejected" );
	Check( EncodeShots( 8, &sin[0], 10, ws, sb, 5, written ) == 0, "shots too small buffer" );
}

static void TestSampleAt( void )
{
	std::vector<Sample> tr;
	tr.push_back( MakeSample( 1.0f, 0.0f, 170.0f ));
	tr.push_back( MakeSample( 2.0f, 100.0f, -170.0f ));
	tr[1].sequence = 9;
	Sample o;
	Check( !SampleAt( tr, 0.5f, o ) && !SampleAt( tr, 2.5f, o ), "SampleAt outside" );
	Check( SampleAt( tr, 1.0f, o ) && Near( o.origin[0], 0.0f ), "SampleAt at first" );
	Check( SampleAt( tr, 1.5f, o ) && Near( o.origin[0], 50.0f ) && o.sequence == 7, "SampleAt between, discrete from the earlier" );
	Check( Near( fabsf( o.yaw ), 180.0f, 0.01f ), "SampleAt yaw across 180" );
	Check( SampleAt( tr, 2.0f, o ) && Near( o.origin[0], 100.0f ), "SampleAt at last" );
	std::vector<Sample> empty;
	Check( !SampleAt( empty, 1.0f, o ), "SampleAt empty" );

	// P15ca.18.2: the gait frame
	std::vector<Sample> g;
	g.push_back( MakeSample( 1.0f, 0.0f, 0.0f ));
	g.push_back( MakeSample( 2.0f, 100.0f, 0.0f ));
	g[0].gaitFrame = 10.0f; g[1].gaitFrame = 20.0f;
	Check( SampleAt( g, 1.5f, o ) && Near( o.gaitFrame, 15.0f ), "gait frame interpolates" );
	g[0].gaitFrame = 38.0f; g[1].gaitFrame = 2.0f;		// a 40 frame cycle wrapped
	Check( SampleAt( g, 1.25f, o, 40.0f ) && Near( o.gaitFrame, 39.0f ), "gait frame wraps forward before the wrap point" );
	Check( SampleAt( g, 1.75f, o, 40.0f ) && Near( o.gaitFrame, 1.0f ), "gait frame wraps forward after the wrap point" );
	Check( SampleAt( g, 1.5f, o, 40.0f ) && ( Near( o.gaitFrame, 0.0f ) || Near( o.gaitFrame, 40.0f )), "gait frame at the wrap point" );
	Check( SampleAt( g, 1.5f, o ) && Near( o.gaitFrame, 20.0f ), "gait frame, wrap with unknown length falls back to linear" );
	g[0].gaitFrame = 12.0f; g[1].gaitFrame = 10.0f;
	Check( SampleAt( g, 1.5f, o, 40.0f ) && Near( o.gaitFrame, 11.0f ), "a small step back is no wrap" );
	g[1].gaitSequence = 4; g[1].gaitFrame = 30.0f;
	Check( SampleAt( g, 1.5f, o, 40.0f ) && Near( o.gaitFrame, 12.0f ) && o.gaitSequence == 3, "gait frame not interpolated across two gait sequences" );
	Check( Near( LerpGaitFrame( 39.5f, 0.5f, 0.5f, 40.0f ), 0.0f ) || Near( LerpGaitFrame( 39.5f, 0.5f, 0.5f, 40.0f ), 40.0f ), "LerpGaitFrame wrap" );
}

static FinalFacts GoodFinal( void )
{
	FinalFacts f = {};
	f.enabled = true; f.multiplayer = true; f.anyHuman = true; f.killerIsPlayer = true; f.victimWasLastOrVip = true; f.lastKillAge = 0.1f; f.killerHistory = 3.0f;
	f.roundEndWhy = (int)tf_round_rules::Why::SfEliminated;
	return f;
}

static void TestNoPresent( void )
{
	LiveEntityFacts f = {};
	Check( LiveEntityReachesWatcher( f ), "NoPresent plain static entity reaches" );
	f = {}; f.isHost = true; f.isPlayerOrNpc = true; f.hasOwner = true;
	Check( LiveEntityReachesWatcher( f ), "NoPresent host reaches" );
	f = {}; f.isPlayerOrNpc = true;
	Check( !LiveEntityReachesWatcher( f ), "NoPresent player or npc dropped" );
	f = {}; f.isPlayerOrNpc = true; f.isBrushModel = true;
	Check( !LiveEntityReachesWatcher( f ), "NoPresent npc beats brush" );
	f = {}; f.isBrushModel = true;
	Check( LiveEntityReachesWatcher( f ), "NoPresent brush (door) reaches" );
	f = {}; f.isBrushModel = true; f.hasOwner = true;
	Check( !LiveEntityReachesWatcher( f ), "NoPresent owned brush dropped" );
	f = {}; f.movesFreely = true;
	Check( !LiveEntityReachesWatcher( f ), "NoPresent grenade or projectile dropped" );
	f = {}; f.hasOwner = true;
	Check( !LiveEntityReachesWatcher( f ), "NoPresent owned effect dropped" );
	Check( TempEntityNeedsSplit( true, kSvcTempEntity, true ), "NoPresent broadcast TE split with a watcher" );
	Check( !TempEntityNeedsSplit( true, kSvcTempEntity, false ), "NoPresent broadcast TE untouched with no watcher" );
	Check( !TempEntityNeedsSplit( false, kSvcTempEntity, true ), "NoPresent PVS TE not split" );
	Check( !TempEntityNeedsSplit( true, 9, true ), "NoPresent other broadcast message not split" );
	Check( ClientDrawsTempEntity( false, 0 ), "NoPresent live tent drawn outside a replay" );
	Check( !ClientDrawsTempEntity( true, 0 ), "NoPresent live tent hidden in a replay" );
	Check( !ClientDrawsTempEntity( true, 0x1234 ), "NoPresent wrong mark hidden" );
	Check( ClientDrawsTempEntity( true, kReplayMark ), "NoPresent replay tent drawn" );
	Check( ClientRunsLiveEvent( false ) && !ClientRunsLiveEvent( true ), "NoPresent live events dropped in a replay" );
}

static BrushSample BS( float t, float x, float yaw, unsigned char flags = kBrushExists | kBrushVisible | kBrushSolid )
{
	BrushSample s = {};
	s.time = t; s.origin[0] = x; s.angles[1] = yaw; s.flags = flags; s.renderMode = 0; s.renderAmt = 255;
	return s;
}

// P15ca.18.4: brush entities, static sounds, world-state messages, the grace, events, voice
static void TestLeaks( void )
{
	// which entities are tracked
	Check( BrushClassOf( "func_door" ) == BrushClass::Door && BrushClassOf( "func_door_rotating" ) == BrushClass::Door && BrushClassOf( "momentary_door" ) == BrushClass::Door, "Leaks class door" );
	Check( BrushClassOf( "func_plat" ) == BrushClass::Lift && BrushClassOf( "func_platrot" ) == BrushClass::Lift, "Leaks class lift" );
	Check( BrushClassOf( "func_train" ) == BrushClass::Train && BrushClassOf( "func_tracktrain" ) == BrushClass::Train, "Leaks class train" );
	Check( BrushClassOf( "func_rotating" ) == BrushClass::Rotating && BrushClassOf( "func_pushable" ) == BrushClass::Pushable && BrushClassOf( "func_breakable" ) == BrushClass::Breakable, "Leaks class rotating, pushable, breakable" );
	Check( BrushClassOf( "func_button" ) == BrushClass::Button && BrushClassOf( "func_wall" ) == BrushClass::None && BrushClassOf( "trigger_multiple" ) == BrushClass::None && BrushClassOf( nullptr ) == BrushClass::None, "Leaks class button, untracked, null" );

	// what counts as a change
	BrushSample a = BS( 1.0f, 100.0f, 10.0f ), b = a;
	Check( !BrushStateDiffers( a, b ), "Leaks same state" );
	b.origin[2] += 0.04f; Check( !BrushStateDiffers( a, b ), "Leaks tiny move is no change" );
	b.origin[2] += 0.2f; Check( BrushStateDiffers( a, b ), "Leaks move is a change" );
	b = a; b.angles[1] = 10.2f; Check( BrushStateDiffers( a, b ), "Leaks turn is a change" );
	BrushSample w1 = BS( 1.0f, 0, 359.99f ), w2 = BS( 1.0f, 0, 0.0f );
	Check( !BrushStateDiffers( w1, w2 ), "Leaks angle wrap is no change" );
	b = a; b.flags &= ~kBrushVisible; Check( BrushStateDiffers( a, b ), "Leaks flag change" );
	b = a; b.renderAmt = 100; Check( BrushStateDiffers( a, b ), "Leaks render change" );
	b = a; b.renderMode = 2; Check( BrushStateDiffers( a, b ), "Leaks render mode change" );
	b = a; b.time = 1.01f; b.origin[0] += 5.0f;
	Check( !BrushRecordDue( a, b, kBrushMinGap ), "Leaks move inside the gap waits" );
	b.time = 1.0f + kBrushMinGap + 0.001f; Check( BrushRecordDue( a, b, kBrushMinGap ), "Leaks move after the gap is recorded" );
	b = a; b.time = 1.005f; b.flags &= ~kBrushVisible; Check( BrushRecordDue( a, b, kBrushMinGap ), "Leaks a flag change is recorded at once" );
	b = a; b.time = 5.0f; Check( !BrushRecordDue( a, b, kBrushMinGap ), "Leaks nothing changed is not recorded" );

	// history, selection, window
	std::vector<BrushSample> h = { BS( 1, 0, 0 ), BS( 3, 10, 0 ), BS( 5, 20, 0 ), BS( 7, 30, 0 ) };
	BrushPrune( h, 4.0f );
	Check( h.size() == 3 && Near( h[0].time, 3.0f ), "Leaks prune keeps the last sample older than the cutoff" );
	BrushPrune( h, 0.0f ); Check( h.size() == 3, "Leaks prune with nothing old" );
	std::vector<BrushSample> one = { BS( 1, 0, 0 ) };
	BrushPrune( one, 50.0f ); Check( one.size() == 1, "Leaks prune never empties a record" );
	Check( BrushNeedsSending( h, 6.0f ) && !BrushNeedsSending( h, 7.5f ), "Leaks selected only when it changed since the window start" );
	Check( !BrushNeedsSending( std::vector<BrushSample>(), 0.0f ), "Leaks empty record not selected" );
	std::vector<BrushSample> out;
	std::vector<BrushSample> door = { BS( 0, 0, 0 ), BS( 12.0f, 40, 0 ), BS( 12.5f, 80, 0 ), BS( 14.0f, 120, 0 ) };	// window 10..15.. : closed, opens at 12 to 12.5
	BrushWindow( door, true, 11.0f, 13.0f, out );
	Check( out.size() == 3 && Near( out[0].time, 11.0f ) && Near( out[0].origin[0], 0.0f ) && Near( out[1].time, 12.0f ) && Near( out[2].origin[0], 80.0f ), "Leaks window: the state at the start, then the changes inside" );
	BrushWindow( door, true, 14.5f, 16.0f, out );
	Check( out.size() == 1 && Near( out[0].origin[0], 120.0f ), "Leaks window after the last change holds it" );
	std::vector<BrushSample> born = { BS( 12.0f, 5, 0 ) };
	BrushWindow( born, false, 10.0f, 15.0f, out );
	Check( out.size() == 2 && out[0].flags == 0 && Near( out[1].time, 12.0f ), "Leaks window: created later is absent before" );
	BrushWindow( born, true, 10.0f, 15.0f, out );
	Check( out.size() == 2 && ( out[0].flags & kBrushExists ), "Leaks window: existed before takes its first state back" );
	std::vector<BrushSample> gone = { BS( 0, 0, 0 ), BS( 13.0f, 0, 0, 0 ) };	// a window broken at 13
	BrushWindow( gone, true, 10.0f, 15.0f, out );
	Check( out.size() == 2 && ( out[0].flags & kBrushVisible ) && out[1].flags == 0, "Leaks window: a breakable is whole at the start, gone later" );
	BrushWindow( std::vector<BrushSample>(), true, 0, 1, out ); Check( out.empty(), "Leaks window of nothing" );

	// pose at a time
	BrushSample at;
	std::vector<BrushSample> mv = { BS( 0, 0, 350.0f ), BS( 2.0f, 100, 10.0f ) };
	Check( BrushAt( mv, 1.0f, at ) && Near( at.origin[0], 50.0f, 0.01f ) && Near( Wrap180( at.angles[1] ), 0.0f, 0.01f ), "Leaks pose interpolates the origin and turns the short way" );
	Check( BrushAt( mv, -1.0f, at ) && Near( at.origin[0], 0.0f ), "Leaks pose before the first sample" );
	Check( BrushAt( mv, 9.0f, at ) && Near( at.origin[0], 100.0f ), "Leaks pose after the last sample holds" );
	std::vector<BrushSample> brk = { BS( 0, 7, 0 ), BS( 2.0f, 7, 0, kBrushExists ) };
	Check( BrushAt( brk, 1.0f, at ) && ( at.flags & kBrushVisible ), "Leaks pose keeps the earlier flags until the change" );
	Check( BrushAt( brk, 2.0f, at ) && !( at.flags & kBrushVisible ), "Leaks pose at the change takes the new flags" );
	Check( !BrushAt( std::vector<BrushSample>(), 0.0f, at ), "Leaks pose of nothing" );

	// wire
	std::vector<BrushSample> src = { BS( 0.0f, 123.5f, 90.0f ), BS( 0.5f, -400.25f, 270.0f ), BS( 1.5f, 8000.0f, 1.0f, kBrushExists ) };
	src[1].origin[2] = -3000.125f; src[2].renderMode = 4; src[2].renderAmt = 120;
	unsigned char buf[1000];
	int written = 0;
	int n = EncodeBrushChunk( 513, 77, 40, BrushClass::Breakable, &src[0], 3, 0.0f, buf, sizeof( buf ), written );
	int key = 0, index = 0, model = 0;
	BrushClass cls = BrushClass::None;
	std::vector<BrushSample> dec;
	Check( n > 0 && written == 3 && DecodeBrushChunk( buf, n, 0.0f, key, index, model, cls, dec ), "Leaks wire chunk round trip decodes" );
	Check( key == 513 && index == 77 && model == 40 && cls == BrushClass::Breakable && dec.size() == 3, "Leaks wire header fields" );
	Check( Near( dec[0].origin[0], 123.5f ) && Near( dec[1].origin[0], -400.25f ) && Near( dec[1].origin[2], -3000.125f ) && Near( dec[2].origin[0], 8000.0f ), "Leaks wire origins" );
	Check( Near( Wrap180( dec[0].angles[1] ), 90.0f, 0.01f ) && Near( Wrap180( dec[1].angles[1] ), -90.0f, 0.01f ) && Near( dec[1].time, 0.5f ), "Leaks wire angles and times" );
	Check( dec[2].flags == kBrushExists && dec[2].renderMode == 4 && dec[2].renderAmt == 120 && dec[0].flags == ( kBrushExists | kBrushVisible | kBrushSolid ), "Leaks wire flags and render fields" );
	Check( EncodeBrushChunk( 1, 1, 1, BrushClass::Door, &src[0], 3, 0.0f, buf, 25, written ) == 0 && written == 0, "Leaks wire chunk too small" );
	n = EncodeBrushChunk( 1, 1, 1, BrushClass::Door, &src[0], 3, 0.0f, buf, 45, written );
	Check( n > 0 && written == 1, "Leaks wire chunk fits what it can" );
	dec.clear(); Check( !DecodeBrushChunk( buf, 5, 0.0f, key, index, model, cls, dec ) && !DecodeBrushChunk( buf, n - 1, 0.0f, key, index, model, cls, dec ), "Leaks wire chunk short is refused" );
	unsigned char wrong[40] = { (unsigned char)MsgType::Track };
	Check( !DecodeBrushChunk( wrong, sizeof( wrong ), 0.0f, key, index, model, cls, dec ), "Leaks wire chunk of another type is refused" );
	BrushSound snd; snd.time = 2.5f; snd.channel = 6; snd.volume = 255; snd.attenuation = 80; snd.name = "doors/doormove1.wav";
	n = EncodeBrushSound( 9, snd, 0.5f, buf, sizeof( buf ));
	BrushSound got;
	Check( n > 0 && DecodeBrushSound( buf, n, 0.5f, key, got ) && key == 9 && got.name == snd.name && Near( got.time, 2.5f ) && got.channel == 6 && got.attenuation == 80, "Leaks wire sound round trip" );
	Check( EncodeBrushSound( 9, snd, 0.0f, buf, 8 ) == 0 && !DecodeBrushSound( buf, 4, 0.0f, key, got ), "Leaks wire sound too small / short" );
	Check( BrushSuppressLive( true, true ) && !BrushSuppressLive( false, true ) && !BrushSuppressLive( true, false ), "Leaks the live brush entity is hidden only when the replay poses it" );
	Check( BrushSoundReplayable( "doors/doormove1.wav" ) && !BrushSoundReplayable( "!HG_ALERT" ) && !BrushSoundReplayable( "*stream" ) && !BrushSoundReplayable( "" ) && !BrushSoundReplayable( nullptr ), "Leaks which brush sounds are replayed" );
	Check( BrushSoundChannel( kChanStatic ) == 4 && BrushSoundChannel( 2 ) == 2, "Leaks static brush sound is replayed on the body channel" );

	// static sounds
	Check( StaticSoundNeedsSilencing( kChanStatic, 0 ), "Leaks a static start is silenced" );
	Check( !StaticSoundNeedsSilencing( kChanStatic, kSndStop ) && !StaticSoundNeedsSilencing( kChanStatic, kSndChangeVol ) && !StaticSoundNeedsSilencing( kChanStatic, kSndChangePitch ), "Leaks a stop or a change of a static sound is not" );
	Check( !StaticSoundNeedsSilencing( 2, 0 ) && !StaticSoundNeedsSilencing( 0, 0 ), "Leaks other channels are parked, not silenced" );
	n = EncodeSilence( 300, kChanStatic, "ambience/wind1.wav", buf, sizeof( buf ));
	int ent = 0, chan = 0; std::string sample;
	Check( n > 0 && DecodeSilence( buf, n, ent, chan, sample ) && ent == 300 && chan == kChanStatic && sample == "ambience/wind1.wav", "Leaks silence message round trip" );
	Check( EncodeSilence( 1, 6, "", buf, sizeof( buf )) == 0 && EncodeSilence( 1, 6, nullptr, buf, sizeof( buf )) == 0 && EncodeSilence( 1, 6, "abc", buf, 4 ) == 0, "Leaks silence message empty or too small" );
	n = EncodeSilence( 1, 6, "0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789", buf, sizeof( buf ));
	Check( n == 5 + 80 && DecodeSilence( buf, n, ent, chan, sample ) && sample.size() == 80, "Leaks silence name is cut to 80" );
	Check( !DecodeSilence( buf, 3, ent, chan, sample ) && !DecodeSilence( buf, n - 1, ent, chan, sample ), "Leaks silence message short is refused" );

	// world messages
	Check( LiveMessageAction( LiveMsg::TempEntity ) == LiveMsgAction::Drop && LiveMessageAction( LiveMsg::Shake ) == LiveMsgAction::Drop && LiveMessageAction( LiveMsg::Fade ) == LiveMsgAction::Drop, "Leaks temp entity, shake and fade are dropped" );
	Check( LiveMessageAction( LiveMsg::Flash ) == LiveMsgAction::Drop && LiveMessageAction( LiveMsg::Particle ) == LiveMsgAction::Drop && LiveMessageAction( LiveMsg::BombSound ) == LiveMsgAction::Drop && LiveMessageAction( LiveMsg::MusicFade ) == LiveMsgAction::Drop, "Leaks flash, particle, bomb sound, music fade are dropped" );
	Check( LiveMessageAction( LiveMsg::Decal ) == LiveMsgAction::Defer && LiveMessageAction( LiveMsg::PostFx ) == LiveMsgAction::Defer, "Leaks decals and post effects are kept until the replay is over" );
	Check( LiveMessageAction( LiveMsg::Other ) == LiveMsgAction::Pass, "Leaks HUD text, scores and the kill feed pass" );
	Check( MessageNeedsSplit( true, LiveMsgAction::Drop, true ) && MessageNeedsSplit( true, LiveMsgAction::Defer, true ), "Leaks a broadcast effect is split" );
	Check( !MessageNeedsSplit( true, LiveMsgAction::Pass, true ) && !MessageNeedsSplit( true, LiveMsgAction::Drop, false ) && !MessageNeedsSplit( false, LiveMsgAction::Drop, true ), "Leaks split not needed: HUD text, nobody watching, not a broadcast" );
	Check( MessageHeldForWatcher( true, true, LiveMsgAction::Drop ) && MessageHeldForWatcher( true, true, LiveMsgAction::Defer ), "Leaks an effect sent to the watcher is held" );
	Check( !MessageHeldForWatcher( true, true, LiveMsgAction::Pass ) && !MessageHeldForWatcher( true, false, LiveMsgAction::Drop ) && !MessageHeldForWatcher( false, true, LiveMsgAction::Drop ), "Leaks held not needed: HUD text, another client, not to one client" );

	// the gate until the client's replay ended
	Check( GateOn( true, false, false, 0.0f, 5.0f ), "Leaks gate on while playing" );
	Check( !GateOn( false, false, false, 0.0f, 5.0f ), "Leaks gate off before playing" );
	Check( !GateOn( true, true, false, 0.0f, 5.0f ), "Leaks gate off after a skip with no grace" );
	Check( GateOn( true, true, true, 6.0f, 5.0f ), "Leaks gate stays on in the grace after a skip" );
	Check( !GateOn( true, true, true, 6.0f, 6.0f ) && !GateOn( false, false, true, 6.0f, 7.0f ), "Leaks gate off when the grace ran out" );
	Check( GateOn( false, false, true, 6.0f, 5.0f ), "Leaks gate on in the grace after the stop" );
	Check( kGraceMax > 0.5f && kGraceMax < 3.0f, "Leaks grace is short" );

	// events, voice
	Check( EventParkable( false, true ) && !EventParkable( true, true ) && !EventParkable( false, false ), "Leaks a fire event is parked only with an invoker and not global" );
	Check( !VoiceListens( true, 3, 5 ) && VoiceListens( true, 3, 3 ) && VoiceListens( false, 3, 5 ), "Leaks a watcher hears nobody but himself, others hear everyone" );
}

// P15cc.2: the live entities are held back from the play start, not from the death
static void TestHidesLive( void )
{
	Check( !HidesLiveEntities( false, false, false, false, false, 0.0f, 5.0f ), "HidesLive no view and no grace: nothing held back" );
	Check( HidesLiveEntities( false, false, false, false, true, 6.0f, 5.0f ), "HidesLive no view, in the grace after the stop: held back" );
	Check( !HidesLiveEntities( false, false, false, false, true, 6.0f, 6.0f ) && !HidesLiveEntities( false, false, false, false, true, 6.0f, 7.0f ), "HidesLive the grace ran out: not held back" );
	Check( !HidesLiveEntities( true, false, false, false, false, 0.0f, 5.0f ), "HidesLive personal, death hold or stream (not playing): the live game is shown" );
	Check( HidesLiveEntities( true, false, true, false, false, 0.0f, 5.0f ), "HidesLive personal and playing: held back" );
	Check( !HidesLiveEntities( true, false, true, true, false, 0.0f, 5.0f ), "HidesLive personal, skipped, no grace: not held back" );
	Check( HidesLiveEntities( true, false, true, true, true, 6.0f, 5.0f ), "HidesLive personal, skipped, in the grace: held back" );
	Check( !HidesLiveEntities( true, false, true, true, true, 6.0f, 6.0f ), "HidesLive personal, skipped, grace ran out: not held back" );
	Check( !HidesLiveEntities( true, true, false, false, false, 0.0f, 5.0f ), "HidesLive final, pre-roll (not playing): the live game is shown" );
	Check( HidesLiveEntities( true, true, true, false, false, 0.0f, 5.0f ), "HidesLive final and playing: held back" );
	Check( HidesLiveEntities( true, true, true, true, false, 0.0f, 5.0f ), "HidesLive final, playing, skipped: still held back until the common end (F7)" );
	Check( HidesLiveEntities( false, true, true, true, true, 6.0f, 5.0f ) && !HidesLiveEntities( false, true, true, true, true, 6.0f, 6.0f ), "HidesLive final, no view, grace: held back until it runs out" );
}

// P15cg.3 (D3.6): the killer's recorded view model amount (0 opaque, 13 - 26 faded, 255 not drawn) survives the wire and maps to the view model amount
static void TestKillerViewAmt( void )
{
	const unsigned char amts[4] = { 0, 13, 26, 255 };
	const int want[4] = { 255, 13, 26, 0 };
	std::vector<Sample> in, out;
	for( int i = 0; i < 4; i++ )
	{
		Sample s = MakeSample( 5.0f + i * 0.1f, 10.0f, 30.0f );
		s.renderAmt = amts[i];
		in.push_back( s );
	}
	unsigned char buf[kChunkBytes];
	int written = 0, slot = 0;
	const int n = EncodeTrackChunk( 3, in.data(), 4, 5.0f, buf, sizeof( buf ), written );
	Check( n == 4 + 4 * 46 && written == 4 && DecodeTrackChunk( buf, n, 5.0f, slot, out ) && out.size() == 4, "killer view amt: 46 bytes a sample, decodes" );
	bool ok = out.size() == 4;
	for( size_t i = 0; ok && i < 4; i++ )
		ok = out[i].renderAmt == amts[i] && tf_viewmodel_opacity::FromKillcamSample( out[i].renderAmt ) == want[i];
	Check( ok, "killer view amt: 0 255 13 26 survive the wire and map to opaque, 0, 13, 26" );
}

static void TestBodyPose( void )
{
	// wire
	std::vector<Sample> in, out;
	const float yaws[4] = { -179.5f, 0.0f, 90.25f, 179.5f };
	for( int i = 0; i < 4; i++ )
	{
		Sample s = MakeSample( 5.0f + i * 0.1f, 10.0f, 30.0f );
		s.bodyYaw = yaws[i]; s.blending[0] = i == 0 ? 0 : 255; s.blending[1] = 17; s.controller[0] = 0; s.controller[1] = 64; s.controller[2] = 128; s.controller[3] = 255;
		in.push_back( s );
	}
	unsigned char buf[kChunkBytes];
	int written = 0, slot = 0;
	int n = EncodeTrackChunk( 3, in.data(), 4, 5.0f, buf, sizeof( buf ), written );
	Check( n == 4 + 4 * 46 && written == 4, "bodypose wire size 46 per sample" );
	Check( DecodeTrackChunk( buf, n, 5.0f, slot, out ) && out.size() == 4, "bodypose wire decodes" );
	bool ok = out.size() == 4;
	for( size_t i = 0; ok && i < 4; i++ )
		ok = Near( Wrap180( out[i].bodyYaw - yaws[i] ), 0.0f, 0.01f ) && out[i].blending[0] == in[i].blending[0] && out[i].blending[1] == 17
			&& out[i].controller[0] == 0 && out[i].controller[1] == 64 && out[i].controller[2] == 128 && out[i].controller[3] == 255
			&& Near( out[i].yaw, 30.0f, 0.01f ) && Near( out[i].pitch, -12.5f, 0.01f ) && Near( out[i].animTime, out[i].time );
	Check( ok, "bodypose wire round trip, view yaw independent" );
	std::vector<Sample> sink;
	Check( !DecodeTrackChunk( buf, n - 1, 5.0f, slot, sink ), "bodypose truncated chunk rejected" );
	Check( EncodeTrackChunk( 1, in.data(), 4, 5.0f, buf, 50, written ) == 50 && written == 1, "bodypose 50 bytes fit one sample" );
	Check( EncodeTrackChunk( 1, in.data(), 4, 5.0f, buf, 47, written ) == 0 && written == 0, "bodypose 47 bytes fit none" );
	// LerpBodyYaw
	Check( Near( LerpBodyYaw( 10.0f, 50.0f, 0.25f ), 20.0f ), "lerpbody linear" );
	Check( Near( fabsf( LerpBodyYaw( 170.0f, -170.0f, 0.5f )), 180.0f ), "lerpbody across the wrap" );
	Check( Near( LerpBodyYaw( 0.0f, 90.0f, 0.5f ), 45.0f ), "lerpbody step of exactly 90 interpolates" );
	Check( Near( LerpBodyYaw( 0.0f, 90.5f, 0.1f ), 0.0f ) && Near( LerpBodyYaw( 0.0f, 90.5f, 0.5f ), 0.0f ) && Near( LerpBodyYaw( 0.0f, 90.5f, 0.99f ), 0.0f ), "lerpbody step of 90.5 snaps" );
	Check( Near( LerpBodyYaw( 20.0f, 200.0f, 0.5f ), 20.0f ), "lerpbody flip of 180 snaps" );
	// SampleAt
	std::vector<Sample> tr;
	Sample a = MakeSample( 1.0f, 0.0f, 0.0f ), b = MakeSample( 2.0f, 0.0f, 80.0f );
	a.bodyYaw = 10.0f; b.bodyYaw = 50.0f; a.blending[0] = 100; b.blending[0] = 200; a.controller[0] = 0; b.controller[0] = 255;
	tr.push_back( a ); tr.push_back( b );
	Sample r;
	Check( SampleAt( tr, 1.5f, r ) && Near( r.bodyYaw, 30.0f ) && r.blending[0] == 150 && ( r.controller[0] == 127 || r.controller[0] == 128 ), "sampleat body pose interpolated" );
	Check( r.controller[0] == 128, "sampleat controller rounds 127.5 up" );
	Check( Near( r.animTime, 1.0f ) && Near( r.time, 1.5f ), "sampleat animTime is the earlier sample's time" );
	Check( SampleAt( tr, 1.0f, r ) && Near( r.animTime, 1.0f ), "sampleat animTime at an exact sample time" );
	Check( SampleAt( tr, 2.0f, r ) && Near( r.animTime, 2.0f ), "sampleat animTime at the last sample" );
	b.bodyYaw = 200.0f; b.blending[0] = 10; b.controller[0] = 9; tr[1] = b;
	Check( SampleAt( tr, 1.5f, r ) && Near( r.bodyYaw, 10.0f ) && r.blending[0] == 100 && r.controller[0] == 0, "sampleat flip keeps the earlier body pose" );
	Check( Near( r.yaw, 40.0f ), "sampleat view yaw interpolates through a body flip" );
	// PuppetBodyPose
	Sample st = MakeSample( 1.0f, 0.0f, 0.0f );
	st.bodyYaw = 90.0f; st.blending[1] = 30; st.controller[2] = 77;
	BodyPose bp = PuppetBodyPose( st, false );
	Check( Near( bp.yaw, 90.0f ) && bp.blending[1] == 30 && bp.controller[2] == 77, "puppetpose recorded body pose" );
	bp = PuppetBodyPose( st, true );
	Check( Near( bp.yaw, 0.0f ) && bp.blending[0] == 127 && bp.blending[1] == 127 && bp.controller[0] == 127 && bp.controller[3] == 127, "puppetpose compat is the view yaw" );
}

static void TestFinal( void )
{
	using W = tf_round_rules::Why;
	FinalFacts f = GoodFinal();
	Check( FinalEligible( f ) == FinalKind::Round, "Final SfEliminated" );
	f.roundEndWhy = (int)W::RebelsEliminated; Check( FinalEligible( f ) == FinalKind::Round, "Final RebelsEliminated" );
	f.roundEndWhy = (int)W::AllDead; Check( FinalEligible( f ) == FinalKind::Round, "Final AllDead" );
	f.roundEndWhy = (int)W::VipAssassinated; Check( FinalEligible( f ) == FinalKind::Round, "Final VipAssassinated" );
	const W none[] = { W::TargetBombed, W::BombDefused, W::TargetSaved, W::TimeUp, W::VipEscaped, W::VipNotEscaped };
	bool ok = true;
	for( W w : none ) { f = GoodFinal(); f.roundEndWhy = (int)w; ok = ok && FinalEligible( f ) == FinalKind::None; }
	Check( ok, "Final none for bomb, defuse, saved, time, vip escaped, not escaped" );
	f = GoodFinal(); f.killerIsVictim = true; Check( FinalEligible( f ) == FinalKind::None, "Final suicide" );
	f = GoodFinal(); f.killerIsPlayer = false; Check( FinalEligible( f ) == FinalKind::None, "Final world" );
	f = GoodFinal(); f.killerIsNpc = true; Check( FinalEligible( f ) == FinalKind::None, "Final npc" );
	f = GoodFinal(); f.inflictorIsBomb = true; Check( FinalEligible( f ) == FinalKind::None, "Final bomb blast" );
	f = GoodFinal(); f.lastKillAge = 1.5f; Check( FinalEligible( f ) == FinalKind::None, "Final stale last kill" );
	f = GoodFinal(); f.lastKillAge = -0.1f; Check( FinalEligible( f ) == FinalKind::None, "Final negative age" );
	f = GoodFinal(); f.victimWasLastOrVip = false; Check( FinalEligible( f ) == FinalKind::None, "Final victim not last" );
	f = GoodFinal(); f.enabled = false; Check( FinalEligible( f ) == FinalKind::None, "Final off" );
	f = GoodFinal(); f.multiplayer = false; Check( FinalEligible( f ) == FinalKind::None, "Final singleplayer" );
	f = GoodFinal(); f.anyHuman = false; Check( FinalEligible( f ) == FinalKind::None, "Final no human" );
	f = GoodFinal(); f.killerHistory = 0.5f; Check( FinalEligible( f ) == FinalKind::None, "Final short history" );
	f = GoodFinal(); f.roundEndWhy = 0; f.matchWinningKill = true; Check( FinalEligible( f ) == FinalKind::Match, "Final match-winning kill" );
	f = GoodFinal(); f.roundEndWhy = 0; f.matchWinningKill = false; Check( FinalEligible( f ) == FinalKind::None, "Final match ended by time" );
	f = GoodFinal(); f.roundEndWhy = 0; f.matchWinningKill = true; f.victimWasLastOrVip = false; Check( FinalEligible( f ) == FinalKind::Match, "Final match kill needs no last victim" );
	Check( Near( FinalEnd( 10.0f, 5.0f ), 16.0f ) && Near( FinalHoldUntil( 16.0f ), 17.0f ), "FinalEnd, FinalHoldUntil" );
	Check( Near( RestartAt( 15.0f, 17.0f ), 17.0f ) && Near( RestartAt( 18.0f, 17.0f ), 18.0f ) && Near( RestartAt( 15.0f, 0.0f ), 15.0f ), "RestartAt" );
}

static void TestMarker( void )
{
	// P15ca.18
	Check( Near( MarkerHeadHeight( true, false ), kMarkerHeadStanding ) && Near( MarkerHeadHeight( true, true ), kMarkerHeadDucking ) && Near( MarkerHeadHeight( false, false ), kMarkerHeadDead ) && Near( MarkerHeadHeight( false, true ), kMarkerHeadDead ), "MarkerHeadHeight" );
	Check( Puppeted( 3, 5, 10 ), "Puppeted victim slot (the local player's slot too)" );
	Check( !Puppeted( 5, 5, 10 ), "Puppeted killer is the camera, no puppet" );
	Check( !Puppeted( 3, 5, 0 ), "Puppeted no samples" );
	Check( !Puppeted( 0, 5, 10 ), "Puppeted slot 0" );

	const MarkerLayout l = MarkerLayoutFor( 1600, 900, 60, 28 );
	Check( l.top > 900 / 12 + 20 + 16 && l.bottom < 900 - 900 / 8 - 24, "MarkerLayout band clears the banner and the skip line" );

	// on screen: the tag sits right over the head point
	Marker m = PlaceMarker( l, 800.0f, 450.0f, false );
	Check( !m.arrow && Near( m.x, 800.0f ) && Near( m.y, 450.0f - 14.0f ), "Marker on screen: over the head" );
	// on screen but under the banner: pushed down into the band, no arrow
	m = PlaceMarker( l, 800.0f, 20.0f, false );
	Check( !m.arrow && m.y - 14.0f >= l.top - 0.01f, "Marker on screen under the banner: kept below it" );
	// on screen near the skip line: pulled up
	m = PlaceMarker( l, 800.0f, 880.0f, false );
	Check( !m.arrow && m.y + 14.0f <= l.bottom + 0.01f, "Marker on screen at the bottom: kept above the skip line" );
	// on screen at the left edge: the tag stays whole on screen
	m = PlaceMarker( l, 2.0f, 450.0f, false );
	Check( !m.arrow && m.x - 30.0f >= l.margin - 0.01f, "Marker at the left edge stays on screen" );
	m = PlaceMarker( l, 1599.0f, 450.0f, false );
	Check( !m.arrow && m.x + 30.0f <= 1600 - l.margin + 0.01f, "Marker at the right edge stays on screen" );

	// off each edge: an arrow, pointing toward him, tag and arrow inside the band
	struct { float px, py; const char *name; } off[] = { { -400.0f, 450.0f, "left" }, { 2000.0f, 450.0f, "right" }, { 800.0f, -300.0f, "top" }, { 800.0f, 1300.0f, "bottom" }, { -400.0f, -300.0f, "top-left" }, { 2000.0f, 1300.0f, "bottom-right" } };
	for( int i = 0; i < 6; i++ )
	{
		m = PlaceMarker( l, off[i].px, off[i].py, false );
		const float dx = off[i].px - 800.0f, dy = off[i].py - 450.0f;
		const bool dirOk = m.arrow && ( m.arrowDirX * dx + m.arrowDirY * dy ) > 0.0f && Near( m.arrowDirX * m.arrowDirX + m.arrowDirY * m.arrowDirY, 1.0f, 0.001f );
		const bool inside = m.x - 30.0f >= l.margin - 0.01f && m.x + 30.0f <= 1600 - l.margin + 0.01f && m.y - 14.0f >= l.top - 0.01f && m.y + 14.0f <= l.bottom + 0.01f
			&& m.arrowX - kMarkerArrowSize >= l.margin - 0.01f && m.arrowX + kMarkerArrowSize <= 1600 - l.margin + 0.01f && m.arrowY - kMarkerArrowSize >= l.top - 0.01f && m.arrowY + kMarkerArrowSize <= l.bottom + 0.01f;
		char name[64];
		snprintf( name, sizeof( name ), "Marker off screen %s: arrow toward him, inside the band", off[i].name );
		Check( dirOk && inside, name );
	}
	// the arrow is on the outside of the tag (farther from the centre than the tag)
	m = PlaceMarker( l, -400.0f, 450.0f, false );
	Check( m.arrowX < m.x - 30.0f && Near( m.arrowY, m.y, 0.5f ), "Marker left: arrow left of the tag" );
	// behind the camera: the pixel carries the sign of the side, the marker pins to that side; a point on screen but behind is not "on screen"
	m = PlaceMarker( l, 800.0f, 450.0f, true );
	Check( m.arrow, "Marker behind the camera, centre pixel: arrow" );
	m = PlaceMarker( l, 1400.0f + 5000.0f, 460.0f, true );
	Check( m.arrow && m.x > 800.0f && m.arrowDirX > 0.9f, "Marker behind, to the right: pinned right" );
	m = PlaceMarker( l, 800.0f, 450.0f, false );
	Check( !m.arrow, "Marker dead centre: on screen" );
}

// P15cc.5: a replayed shot is a world sound (entity 0) at the shooter's recorded eye, with the live fire event's values
static void TestReplaySound( void )
{
	bool allWorld = true;
	for( int slot = -1; slot <= 40; slot++ ) if( ReplaySoundEntity( slot ) != 0 ) allWorld = false;
	Check( allWorld, "ReplaySoundEntity: every slot (local, killer, other, out of range) is world entity 0" );
	Check( kShotChannel == 0, "ReplaySound: CHAN_AUTO, so shots of different shooters on entity 0 never cut each other" );
	Check( Near( kShotVolume, 1.0f, 0.0001f ) && Near( kShotAttenuation, 0.8f, 0.0001f ) && kShotPitchBase == 94 && kShotPitchRandom == 15, "ReplaySound: the live fire event values (1.0, 0.8, 94 + 0..15)" );
	Check( Near( ReplaySoundGain( 0.0f, 0.8f ), 1.0f, 0.0001f ), "ReplaySoundGain: at the camera full" );
	Check( Near( ReplaySoundGain( 400.0f, 0.8f ), 0.68f, 0.0001f ), "ReplaySoundGain: 400 u -> 0.68" );
	Check( Near( ReplaySoundGain( 1000.0f, 0.8f ), 0.2f, 0.0001f ), "ReplaySoundGain: 1000 u -> 0.2 (quieter than a near one)" );
	Check( ReplaySoundGain( 5000.0f, 0.8f ) == 0.0f, "ReplaySoundGain: far away clamps to 0" );
}

// P15cc.4: the scope picture of a replay, for every weapon that has a scope row
static void TestReplayScope( void )
{
	{	// P15df.2 / P15df.3: the AR-10 (id 20) and the Dragunov (id 24) have no row either: a replay scopes them through their optic (16x: 40 and 20)
		const int k16 = (int)tf_weapon_attach::ItemId::Scope16x;
		Check( tf_scope::GetScope( 20 ) == nullptr && tf_scope::GetScope( 24 ) == nullptr && ReplayScoped( 20, 40, k16 ) && ReplayScoped( 24, 20, k16 ) && !ReplayScoped( 20, 40 ) && !ReplayScoped( 24, 40 ),
			"ReplayScope (P15df): the AR-10 and the Dragunov have no row of their own; with the 16x a replay is scoped at 40 and 20, bare never" );
	}
	for( int r = 0; r < tf_scope::Count(); r++ )	// every weapon that has a scope row
	{
		const tf_scope::ScopeDef &row = tf_scope::At( r );
		char name[96];
		snprintf( name, sizeof( name ), "ReplayScoped: weapon %d at its zoom fov %d -> true", row.weaponId, row.zoomFov );
		Check( ReplayScoped( row.weaponId, row.zoomFov ), name );
		snprintf( name, sizeof( name ), "ReplayScoped: weapon %d at fov 0 and 90 -> false", row.weaponId );
		Check( !ReplayScoped( row.weaponId, 0 ) && !ReplayScoped( row.weaponId, 90 ), name );
	}
	const int k8x = (int)tf_weapon_attach::ItemId::Scope8x;	// P15de.1: the Scout's old scope is the 8x
	Check( ReplayScoped( WEAPON_SCOUT, 40, k8x ) && ReplayScoped( WEAPON_SCOUT, 15, k8x ) && !ReplayScoped( WEAPON_SCOUT, 40 ), "ReplayScoped: an 8x Scout at 40 and 15; a bare Scout is never scoped (P15de.1)" );
	Check( !ReplayScoped( WEAPON_SCOUT, 0, k8x ) && !ReplayScoped( WEAPON_SCOUT, 90, k8x ) && ReplayScoped( WEAPON_AUGA3, 40, k8x ) && ReplayScoped( WEAPON_AUGA3, 55, (int)tf_weapon_attach::ItemId::Acog ) && !ReplayScoped( WEAPON_AUGA3, 55 ),
		"ReplayScoped: an 8x Scout at 0 and 90 false; the AUG A3 with the 8x or the ACOG is scoped, bare it is not (P15de.1)" );
	Check( !ReplayScoped( WEAPON_AWP, 40 ) && ReplayScoped( WEAPON_AWP, 55, (int)tf_weapon_attach::ItemId::Acog ) && !ReplayScoped( WEAPON_AWP, 0, (int)tf_weapon_attach::ItemId::Acog ),
		"P15dd.3 ReplayScoped: a Default AWP at 40 is not scoped, an ACOG AWP at 55 is, at 0 it is not" );
	Check( ReplayScoped( WEAPON_AUGA3, 20, (int)tf_weapon_attach::ItemId::Scope16x ) && ReplayScoped( WEAPON_AUGA3, 40, (int)tf_weapon_attach::ItemId::Scope16x ) && !ReplayScoped( WEAPON_AUGA3, 20 ) && ReplayFov( 20, 90 ) == 20,
		"P15df.1 ReplayScoped: a 16x AUG A3 at 20 and 40 is scoped, bare it is not; ReplayFov replays 20 as 20" );
	Check( !ReplayScoped( WEAPON_MP7, 40 ) && !ReplayScoped( WEAPON_HKUSP, 40 ) && !ReplayScoped( WEAPON_AK47, 40 ), "ReplayScoped: a weapon without a scope row at 40 -> false" );
	Check( !ReplayScoped( 0, 40 ) && !ReplayScoped( -1, 40 ) && !ReplayScoped( 255, 40 ), "ReplayScoped: weapon 0, -1, 255 -> false" );
	Check( ReplayFov( 0, 90 ) == 90 && ReplayFov( 40, 90 ) == 40 && ReplayFov( 0, 100 ) == 100 && ReplayFov( 15, 100 ) == 15, "ReplayFov: recorded 0 -> the watcher's default, else the recorded" );
}

// P15cc.4: fov, weapon id and the ground flag survive the wire
static void TestWireZoom( void )
{
	std::vector<Sample> in;
	for( int i = 0; i < 40; i++ )
	{
		Sample s = MakeSample( 10.0f + i / 30.0f, 100.0f + i, 0.0f );
		s.fov = (unsigned char)( i % 3 == 0 ? 40 : ( i % 3 == 1 ? 0 : 15 ));
		s.weaponId = (unsigned char)( 18 + i % 4 );
		s.onGround = ( i % 2 ) == 0; s.ducking = ( i % 2 ) == 1; s.alive = ( i % 5 ) != 0;
		in.push_back( s );
	}
	std::vector<Sample> out;
	int pos = 0, chunks = 0, slot = 0;
	while( pos < (int)in.size())
	{
		unsigned char chunk[kChunkBytes];
		int written = 0;
		const int bytes = EncodeTrackChunk( 2, &in[pos], (int)in.size() - pos, 10.0f, chunk, sizeof( chunk ), written );
		if( bytes <= 0 || !DecodeTrackChunk( chunk, bytes, 10.0f, slot, out )) break;
		pos += written; chunks++;
	}
	bool ok = chunks >= 2 && out.size() == in.size();
	for( size_t i = 0; ok && i < in.size(); i++ )
		ok = out[i].fov == in[i].fov && out[i].weaponId == in[i].weaponId && out[i].onGround == in[i].onGround && out[i].ducking == in[i].ducking && out[i].alive == in[i].alive;
	Check( ok, "WireZoom: fov, weaponId, onGround, ducking, alive round trip over two chunks" );

	Sample a = MakeSample( 10.0f, 0.0f, 0.0f ), b = MakeSample( 10.1f, 10.0f, 0.0f );
	a.fov = 40; a.weaponId = 18; a.onGround = true; b.fov = 0; b.weaponId = 22; b.onGround = false;
	unsigned char buf[kChunkBytes];
	Sample two[2] = { a, b };
	int written = 0;
	const int bytes = EncodeTrackChunk( 1, two, 2, 10.0f, buf, sizeof( buf ), written );
	std::vector<Sample> d;
	Check( bytes > 0 && DecodeTrackChunk( buf, bytes, 10.0f, slot, d ) && d.size() == 2, "WireZoom: two samples decode" );
	Check( !DecodeTrackChunk( buf, bytes - 1, 10.0f, slot, d ), "WireZoom: a truncated 46-byte sample is rejected" );
	Sample m;
	std::vector<Sample> tr = { a, b };
	Check( SampleAt( tr, 10.05f, m ) && m.fov == 40 && m.weaponId == 18 && m.onGround, "WireZoom: SampleAt in the middle gives the earlier sample's fov, weapon, ground" );
	Check( SampleAt( tr, 10.099f, m ) && m.fov == 40 && m.weaponId == 18 && m.onGround, "WireZoom: SampleAt just before the later sample still the earlier one's" );
	Check( SampleAt( tr, 10.1f, m ) && m.fov == 0 && m.weaponId == 22 && !m.onGround, "WireZoom: SampleAt at the later sample gives its own" );
}

// ---- P15cc.1: the kill cam shows the grenade ----
static BrushSample GSample( float t, float x, float yaw, unsigned char flags = kBrushExists | kBrushVisible )
{
	BrushSample s = {};
	s.time = t; s.origin[0] = x; s.origin[1] = -x * 0.5f; s.origin[2] = 40.0f + t; s.angles[0] = 10.0f; s.angles[1] = yaw; s.angles[2] = -170.0f; s.flags = flags;
	return s;
}

static void TestGrenadeWire( void )
{
	std::vector<BrushSample> in, out;
	for( int i = 0; i < 120; i++ ) in.push_back( GSample( 4.0f + i / 30.0f, -1234.56f + i * 7.3f, -179.0f + i * 3.0f ));
	unsigned char buf[kChunkBytes];
	int written = 0;
	int n = EncodeGrenadeChunk( 77, 34, 301, 5, kGrenadeKilling, &in[0], 120, 4.0f, buf, sizeof( buf ), written );
	Check( n > 0 && n <= kChunkBytes && written > 0 && written < 120, "GrenadeWire: a long track fills a chunk and not more" );
	int key = 0, weapon = 0, model = 0, seq = 0;
	unsigned char flags = 0;
	Check( DecodeGrenadeChunk( buf, n, 4.0f, key, weapon, model, seq, flags, out ), "GrenadeWire: the chunk decodes" );
	Check( key == 77 && weapon == 34 && model == 301 && seq == 5 && flags == kGrenadeKilling && (int)out.size() == written, "GrenadeWire: key, weapon, model, sequence, flags, count" );
	bool close = true;
	for( size_t i = 0; i < out.size(); i++ )
	{
		close = close && Near( out[i].time, in[i].time, 0.0011f ) && Near( out[i].origin[0], in[i].origin[0], 0.13f ) && Near( out[i].origin[1], in[i].origin[1], 0.13f ) && Near( out[i].origin[2], in[i].origin[2], 0.13f );
		close = close && fabsf( Wrap180( out[i].angles[1] - in[i].angles[1] )) < 0.01f && fabsf( Wrap180( out[i].angles[2] - in[i].angles[2] )) < 0.01f && out[i].flags == in[i].flags;
	}
	Check( close, "GrenadeWire: time within 1 ms, origin within 1/8 u, angles within 0.01 deg, flags" );
	// the rest goes into more chunks; decoded in order they are the whole track
	std::vector<BrushSample> all = out;
	int pos = written, chunks = 1;
	while( pos < 120 )
	{
		n = EncodeGrenadeChunk( 77, 34, 301, 5, 0, &in[pos], 120 - pos, 4.0f, buf, sizeof( buf ), written );
		if( n <= 0 || written <= 0 || !DecodeGrenadeChunk( buf, n, 4.0f, key, weapon, model, seq, flags, all )) break;
		pos += written; chunks++;
	}
	Check( pos == 120 && (int)all.size() == 120 && chunks >= 2 && Near( all[119].time, in[119].time, 0.0011f ) && all[60].time < all[61].time, "GrenadeWire: a track split over chunks keeps its order" );
	n = EncodeGrenadeChunk( 77, 34, 301, 5, 0, &in[0], 3, 4.0f, buf, sizeof( buf ), written );
	std::vector<BrushSample> none;
	Check( !DecodeGrenadeChunk( buf, n - 1, 4.0f, key, weapon, model, seq, flags, none ) && none.empty(), "GrenadeWire: a truncated chunk is rejected, nothing appended" );
	buf[0] = (unsigned char)MsgType::Brush;
	Check( !DecodeGrenadeChunk( buf, n, 4.0f, key, weapon, model, seq, flags, none ), "GrenadeWire: a wrong message type is rejected" );
	Check( EncodeGrenadeChunk( 1, 34, 1, 0, 0, &in[0], 0, 4.0f, buf, sizeof( buf ), written ) == 0 && written == 0, "GrenadeWire: no samples encodes nothing" );

	GrenadeEvent ev[2] = { { 5.25f, GrenadeEventKind::Bounce, { 100.5f, -200.25f, 30.0f } }, { 6.5f, GrenadeEventKind::Explode, { -1.0f, 2.0f, 3.125f } } };
	std::vector<GrenadeEvent> eo;
	n = EncodeGrenadeEvents( 9, ev, 2, 4.0f, buf, sizeof( buf ), written );
	Check( n > 0 && written == 2 && DecodeGrenadeEvents( buf, n, 4.0f, key, eo ) && key == 9 && eo.size() == 2, "GrenadeWire: events round trip" );
	Check( eo.size() == 2 && eo[0].kind == GrenadeEventKind::Bounce && eo[1].kind == GrenadeEventKind::Explode && Near( eo[0].time, 5.25f, 0.0011f ) && Near( eo[1].time, 6.5f, 0.0011f ), "GrenadeWire: event kind and time" );
	Check( eo.size() == 2 && Near( eo[0].origin[0], 100.5f, 0.13f ) && Near( eo[0].origin[1], -200.25f, 0.13f ) && Near( eo[1].origin[2], 3.125f, 0.13f ), "GrenadeWire: event origin within 1/8 u" );
	std::vector<GrenadeEvent> bad;
	Check( !DecodeGrenadeEvents( buf, n - 1, 4.0f, key, bad ) && bad.empty(), "GrenadeWire: truncated events rejected" );
	buf[0] = (unsigned char)MsgType::Grenade;
	Check( !DecodeGrenadeEvents( buf, n, 4.0f, key, bad ), "GrenadeWire: events with a wrong message type rejected" );
	Check( EncodeGrenadeEvents( 9, ev, 0, 4.0f, buf, sizeof( buf ), written ) == 0, "GrenadeWire: no events encodes nothing" );
	Check( (int)MsgType::Grenade == 10 && (int)MsgType::GrenadeEvents == 11 && (int)MsgType::SilenceStatic == 9, "GrenadeWire: message types 10 and 11 after the existing ones" );
}

// ---- P15cq.8: the kill cam shows the hostages ----
static NpcSample NSample( float t, float x, float yaw, short seq, float frame, float rate, unsigned char flags = kNpcExists | kNpcAlive | kNpcVisible )
{
	NpcSample s = {};
	s.time = t; s.origin[0] = x; s.origin[1] = -x * 0.5f; s.origin[2] = 36.0f; s.yaw = yaw; s.sequence = seq; s.frame = frame; s.framerate = rate; s.flags = flags; s.animTime = t;
	return s;
}

static void TestNpcChunk( void )
{
	std::vector<NpcSample> in, out;
	for( int i = 0; i < 80; i++ ) in.push_back( NSample( 4.0f + i / 15.0f, -1234.56f + i * 7.3f, -179.0f + i * 4.0f, (short)( i % 20 ), (float)( i * 3 % 256 ), i % 2 ? 1.0f : -0.5f, (unsigned char)( kNpcExists | ( i % 3 ? kNpcAlive : 0 ) | ( i % 4 ? kNpcVisible : 0 ) | ( i % 5 ? kNpcDucked : 0 ))));
	unsigned char buf[kChunkBytes];
	int written = 0, key = 0, model = 0;
	int n = EncodeNpcChunk( 12, 303, &in[0], 80, 4.0f, buf, sizeof( buf ), written );
	Check( n > 0 && n <= kChunkBytes && written > 0 && written < 80 && buf[0] == 12, "NpcChunk: a long track fills a chunk and not more, type byte 12" );
	Check( (int)MsgType::Npc == 12 && DecodeNpcChunk( buf, n, 4.0f, key, model, out ), "NpcChunk: the chunk decodes" );
	Check( key == 12 && model == 303 && (int)out.size() == written, "NpcChunk: key, model, count" );
	bool close = true;
	for( size_t i = 0; i < out.size(); i++ )
	{
		const NpcSample &a = in[i], &b = out[i];
		float dy = fabsf( a.yaw - b.yaw ); if( dy > 180.0f ) dy = 360.0f - dy;
		if( !Near( a.time, b.time, 0.0011f ) || !Near( a.origin[0], b.origin[0], 0.13f ) || !Near( a.origin[1], b.origin[1], 0.13f ) || !Near( a.origin[2], b.origin[2], 0.13f )
			|| dy > 1.5f || a.sequence != b.sequence || !Near( a.frame, b.frame, 1.0f ) || !Near( a.framerate, b.framerate, 1.0f / 16.0f ) || a.flags != b.flags ) close = false;
	}
	Check( close, "NpcChunk: time 1 ms, origin 1/8 u, yaw 1.5 deg, sequence, frame within 1, framerate within 1/16, flags" );
	Check( Near( out[1].framerate, 1.0f ) && Near( out[0].framerate, -0.5f ), "NpcChunk: the framerate keeps its sign" );
	std::vector<NpcSample> all;
	int pos = 0, chunks = 0;
	while( pos < 80 )
	{
		n = EncodeNpcChunk( 12, 303, &in[pos], 80 - pos, 4.0f, buf, sizeof( buf ), written );
		if( n <= 0 || written <= 0 || !DecodeNpcChunk( buf, n, 4.0f, key, model, all )) break;
		pos += written; chunks++;
	}
	Check( pos == 80 && (int)all.size() == 80 && chunks >= 2 && Near( all[79].time, in[79].time, 0.0011f ), "NpcChunk: a track split over chunks keeps its order" );
	n = EncodeNpcChunk( 12, 303, &in[0], 3, 4.0f, buf, sizeof( buf ), written );
	std::vector<NpcSample> none;
	Check( n > 0 && written == 3 && !DecodeNpcChunk( buf, n - 1, 4.0f, key, model, none ) && none.empty(), "NpcChunk: a truncated chunk is rejected, nothing appended" );
	Check( !DecodeNpcChunk( buf, 3, 4.0f, key, model, none ), "NpcChunk: a short buffer is rejected" );
	buf[0] = (unsigned char)MsgType::Grenade;
	Check( !DecodeNpcChunk( buf, n, 4.0f, key, model, none ), "NpcChunk: a wrong message type is rejected" );
	Check( EncodeNpcChunk( 1, 1, &in[0], 0, 4.0f, buf, sizeof( buf ), written ) == 0 && written == 0, "NpcChunk: no samples encodes nothing" );
	Check( EncodeNpcChunk( 1, 1, &in[0], 5, 4.0f, buf, 20, written ) == 0 && written == 0, "NpcChunk: a cap too small for one sample encodes nothing" );
	int w1 = 0;
	n = EncodeNpcChunk( 1, 1, &in[0], 80, 4.0f, buf, 7 + 17 * 3 + 5, w1 );
	Check( n == 7 + 17 * 3 && w1 == 3, "NpcChunk: written stops at the cap" );
	Check( kMaxNpcRecords * ( 5 * (int)kNpcRecordHz + 1 ) * 17 <= 16 * kChunkBytes, "NpcChunk: eight hostages over a five second window stay within about 16 chunks" );
}

static void TestNpcSampleAt( void )
{
	std::vector<NpcSample> tr, none;
	tr.push_back( NSample( 10.0f, 0.0f, 170.0f, 4, 10.0f, 1.0f ));
	tr.push_back( NSample( 10.2f, 100.0f, -170.0f, 5, 40.0f, 1.0f, kNpcExists | kNpcVisible ));	// died: not alive
	tr.push_back( NSample( 10.4f, 100.0f, -170.0f, 5, 80.0f, 1.0f, 0 ));	// the cut marker
	tr.push_back( NSample( 11.0f, 300.0f, 0.0f, 6, 0.0f, 1.0f ));
	NpcSample o;
	Check( !NpcSampleAt( none, 10.0f, o ), "NpcSampleAt: an empty track gives nothing" );
	Check( !NpcSampleAt( tr, 9.9f, o ), "NpcSampleAt: before the first sample gives nothing" );
	Check( NpcSampleAt( tr, 10.1f, o ) && Near( o.origin[0], 50.0f, 0.01f ) && Near( o.time, 10.1f ), "NpcSampleAt: the origin is interpolated" );
	Check( Near( o.yaw, 180.0f, 0.01f ) || Near( o.yaw, -180.0f, 0.01f ), "NpcSampleAt: the yaw takes the short way round" );
	Check( o.sequence == 4 && Near( o.frame, 10.0f ) && Near( o.animTime, 10.0f ) && ( o.flags & kNpcAlive ), "NpcSampleAt: the earlier sample's sequence, frame, flags and animation clock" );
	Check( NpcSampleAt( tr, 10.3f, o ) && o.sequence == 5 && !( o.flags & kNpcAlive ) && ( o.flags & kNpcVisible ) && Near( o.origin[0], 100.0f, 0.01f ), "NpcSampleAt: a dead hostage stays where it lies, its own flags" );
	Check( NpcSampleAt( tr, 10.7f, o ) && !( o.flags & kNpcVisible ) && Near( o.origin[0], 100.0f ), "NpcSampleAt: nothing is interpolated into or across a cut marker" );
	Check( NpcSampleAt( tr, 11.0f, o ) && o.sequence == 6 && Near( o.origin[0], 300.0f ), "NpcSampleAt: exactly the last sample" );
	Check( NpcSampleAt( tr, 12.0f, o ) && o.sequence == 6, "NpcSampleAt: after the last sample the last one holds" );
}

// ---- P15cu.2: the hostage HP bar of a replay (H119) ----
static void TestNpcBarWire( void )
{
	std::vector<NpcSample> in, out;
	const unsigned char bars[3] = { 0, 1, 100 };
	for( int i = 0; i < 3; i++ ) { NpcSample s = NSample( 4.0f + i * 0.1f, 10.0f * i, 0.0f, 4, 0.0f, 1.0f ); s.bar = bars[i]; s.ledTeam = 2; s.health = 77; in.push_back( s ); }
	unsigned char buf[kChunkBytes];
	int written = 0, key = 0, model = 0;
	const int n = EncodeNpcChunk( 3, 303, &in[0], 3, 4.0f, buf, sizeof( buf ), written );
	Check( n == 7 + 3 * 17 && written == 3, "NpcBarWire: the chunk is 7 + 3 x 17 bytes" );
	Check( DecodeNpcChunk( buf, n, 4.0f, key, model, out ) && out.size() == 3 && out[0].bar == 0 && out[1].bar == 1 && out[2].bar == 100, "NpcBarWire: the bars 0, 1 and 100 decode as they were" );
	Check( out[1].ledTeam == 0 && out[1].health == 0, "NpcBarWire: the led team and the health never travel" );
	std::vector<NpcSample> none;
	Check( !DecodeNpcChunk( buf, n - 1, 4.0f, key, model, none ) && none.empty(), "NpcBarWire: a chunk one byte short is refused" );
	buf[7 + 17 - 1] = 150;	// the bar of sample 0, hand-made out of range
	std::vector<NpcSample> bad;
	Check( DecodeNpcChunk( buf, n, 4.0f, key, model, bad ) && bad.size() == 3 && bad[0].bar == 0 && bad[2].bar == 100, "NpcBarWire: a decoded bar above 100 is read as 0" );
	in[0].bar = 200;
	EncodeNpcChunk( 3, 303, &in[0], 1, 4.0f, buf, sizeof( buf ), written );
	std::vector<NpcSample> clamp;
	Check( DecodeNpcChunk( buf, 7 + 17, 4.0f, key, model, clamp ) && clamp[0].bar == 0, "NpcBarWire: the encoder never writes a bar above 100" );
}

static void TestNpcBarPerView( void )
{
	const NpcView views[3] = { NpcView::SpecialForce, NpcView::Rebels, NpcView::Everyone };
	bool ok = true;
	for( int v = 0; v < 3; v++ )
		for( unsigned char led = 0; led <= 2; led++ )
			for( int h = 0; h <= 255; h += ( h < 3 ? 1 : ( h > 98 ? 1 : 31 )))
			{
				const unsigned char got = NpcBarFor( views[v], led, (unsigned char)h );
				bool shows = led != 0 && h != 0;
				if( v == 0 ) shows = shows && led == 2;
				if( v == 1 ) shows = shows && led == 1;
				const unsigned char want = shows ? (unsigned char)( h > 100 ? 100 : h ) : 0;
				if( got != want ) ok = false;
			}
	Check( ok, "NpcBarPerView: Special Force sees only Special Force-led, Rebels only Rebel-led, Everyone any led; none or health 0 gives 0; health is clamped to 100" );
	Check( NpcBarFor( NpcView::Everyone, 1, 255 ) == 100 && NpcBarFor( NpcView::Rebels, 1, 1 ) == 1 && NpcBarFor( NpcView::Everyone, 3, 50 ) == 0, "NpcBarPerView: 255 -> 100, 1 stays 1, an unknown led team gives 0" );
	Check( WatcherView( 1 ) == NpcView::Rebels && WatcherView( 2 ) == NpcView::SpecialForce && WatcherView( 0 ) == NpcView::Everyone && WatcherView( 3 ) == NpcView::Everyone && WatcherView( -1 ) == NpcView::Everyone, "NpcBarPerView: WatcherView maps Rebel, Special Force and everything else" );
	Check( !strcmp( NpcViewName( NpcView::SpecialForce ), "sf" ) && !strcmp( NpcViewName( NpcView::Rebels ), "rebels" ) && !strcmp( NpcViewName( NpcView::Everyone ), "everyone" ), "NpcBarPerView: the view names of the log" );
}

static void TestNpcBarSampleAt( void )
{
	std::vector<NpcSample> tr;
	tr.push_back( NSample( 10.0f, 0.0f, 0.0f, 4, 0.0f, 1.0f )); tr.back().bar = 80;
	tr.push_back( NSample( 10.4f, 100.0f, 0.0f, 4, 0.0f, 1.0f )); tr.back().bar = 40;
	NpcSample o;
	Check( NpcSampleAt( tr, 10.39f, o ) && o.bar == 80 && Near( o.origin[0], 97.5f, 0.1f ), "NpcBarSampleAt: the bar is the earlier sample's until the next one, the origin is interpolated" );
	Check( NpcSampleAt( tr, 10.4f, o ) && o.bar == 40, "NpcBarSampleAt: at the second sample's time the bar is its value" );
}

static void TestNpcGate( void )
{
	std::vector<NpcSample> w, g;
	for( int i = 0; i < 10; i++ ) w.push_back( NSample( 5.0f + i * 0.1f, (float)i * 10.0f, 0.0f, 4, 0.0f, 1.0f, kNpcExists | kNpcAlive ));
	std::vector<Interval> iv;
	Interval a = { 5.15f, 5.45f }, b = { 5.65f, 5.95f };
	iv.push_back( a ); iv.push_back( b );
	NpcGate( w, iv, g );
	int visible = 0, markers = 0;
	bool hiddenLeak = false;
	for( const NpcSample &s : g )
	{
		if( s.flags & kNpcVisible ) visible++; else markers++;
		if( ( s.flags & kNpcVisible ) && !InIntervals( iv, s.time )) hiddenLeak = true;
	}
	Check( visible == 6 && markers == 1 && !hiddenLeak, "NpcGate: only the samples inside an interval are visible, one marker where a run ends before the next sample" );
	Check( g.size() == 7 && !( g[3].flags & kNpcVisible ) && Near( g[3].time, 5.5f, 0.001f ) && Near( g[3].origin[0], 40.0f ), "NpcGate: the marker is at the next sample's time, where the hostage was last seen" );
	bool noHidden = true;
	for( const NpcSample &s : g ) if( s.origin[0] == 0.0f || s.origin[0] == 10.0f || s.origin[0] == 60.0f ) noHidden = false;
	Check( noHidden, "NpcGate: a position from a hidden stretch is never sent" );
	NpcGate( w, std::vector<Interval>(), g );
	Check( g.empty(), "NpcGate: no interval sends nothing" );
	NpcGate( std::vector<NpcSample>(), iv, g );
	Check( g.empty(), "NpcGate: an empty window sends nothing" );
	std::vector<Interval> all; Interval whole = { 0.0f, 99.0f }; all.push_back( whole );
	NpcGate( w, all, g );
	Check( g.size() == 10 && ( g[9].flags & kNpcVisible ), "NpcGate: a whole-window interval sends every sample, no marker" );
}

static void TestGrenadeSelection( void )
{
	std::vector<Interval> none, iv;
	Interval a = { 5.0f, 6.0f };
	iv.push_back( a );
	Check( GrenadeSampleSent( true, none, 1.0f ) && GrenadeSampleSent( true, iv, 5.5f ) && GrenadeSampleSent( true, iv, 9.0f ), "GrenadeSelection: the killing grenade at every time" );
	Check( GrenadeSampleSent( false, iv, 5.5f ) && GrenadeSampleSent( false, iv, 5.0f ) && GrenadeSampleSent( false, iv, 6.0f ), "GrenadeSelection: another one inside an interval, borders included" );
	Check( !GrenadeSampleSent( false, iv, 4.99f ) && !GrenadeSampleSent( false, iv, 6.01f ) && !GrenadeSampleSent( false, none, 5.5f ), "GrenadeSelection: another one outside every interval, or with none" );
	// the gate: a hidden run is closed by "not there" markers
	std::vector<BrushSample> w, g;
	for( int i = 0; i < 10; i++ ) w.push_back( GSample( 1.0f + i * 0.1f, i * 10.0f, 0.0f ));
	std::vector<Interval> mid;
	Interval b = { 1.25f, 1.55f };
	mid.push_back( b );
	GrenadeGate( w, true, none, g );
	Check( g.size() == w.size(), "GrenadeSelection: the gate keeps every sample of the killing grenade, no marker" );
	GrenadeGate( w, false, mid, g );
	int visible = 0, markers = 0;
	for( const BrushSample &s : g ) { if( s.flags & kBrushVisible ) visible++; else markers++; }
	Check( visible == 3 && markers == 2, "GrenadeSelection: a run of 3 samples is bracketed by 2 markers (before and after)" );
	BrushSample at;
	Check( BrushAt( g, 1.1f, at ) && !( at.flags & kBrushVisible ), "GrenadeSelection: the grenade is not drawn before its run" );
	Check( BrushAt( g, 1.4f, at ) && ( at.flags & kBrushVisible ), "GrenadeSelection: it is drawn inside its run" );
	Check( BrushAt( g, 1.9f, at ) && !( at.flags & kBrushVisible ), "GrenadeSelection: it is gone after its run, not interpolated on to the next sample" );
	std::vector<Interval> e2;
	GrenadeGate( w, false, e2, g );
	Check( g.empty(), "GrenadeSelection: nothing is sent of a grenade that was never seen" );
}

static void TestGrenadeWindow( void )
{
	std::vector<BrushSample> s, w;
	for( int i = 0; i <= 40; i++ ) s.push_back( GSample( 2.0f + i * 0.1f, i * 5.0f, i * 4.0f ));	// thrown at 2.0, last sample at 6.0
	s.push_back( GSample( 6.05f, 200.0f, 0.0f, kBrushExists ));	// the blast: gone from here on
	BrushWindow( s, false, 3.0f, 6.5f, w );
	Check( !w.empty() && Near( w[0].time, 3.0f ) && Near( w[0].origin[0], 50.0f, 0.01f ) && ( w[0].flags & kBrushVisible ), "GrenadeWindow: thrown before the window: its state at the window start comes first" );
	Check( !( w.back().flags & kBrushVisible ), "GrenadeWindow: an exploded grenade ends with a not-visible sample" );
	BrushWindow( s, false, 7.0f, 9.0f, w );
	Check( w.size() == 1 && !( w[0].flags & kBrushVisible ), "GrenadeWindow: after its end, only a not-visible state" );
	BrushWindow( s, false, 0.5f, 1.5f, w );
	Check( w.size() == 1 && !( w[0].flags & kBrushExists ), "GrenadeWindow: a grenade thrown after the window yields nothing visible" );
	BrushSample a;
	std::vector<BrushSample> two;
	two.push_back( GSample( 1.0f, 0.0f, 170.0f ));
	two.push_back( GSample( 2.0f, 100.0f, -170.0f ));
	Check( BrushAt( two, 1.5f, a ) && Near( a.origin[0], 50.0f, 0.01f ) && Near( fabsf( Wrap180( a.angles[1] )), 180.0f, 0.01f ), "GrenadeWindow: the angle is interpolated by the shortest arc" );
}

static void TestGrenadeBannerWeapon( void )
{
	Check( BannerWeapon( 34, 11 ) == 34, "GrenadeBanner: an M61 kill names the M61, not the rifle in hand" );
	Check( BannerWeapon( 35, 11 ) == 35, "GrenadeBanner: a flashbang kill names the flashbang" );
	Check( BannerWeapon( 0, 11 ) == 11, "GrenadeBanner: a kill that is not a grenade names the weapon in hand" );
	Check( BannerWeapon( 0, 0 ) == 0, "GrenadeBanner: nothing in hand, no grenade: 0" );
}

// ---- P15cf.7: a ghost's look in the kill cam ----
static void TestGhostWire( void )
{
	const unsigned char amts[] = { 0, 13, 20, 26, 102, 255 };
	std::vector<Sample> in;
	for( int i = 0; i < 6; i++ )
	{
		Sample s = MakeSample( 10.0f + i / 30.0f, 100.0f + i, 0.0f );
		s.renderAmt = amts[i]; s.alive = true; s.ducking = ( i % 2 ) == 1; s.onGround = ( i % 3 ) == 0;
		in.push_back( s );
	}
	unsigned char buf[kChunkBytes];
	int written = 0, slot = 0;
	const int bytes = EncodeTrackChunk( 2, in.data(), 6, 10.0f, buf, sizeof( buf ), written );
	std::vector<Sample> out;
	bool ok = bytes > 0 && written == 6 && DecodeTrackChunk( buf, bytes, 10.0f, slot, out ) && out.size() == 6;
	for( int i = 0; ok && i < 6; i++ )
		ok = out[i].renderAmt == amts[i] && out[i].alive == in[i].alive && out[i].ducking == in[i].ducking && out[i].onGround == in[i].onGround;
	Check( ok, "GhostWire: renderAmt 0, 13, 20, 26, 102, 255 survive encode and decode, with the alive, ducking and ground flags" );
	Check( bytes == 4 + 6 * 46, "GhostWire: the sample is still 46 bytes (renderAmt rides in the flags byte)" );
	Check( PackRenderAmt( 0 ) == 0 && PackRenderAmt( 13 ) == 13 && PackRenderAmt( 26 ) == 26 && PackRenderAmt( 102 ) == 30 && PackRenderAmt( 255 ) == 31 && PackRenderAmt( 40 ) == 29 && PackRenderAmt( -3 ) == 0, "GhostWire: PackRenderAmt codes" );
	Check( UnpackRenderAmt( 0 ) == 0 && UnpackRenderAmt( 29 ) == 29 && UnpackRenderAmt( 30 ) == 102 && UnpackRenderAmt( 31 ) == 255, "GhostWire: UnpackRenderAmt codes" );
	// a cut between two ghost samples: the puppet is not drawn across it; a normal player is interpolated as ever
	Sample a = MakeSample( 10.0f, 0.0f, 0.0f ), b = MakeSample( 10.5f, 50.0f, 0.0f ), m;
	a.renderAmt = 13; b.renderAmt = 13;
	std::vector<Sample> gap = { a, b };
	Check( SampleAt( gap, 10.25f, m ) && m.renderAmt == 255, "GhostWire: a 0.5 s hole between two ghost samples is not drawn (renderAmt 255)" );
	Check( SampleAt( gap, 10.5f, m ) && m.renderAmt == 13, "GhostWire: at the sample after the hole he is drawn again" );
	b.time = 10.1f;
	std::vector<Sample> near2 = { a, b };
	Check( SampleAt( near2, 10.05f, m ) && m.renderAmt == 13, "GhostWire: two neighbouring ghost samples are interpolated and keep their amount" );
	a.renderAmt = 0; b.renderAmt = 0; b.time = 10.5f;
	std::vector<Sample> plain = { a, b };
	Check( SampleAt( plain, 10.25f, m ) && m.renderAmt == 0, "GhostWire: a hole between two normal samples is interpolated as before" );
}

static void KillcamSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestEligible();
	TestWindow();
	TestIntervals();
	TestCone();
	TestPhase();
	TestWire();
	TestSampleAt();
	TestBodyPose();
	TestKillerViewAmt();	// P15cg.3
	TestFinal();
	TestMarker();
	TestNoPresent();
	TestLeaks();
	TestHidesLive();
	TestReplaySound();
	TestReplayScope();
	TestWireZoom();
	TestGrenadeWire();
	TestNpcChunk();
	TestNpcSampleAt();
	TestNpcBarWire();
	TestNpcBarPerView();
	TestNpcBarSampleAt();
	TestNpcGate();
	TestGrenadeSelection();
	TestGrenadeWindow();
	TestGrenadeBannerWeapon();
	TestGhostWire();
	gEngfuncs.Con_Printf( "tf_killcam_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_Killcam_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_killcam_selftest", KillcamSelfTest_f );
}

#endif // TF_DEV_TESTS
