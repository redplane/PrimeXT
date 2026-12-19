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
	TestFinal();
	TestMarker();
	TestNoPresent();
	gEngfuncs.Con_Printf( "tf_killcam_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_Killcam_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_killcam_selftest", KillcamSelfTest_f );
}

#endif // TF_DEV_TESTS
