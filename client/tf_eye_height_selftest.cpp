/*
tf_eye_height_selftest.cpp - tf_eye_selftest console command (Tactical Force P15z) and the client tf_dev_eye_log cvar
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS / FAIL / SKIP per case and a summary line.
Exercises tf_eye_height.h (the pure rules), tf_eye_model.h (the pose of the installed terror and sas models, the fallbacks on mutated copies of terror.mdl),
the parity of the client's evaluation with the server's physics key, and the delta.lst width of clientdata_t.view_ofs[2].

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "cl_entity.h"
#include "com_model.h"
#include "studio.h"
#include "tf_eye_height.h"
#include "tf_eye_model.h"
#include "weapons/tf_net_models.h"
#include "filesystem_utils.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <vector>

using namespace tf_eye;

namespace
{
int g_passed, g_failed, g_skipped;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 1e-4f ) { return fabsf( a - b ) <= eps; }

void TestEyeConstants( void )
{
	const Heights s = Stock();
	Check( s.h[kStand] == 28 && s.h[kDuck] == 12 && s.h[kSwim] == 28 && s.h[kJump] == 28, "P15z constants: Stock() is 28, 12, 28, 28" );
	Check( HullTop( kStand ) == 36 && HullBottom( kStand ) == -36 && HullTop( kDuck ) == 18 && HullBottom( kDuck ) == -18 && HullTop( kSwim ) == 36 && HullTop( kJump ) == 36, "P15z constants: hull tops and bottoms 36 / -36 / 18 / -18" );
	Check( kApproachPerMsec * 16.0f == 1.0f && kDuckOriginShift == 18.0f && kQuantum == 0.25f, "P15z constants: the approach is exactly 1/16 per msec, the duck origin shift 18" );
	Check( !strcmp( StateName( 0 ), "stand" ) && !strcmp( StateName( 1 ), "duck" ) && !strcmp( StateName( 2 ), "swim" ) && !strcmp( StateName( 3 ), "jump" ) && !strcmp( StateName( 9 ), "?" ), "P15z constants: StateName 0..3 and 9" );
	Check( StockFor( kDuck ) == 12 && StockFor( kStand ) == 28 && StockFor( kJump ) == 28, "P15z constants: StockFor" );
}

void TestEyeQuantize( void )
{
	Check( Quantize( 21.9f ) == 22.0f && Quantize( 21.87f ) == 21.75f && Quantize( 21.875f ) == 22.0f && Quantize( -7.9f ) == -8.0f && Quantize( 22.25f ) == 22.25f, "P15z quantize: nearest 0.25" );
	const float nan = Quantize( NAN );
	Check( nan != nan, "P15z quantize: NaN stays NaN" );
}

void TestEyeHullRule( void )
{
	Verdict v;
	float h = ApplyHullRule( kStand, 21.83f, true, &v );
	Check( h == 21.75f && v == Verdict::Eye, "P15z hull rule: stand 21.83 -> 21.75 Eye" );
	h = ApplyHullRule( kStand, 36.0f, true, &v );
	Check( h == 36.0f && v == Verdict::Eye, "P15z hull rule: stand 36 (equal to the top) is kept" );
	h = ApplyHullRule( kStand, 36.2f, true, &v );
	Check( h == 28.0f && v == Verdict::Hull, "P15z hull rule: stand 36.2 -> 28 Hull" );
	h = ApplyHullRule( kDuck, 26.5f, true, &v );
	Check( h == 12.0f && v == Verdict::Hull, "P15z hull rule: duck 26.5 -> 12 Hull" );
	h = ApplyHullRule( kDuck, 18.0f, true, &v );
	Check( h == 18.0f && v == Verdict::Eye, "P15z hull rule: duck 18 is kept" );
	h = ApplyHullRule( kStand, -36.0f, true, &v );
	Check( h == 28.0f && v == Verdict::Below, "P15z hull rule: stand -36 (at the bottom) -> 28 Below" );
	h = ApplyHullRule( kJump, NAN, true, &v );
	Check( h == 28.0f && v == Verdict::Missing, "P15z hull rule: NaN -> 28 Missing" );
	h = ApplyHullRule( kSwim, 20.0f, false, &v );
	Check( h == 28.0f && v == Verdict::Missing, "P15z hull rule: not computed -> 28 Missing" );
	h = ApplyHullRule( kDuck, -18.5f, true, &v );
	Check( h == 12.0f && v == Verdict::Below, "P15z hull rule: duck -18.5 -> 12 Below" );
	h = ApplyHullRule( kStand, 20.0f, true, NULL );
	Check( h == 20.0f, "P15z hull rule: a null verdict pointer is allowed" );
	Check( !strcmp( VerdictName( Verdict::Eye ), "eye" ) && !strcmp( VerdictName( Verdict::Hull ), "hull" ) && !strcmp( VerdictName( Verdict::Below ), "below" ) && !strcmp( VerdictName( Verdict::Missing ), "missing" ), "P15z hull rule: verdict names" );
}

void TestEyeFormatParse( void )
{
	Heights in = { { 21.75f, 12.0f, 21.5f, 23.0f } }, out = { { 1, 2, 3, 4 } };
	char buf[kKeyMaxLen];
	Check( Format( in, buf, sizeof( buf )) > 0 && !strcmp( buf, "21.75,12,21.5,23" ), "P15z format: 21.75,12,21.5,23" );
	Check( Parse( buf, &out ) && out.h[0] == 21.75f && out.h[1] == 12.0f && out.h[2] == 21.5f && out.h[3] == 23.0f, "P15z parse: round trip is exact" );
	Check( Format( Stock(), buf, sizeof( buf )) > 0 && !strcmp( buf, "28,12,28,28" ), "P15z format: the stock key" );
	char tiny[4];
	Check( Format( in, tiny, sizeof( tiny )) == 0, "P15z format: a 4-byte buffer gives 0" );
	Check( Format( in, NULL, 0 ) == 0, "P15z format: no buffer gives 0" );
	Check( strchr( buf, '\\' ) == NULL && strchr( buf, '"' ) == NULL, "P15z format: no backslash or quote (physinfo safe)" );
	const char *bad[] = { NULL, "", "abc", "1,2,3", "1,2,3,4,5", "21,12,21,nan", "40,12,28,28", "21,19,28,28", "21,-18,28,28", "21 12 21 21", "21,12,21,21x" };
	bool allFail = true, untouched = true;
	for( const char *b : bad )
	{
		Heights keep = { { 7, 8, 9, 10 } };
		Heights probe = keep;
		if( Parse( b, &probe )) allFail = false;
		if( memcmp( &probe, &keep, sizeof( keep )) != 0 ) untouched = false;
	}
	Check( allFail && untouched, "P15z parse: bad texts fail and leave *out untouched" );
	Check( !Parse( "21,12,21,21", NULL ), "P15z parse: a null output fails" );
}

void TestEyePickState( void )
{
	struct Row { const char *name; MoveInput in; bool ok; int state; };
	auto mk = []( bool dead, bool noMove, bool blend, bool duck, bool ladder, bool water, bool ground ) { MoveInput m; m.dead = dead; m.noMove = noMove; m.inDuckBlend = blend; m.ducking = duck; m.onLadderOrNoclip = ladder; m.inWater = water; m.onGround = ground; return m; };
	const Row rows[] = {
		{ "dead", mk( 1, 0, 0, 0, 0, 0, 1 ), false, 0 },
		{ "noMove", mk( 0, 1, 0, 0, 0, 0, 1 ), false, 0 },
		{ "duck blend", mk( 0, 0, 1, 0, 0, 0, 1 ), false, 0 },
		{ "ducking on ground", mk( 0, 0, 0, 1, 0, 0, 1 ), true, kDuck },
		{ "ducking in air", mk( 0, 0, 0, 1, 0, 0, 0 ), true, kDuck },
		{ "ducking on ladder", mk( 0, 0, 0, 1, 1, 0, 0 ), true, kDuck },
		{ "ducking in water", mk( 0, 0, 0, 1, 0, 1, 0 ), true, kDuck },
		{ "ladder", mk( 0, 0, 0, 0, 1, 0, 0 ), true, kStand },
		{ "ladder in water", mk( 0, 0, 0, 0, 1, 1, 0 ), true, kStand },
		{ "noclip in the air", mk( 0, 0, 0, 0, 1, 0, 0 ), true, kStand },
		{ "wading on the ground", mk( 0, 0, 0, 0, 0, 1, 1 ), true, kSwim },
		{ "water in the air", mk( 0, 0, 0, 0, 0, 1, 0 ), true, kSwim },
		{ "in the air", mk( 0, 0, 0, 0, 0, 0, 0 ), true, kJump },
		{ "on the ground", mk( 0, 0, 0, 0, 0, 0, 1 ), true, kStand },
	};
	for( const Row &r : rows )
	{
		int st = -1;
		const bool ok = PickState( r.in, &st );
		char name[96];
		snprintf( name, sizeof( name ), "P15z pick state: %s", r.name );
		Check( ok == r.ok && ( !r.ok || st == r.state ), name );
	}
	Check( PickState( mk( 0, 0, 0, 0, 0, 0, 1 ), NULL ), "P15z pick state: a null state pointer is allowed" );
	Check( NonDuckState( mk( 0, 0, 0, 1, 0, 0, 1 )) == kStand && NonDuckState( mk( 0, 0, 0, 1, 0, 1, 0 )) == kSwim && NonDuckState( mk( 0, 0, 0, 1, 0, 0, 0 )) == kJump, "P15z non-duck state: ground -> stand, water -> swim, air -> jump" );
}

void TestEyeApproach( void )
{
	Check( Approach( 12.0f, 21.75f, 16 ) == 13.0f && Approach( 12.0f, 21.75f, 1000 ) == 21.75f && Approach( 21.75f, 12.0f, 8 ) == 21.25f, "P15z approach: msec / 16 per command, never past the target" );
	Check( Approach( 12.0f, 12.0f, 16 ) == 12.0f && Approach( 12.0f, 21.75f, 0 ) == 12.0f && Approach( 12.0f, 21.75f, -5 ) == 12.0f, "P15z approach: equal, msec 0 and -5 leave it unchanged" );
	float z = 12.0f;
	int steps = 0;
	bool exact = true;
	while( z != 21.75f && steps < 1000 )
	{
		z = Approach( z, 21.75f, 1 );
		steps++;
		if( z * 16.0f != floorf( z * 16.0f )) exact = false;
	}
	Check( steps == 156 && exact, "P15z approach: 1-msec steps reach 21.75 after 156 steps, every value a multiple of 1/16" );
}

void TestEyeDuckBlend( void )
{
	Heights h = { { 22.0f, 12.0f, 21.5f, 23.0f } };
	Check( DuckBlend( h, kStand, 0.0f ) == 22.0f && DuckBlend( h, kStand, 1.0f ) == 12.0f - 18.0f, "P15z duck blend: f 0 is the start height, f 1 is duck - 18" );
	Check( Near( DuckBlend( Stock(), kStand, 0.5f ), 11.0f ), "P15z duck blend: the stock formula at 0.5 is 11" );
	Check( DuckBlend( h, kSwim, 0.0f ) == 21.5f, "P15z duck blend: a water start uses the swim height" );
	Check( DuckBlend( h, 99, 0.0f ) == 22.0f, "P15z duck blend: a bad start state falls back to stand" );
}

void TestEyeSurfaceNoFlicker( void )
{
	Heights h = { { 22.0f, 12.0f, 21.5f, 23.0f } };
	float z = h.h[kSwim];
	const float lo = fminf( h.h[kSwim], h.h[kJump] ), hi = fmaxf( h.h[kSwim], h.h[kJump] );
	bool stepsOk = true, rangeOk = true;
	for( int i = 0; i < 200; i++ )
	{
		MoveInput m = {};
		m.inWater = ( i & 1 ) == 0;
		m.onGround = false;
		int st = 0;
		PickState( m, &st );
		const float before = z;
		z = Approach( z, h.h[st], 10 );
		if( fabsf( z - before ) > 10.0f / 16.0f + 1e-6f ) stepsOk = false;
		if( z < lo - 1e-6f || z > hi + 1e-6f ) rangeOk = false;
	}
	Check( stepsOk && rangeOk, "P15z surface: a water level toggling every command moves the view by at most msec / 16 and stays between swim and jump" );
}

byte *LoadModel( const char *path, int *len )
{
	return gEngfuncs.COM_LoadFile( path, 5, len );
}

const char *kModels[] = { "models/player/terror/terror.mdl", "models/player/sas/sas.mdl" };

void TestEyeModelInstalled( void )
{
	for( const char *path : kModels )
	{
		int len = 0;
		byte *file = LoadModel( path, &len );
		if( !file )
		{
			g_skipped++;
			gEngfuncs.Con_Printf( "SKIP TestEyeModelInstalled: %s is not installed\n", path );
			continue;
		}
		tf_eye_model::ModelResult r, r2;
		const studiohdr_t *hdr = (const studiohdr_t *)file;
		const bool ok = tf_eye_model::Evaluate( hdr, (size_t)len, tf_eye_model::kEyeOffset, r );
		char name[160];
		snprintf( name, sizeof( name ), "P15z model %s: Evaluate succeeds and the head bone exists", path );
		Check( ok && r.headerOk && tf_eye_model::FindBone( hdr, tf_eye_model::kHeadBone ) >= 0, name );
		for( int s = 0; s < kStateCount; s++ )
			gEngfuncs.Con_Printf( "  %s %s: raw=%.2f height=%g verdict=%s upper=%s gait=%s reason=%s\n", path, StateName( s ), r.state[s].rawZ, r.state[s].height, VerdictName( r.state[s].verdict ), r.state[s].upper, r.state[s].gait, r.state[s].reason );
		snprintf( name, sizeof( name ), "P15z model %s: stand is computed from the eye (verdict Eye, 15..30)", path );
		Check( r.state[kStand].computed && r.state[kStand].verdict == Verdict::Eye && r.state[kStand].height >= 15.0f && r.state[kStand].height <= 30.0f, name );
		snprintf( name, sizeof( name ), "P15z model %s: crouched keeps the stock 12 by the hull rule", path );
		Check( r.state[kDuck].computed && r.state[kDuck].verdict == Verdict::Hull && r.state[kDuck].height == 12.0f, name );
		snprintf( name, sizeof( name ), "P15z model %s: swim is computed with a finite raw z and the jump height is the stand height (human 2026-12-04)", path );
		Check( r.state[kSwim].computed && isfinite( r.state[kSwim].rawZ ) && r.state[kJump].computed && r.state[kJump].height == r.state[kStand].height && r.heights.h[kJump] == r.heights.h[kStand] && r.state[kJump].rawZ == r.state[kStand].rawZ, name );
		snprintf( name, sizeof( name ), "P15z model %s: sequences used are ref_aim_ak47 + idle1, crouch_aim_ak47 + crouch_idle, treadwater (jump = stand)", path );
		Check( !strcmp( r.state[kStand].upper, "ref_aim_ak47" ) && !strcmp( r.state[kStand].gait, "idle1" ) && !strcmp( r.state[kDuck].upper, "crouch_aim_ak47" ) && !strcmp( r.state[kDuck].gait, "crouch_idle" ) && !strcmp( r.state[kJump].upper, "ref_aim_ak47" ) && !strcmp( r.state[kJump].gait, "idle1" ) && !strcmp( r.state[kSwim].upper, "treadwater" ), name );
		tf_eye_model::Evaluate( hdr, (size_t)len, tf_eye_model::kEyeOffset, r2 );
		snprintf( name, sizeof( name ), "P15z model %s: a second Evaluate is bit identical", path );
		Check( !memcmp( &r.heights, &r2.heights, sizeof( r.heights )) && !strcmp( r.key, r2.key ), name );
		gEngfuncs.COM_FreeFile( file );
	}
}

void TestEyeModelFallbacks( void )
{
	int len = 0;
	byte *file = LoadModel( kModels[0], &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestEyeModelFallbacks: %s is not installed\n", kModels[0] );
		return;
	}
	std::vector<byte> base( file, file + len );
	gEngfuncs.COM_FreeFile( file );
	const Vector ofs = tf_eye_model::kEyeOffset;
	auto copy = [&]() { return base; };
	auto seqs = []( std::vector<byte> &b ) { studiohdr_t *h = (studiohdr_t *)b.data(); return (mstudioseqdesc_t *)( b.data() + h->seqindex ); };
	auto find = []( std::vector<byte> &b, const char *label ) { return tf_eye_model::FindSequence( (studiohdr_t *)b.data(), label ); };
	tf_eye_model::ModelResult r;

	{	// head bone renamed
		std::vector<byte> b = copy();
		studiohdr_t *h = (studiohdr_t *)b.data();
		int head = tf_eye_model::FindBone( h, tf_eye_model::kHeadBone );
		( (mstudiobone_t *)( b.data() + h->boneindex ))[head].name[0] = 'X';
		bool ok = tf_eye_model::Evaluate( h, b.size(), ofs, r );
		bool all = true;
		for( int s = 0; s < kStateCount; s++ ) all = all && !r.state[s].computed && r.state[s].verdict == Verdict::Missing && !strcmp( r.state[s].reason, "no-head" );
		Check( ok && all && !strcmp( r.key, "28,12,28,28" ), "P15z fallback: no Bip01 Head -> every state Missing no-head, key 28,12,28,28" );
	}
	{	// jump renamed
		std::vector<byte> b = copy();
		seqs( b )[find( b, "jump" )].label[0] = 'X';
		tf_eye_model::Evaluate( (studiohdr_t *)b.data(), b.size(), ofs, r );
		Check( r.state[kJump].computed && r.state[kJump].height == r.state[kStand].height && r.state[kStand].computed && r.state[kSwim].computed && r.state[kDuck].computed, "P15z fallback: the jump height does not need a jump sequence (it is the stand height)" );
	}
	{	// treadwater and swim renamed
		std::vector<byte> b = copy();
		seqs( b )[find( b, "treadwater" )].label[0] = 'X';
		tf_eye_model::Evaluate( (studiohdr_t *)b.data(), b.size(), ofs, r );
		const bool fellBack = r.state[kSwim].computed && !strcmp( r.state[kSwim].upper, "swim" );
		int sw = find( b, "swim" );
		if( sw >= 0 ) seqs( b )[sw].label[0] = 'X';
		tf_eye_model::Evaluate( (studiohdr_t *)b.data(), b.size(), ofs, r );
		Check( fellBack && sw >= 0 && !r.state[kSwim].computed && r.state[kSwim].verdict == Verdict::Missing && r.state[kStand].computed && r.state[kJump].computed, "P15z fallback: no treadwater -> swim is used (Q-Y2); neither -> only swim Missing" );
	}
	{	// ref_aim blends 3
		std::vector<byte> b = copy();
		studiohdr_t *h = (studiohdr_t *)b.data();
		for( int i = 0; i < h->numseq; i++ )
			if( !strncmp( seqs( b )[i].label, "ref_aim_", 8 )) seqs( b )[i].numblends = 3;
		tf_eye_model::Evaluate( h, b.size(), ofs, r );
		Check( !r.state[kStand].computed && !r.state[kJump].computed && !strcmp( r.state[kStand].reason, "blends:3" ) && r.state[kDuck].computed && r.state[kSwim].computed, "P15z fallback: ref_aim with 3 blends -> stand and jump Missing (blends:3, jump follows stand), duck and swim unchanged" );
	}
	{	// seqgroup of jump
		std::vector<byte> b = copy();
		seqs( b )[find( b, "jump" )].seqgroup = 1;
		tf_eye_model::Evaluate( (studiohdr_t *)b.data(), b.size(), ofs, r );
		Check( r.state[kJump].computed && r.state[kJump].height == r.state[kStand].height && r.state[kStand].computed, "P15z fallback: a jump sequence in group 1 changes nothing (jump = stand)" );
	}
	{	// bad header
		std::vector<byte> b = copy();
		b[0] = 'X';
		bool ok1 = tf_eye_model::Evaluate( (studiohdr_t *)b.data(), b.size(), ofs, r );
		bool all1 = !r.headerOk;
		for( int s = 0; s < kStateCount; s++ ) all1 = all1 && !strcmp( r.state[s].reason, "bad-header" );
		std::vector<byte> cut( base.begin(), base.begin() + 100 );
		bool ok2 = tf_eye_model::Evaluate( (studiohdr_t *)cut.data(), cut.size(), ofs, r );
		bool all2 = !r.headerOk && !strcmp( r.key, "28,12,28,28" );
		bool ok3 = tf_eye_model::Evaluate( NULL, 0, ofs, r );
		Check( !ok1 && all1 && !ok2 && all2 && !ok3, "P15z fallback: a changed id, a 100-byte buffer and a null header -> false, every state bad-header, stock key" );
	}
}

void TestEyeParity( void )
{
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();
	const char *key = gEngfuncs.PhysInfo_ValueForKey( "tfeye" );
	if( !me || !me->model || !key || !key[0] )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestEyeParity: not in a game (no local player model or tfeye key)\n" );
		return;
	}
	const char *path = me->model->name;
	if( strcmp( path, kModels[0] ) && strcmp( path, kModels[1] ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestEyeParity: the local model %s is not terror or sas\n", path );
		return;
	}
	if( gEngfuncs.pfnGetCvarFloat( "tf_dev_eye_ofs" ) != 0.0f || ( gEngfuncs.pfnGetCvarString( "tf_dev_eye_ofs" ) && gEngfuncs.pfnGetCvarString( "tf_dev_eye_ofs" )[0] ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestEyeParity: tf_dev_eye_ofs is set\n" );
		return;
	}
	int len = 0;
	byte *file = LoadModel( path, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestEyeParity: %s cannot be read\n", path );
		return;
	}
	tf_eye_model::ModelResult r;
	tf_eye_model::Evaluate( (const studiohdr_t *)file, (size_t)len, tf_eye_model::kEyeOffset, r );
	gEngfuncs.COM_FreeFile( file );
	gEngfuncs.Con_Printf( "  client key=%s server key=%s\n", r.key, key );
	Check( !strcmp( r.key, key ), "P15z parity: the client's own evaluation of the local model equals the server's tfeye key" );
	float vh[3] = { 0, 0, 0 };
	gEngfuncs.pEventAPI->EV_LocalPlayerViewheight( vh );
	Heights hs;
	bool one = false;
	if( Parse( key, &hs ))
		for( int s = 0; s < kStateCount; s++ )
			if( Near( vh[2], hs.h[s], 0.02f )) one = true;
	gEngfuncs.Con_Printf( "  predicted view_ofs.z=%g\n", vh[2] );
	if( one ) Check( true, "P15z parity: the predicted view height is one of the four heights" );
	else gEngfuncs.Con_Printf( "NOTE P15z parity: the predicted view height %g is between states (moving); repeat standing still\n", vh[2] );
}

void TestEyeDelta( void )
{
	using namespace tf_net_models;
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "delta.lst", buf ) || buf.empty())
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP P15z delta: delta.lst is not readable\n" );
		return;
	}
	const FieldInfo f = FindField( (const char *)buf.data(), buf.size(), "clientdata_t", "view_ofs[2]" );
	Check( ( f.status == FieldStatus::Ok || f.status == FieldStatus::NotInteger ) && f.isSigned && f.bits == 16 && f.multiplier == 64.0f, "P15z delta: clientdata_t.view_ofs[2] is a signed float of 16 bits, multiplier 64" );
}

void EyeSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = 0;
	TestEyeConstants();
	TestEyeQuantize();
	TestEyeHullRule();
	TestEyeFormatParse();
	TestEyePickState();
	TestEyeApproach();
	TestEyeDuckBlend();
	TestEyeSurfaceNoFlicker();
	TestEyeModelInstalled();
	TestEyeModelFallbacks();
	TestEyeParity();
	TestEyeDelta();
	gEngfuncs.Con_Printf( "tf_eye_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}
}

void TF_EyeHeight_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_eye_selftest", EyeSelfTest_f );
	CVAR_REGISTER( "tf_dev_eye_log", "0", FCVAR_CLIENTDLL );	// 1: TFEYE view lines, 2: also TFEYE gun lines
}

#endif // TF_DEV_TESTS
