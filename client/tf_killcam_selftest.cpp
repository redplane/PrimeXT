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
#include "cl_util.h"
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
	s.frame = 12.5f; s.framerate = 1.0f; s.weaponModel = 321; s.viewModel = 322; s.weaponAnim = 4;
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
			&& out[i].team == 2 && Near( out[i].frame, 12.5f, 0.01f ) && Near( out[i].weaponAnimStart, in[i].weaponAnimStart, 0.001f );
	}
	Check( ok, "track samples keep order and precision" );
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
}

static FinalFacts GoodFinal( void )
{
	FinalFacts f = {};
	f.enabled = true; f.multiplayer = true; f.anyHuman = true; f.killerIsPlayer = true; f.victimWasLastOrVip = true; f.lastKillAge = 0.1f; f.killerHistory = 3.0f;
	f.roundEndWhy = (int)tf_round_rules::Why::SfEliminated;
	return f;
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
	gEngfuncs.Con_Printf( "tf_killcam_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

void TF_Killcam_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_killcam_selftest", KillcamSelfTest_f );
}

#endif // TF_DEV_TESTS
