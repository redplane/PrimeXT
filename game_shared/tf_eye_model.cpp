/*
tf_eye_model.cpp - Tactical Force P15z: the eye heights of a player model (see tf_eye_model.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "mathlib.h"
#include "const.h"
#include <studio.h>
#include "com_model.h"
#include "stringlib.h"
#include "bs_defs.h"
#include "tf_eye_model.h"
#include "tf_gait_mask.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace tf_eye_model
{
const Vector kEyeOffset( 3.0f, 3.0f, 0.0f );	// tuned on screenshots (P15z): ( 9, 3, 0 ) put the camera at the top of the head, ( 3, 3, 0 ) is at the eye slit of terror and sas
const char *const kAimExtensions[] = { "ak47", "carbine", "mp5", "onehanded" };
const int kAimExtensionCount = 4;
const char *const kStandGaitNames[] = { "idle1", "idle", "look_idle", NULL };
const char *const kDuckGaitNames[] = { "crouch_idle", NULL };
const char *const kJumpGaitNames[] = { "jump", NULL };
const char *const kSwimNames[] = { "treadwater", "swim", NULL };

static const int kIdent = ( 'T' << 24 ) | ( 'S' << 16 ) | ( 'D' << 8 ) | 'I';	// "IDST"

static bool InBuf( size_t size, long long off, long long len )
{
	return off >= 0 && len >= 0 && (unsigned long long)off + (unsigned long long)len <= (unsigned long long)size;
}

static const mstudiobone_t *Bones( const studiohdr_t *h ) { return (const mstudiobone_t *)((const byte *)h + h->boneindex); }
static const mstudioseqdesc_t *Seqs( const studiohdr_t *h ) { return (const mstudioseqdesc_t *)((const byte *)h + h->seqindex); }

static bool HeaderOk( const studiohdr_t *h, size_t size )
{
	if( !h || size < sizeof( studiohdr_t )) return false;
	if( h->ident != kIdent || h->version != 10 ) return false;
	if( h->length <= 0 || (size_t)h->length > size ) return false;
	if( h->numbones <= 0 || h->numbones > MAXSTUDIOBONES ) return false;
	if( !InBuf( size, h->boneindex, (long long)h->numbones * sizeof( mstudiobone_t ))) return false;
	if( h->numseq <= 0 || h->numseq > 4096 ) return false;
	if( !InBuf( size, h->seqindex, (long long)h->numseq * sizeof( mstudioseqdesc_t ))) return false;
	if( h->numseqgroups <= 0 || h->numseqgroups > 256 ) return false;
	if( !InBuf( size, h->seqgroupindex, (long long)h->numseqgroups * sizeof( mstudioseqgroup_t ))) return false;
	for( int i = 0; i < h->numbones; i++ )
		if( Bones( h )[i].parent >= i || Bones( h )[i].parent < -1 ) return false;	// parents come first
	return true;
}

int FindBone( const studiohdr_t *hdr, const char *name )
{
	if( !hdr || !name || hdr->numbones <= 0 ) return -1;
	for( int i = 0; i < hdr->numbones; i++ )
		if( !Q_stricmp( Bones( hdr )[i].name, name )) return i;
	return -1;
}

int FindSequence( const studiohdr_t *hdr, const char *label )
{
	if( !hdr || !label || hdr->numseq <= 0 ) return -1;
	for( int i = 0; i < hdr->numseq; i++ )
		if( !Q_stricmp( Seqs( hdr )[i].label, label )) return i;
	return -1;
}

static void SetReason( StateResult &r, const char *fmt, const char *a = NULL, int n = 0 )
{
	if( a ) snprintf( r.reason, sizeof( r.reason ), fmt, a );
	else snprintf( r.reason, sizeof( r.reason ), fmt, n );
}

static void CopyLabel( char *dst, int dstSize, const char *src )
{
	snprintf( dst, (size_t)dstSize, "%s", src ? src : "" );
}

// Checks that one sequence can be evaluated (blend count, sequence group 0, animation data inside the buffer)
static bool SeqUsable( const studiohdr_t *h, size_t size, int seq, StateResult &r )
{
	const mstudioseqdesc_t *sd = Seqs( h ) + seq;
	if( sd->numblends != 1 && sd->numblends != 2 && sd->numblends != 9 ) { SetReason( r, "blends:%d", NULL, sd->numblends ); return false; }
	if( sd->seqgroup != 0 ) { SetReason( r, "seqgroup" ); return false; }
	const mstudioseqgroup_t *sg = (const mstudioseqgroup_t *)((const byte *)h + h->seqgroupindex);
	long long len = (long long)sd->numblends * h->numbones * (long long)sizeof( mstudioanim_t );
	if( !InBuf( size, (long long)sg->data + sd->animindex, len )) { SetReason( r, "bad-anim" ); return false; }
	return true;
}

static CStudioBoneSetup &Setup( void )
{
	static CStudioBoneSetup setup;	// the matrix arrays are too large for the stack
	return setup;
}

// poses one sequence at cycle into pos / q (middle blend: pose parameters 0.5)
static void PoseSeq( CStudioBoneSetup &bs, studiohdr_t *h, int seq, float cycle, Vector pos[], Vector4D q[] )
{
	static float poseparams[MAXSTUDIOPOSEPARAM];
	for( int i = 0; i < MAXSTUDIOPOSEPARAM; i++ ) poseparams[i] = 0.5f;
	bs.SetStudioPointers( h, poseparams );
	bs.SetBoneControllers( NULL );
	bs.SetBoneWeights( NULL );
	bs.SetBoneMask( 0 );
	bs.InitPose( pos, q );
	bs.AccumulatePose( NULL, pos, q, seq, cycle, 1.0f );
}

static float CycleFor( const studiohdr_t *h, int seq, bool middle )
{
	const mstudioseqdesc_t *sd = Seqs( h ) + seq;
	if( !middle || sd->numframes <= 1 ) return 0.0f;
	return ( (float)(( sd->numframes - 1 ) / 2 ) + 0.001f ) / (float)( sd->numframes - 1 );
}

static int FindFirst( const studiohdr_t *h, const char *const *names )
{
	for( int i = 0; names[i]; i++ )
	{
		int s = FindSequence( h, names[i] );
		if( s >= 0 ) return s;
	}
	return -1;
}

static void NotComputed( StateResult &r, int state )
{
	r.computed = false;
	r.rawZ = NAN;
	r.height = tf_eye::ApplyHullRule( state, NAN, false, &r.verdict );
}

// upper = sequence for the whole body (or the upper body when gait >= 0), gait = overlay on the gait bones
static void EvalState( studiohdr_t *h, size_t size, int state, int headBone, const Vector &ofs, int upper, bool upperMiddle, int gait, bool gaitMiddle, StateResult &r )
{
	if( !SeqUsable( h, size, upper, r ) || ( gait >= 0 && !SeqUsable( h, size, gait, r )))
	{
		NotComputed( r, state );
		return;
	}
	CStudioBoneSetup &bs = Setup();
	static Vector pos[MAXSTUDIOBONES], pos2[MAXSTUDIOBONES];
	static Vector4D q[MAXSTUDIOBONES], q2[MAXSTUDIOBONES];
	static float w[MAXSTUDIOBONES];
	PoseSeq( bs, h, upper, CycleFor( h, upper, upperMiddle ), pos, q );
	if( gait >= 0 )
	{
		PoseSeq( bs, h, gait, CycleFor( h, gait, gaitMiddle ), pos2, q2 );
		tf_gait::BuildGaitWeights( Bones( h ), h->numbones, w, 1.0f );
		for( int i = 0; i < h->numbones; i++ )
			if( w[i] > 0.0f ) { pos[i] = pos2[i]; q[i] = q2[i]; }
	}
	static matrix3x4 world[MAXSTUDIOBONES];
	for( int i = 0; i <= headBone; i++ )
	{
		matrix3x4 local( pos[i], q[i] );
		int p = Bones( h )[i].parent;
		world[i] = p < 0 ? local : world[p].ConcatTransforms( local );
	}
	Vector eye = world[headBone].VectorTransform( ofs );
	r.computed = true;
	r.rawZ = eye.z;
	r.height = tf_eye::ApplyHullRule( state, eye.z, true, &r.verdict );
	r.reason[0] = '\0';
}

bool Evaluate( const studiohdr_t *hdr, size_t size, const Vector &eyeOffset, ModelResult &out )
{
	memset( &out, 0, sizeof( out ));
	out.heights = tf_eye::Stock();
	for( int s = 0; s < tf_eye::kStateCount; s++ ) NotComputed( out.state[s], s );

	if( !HeaderOk( hdr, size ))
	{
		for( int s = 0; s < tf_eye::kStateCount; s++ ) SetReason( out.state[s], "bad-header" );
		tf_eye::Format( out.heights, out.key, sizeof( out.key ));
		return false;
	}
	out.headerOk = true;
	studiohdr_t *h = const_cast<studiohdr_t *>( hdr );

	int head = FindBone( h, kHeadBone );
	if( head < 0 )
	{
		for( int s = 0; s < tf_eye::kStateCount; s++ ) SetReason( out.state[s], "no-head" );
		tf_eye::Format( out.heights, out.key, sizeof( out.key ));
		return true;
	}

	// the reference aim extension (D3)
	int standUpper = -1, duckUpper = -1;
	char label[48];
	for( int i = 0; i < kAimExtensionCount && standUpper < 0; i++ )
	{
		snprintf( label, sizeof( label ), "ref_aim_%s", kAimExtensions[i] );
		int a = FindSequence( h, label );
		if( a < 0 ) continue;
		standUpper = a;
		snprintf( out.aimExt, sizeof( out.aimExt ), "%s", kAimExtensions[i] );
		snprintf( label, sizeof( label ), "crouch_aim_%s", kAimExtensions[i] );
		duckUpper = FindSequence( h, label );
	}
	if( standUpper < 0 )	// first ref_aim_ / crouch_aim_ sequence
	{
		for( int i = 0; i < h->numseq && standUpper < 0; i++ )
			if( !Q_strnicmp( Seqs( h )[i].label, "ref_aim_", 8 ))
			{
				standUpper = i;
				snprintf( out.aimExt, sizeof( out.aimExt ), "%s", Seqs( h )[i].label + 8 );
				snprintf( label, sizeof( label ), "crouch_aim_%s", out.aimExt );
				duckUpper = FindSequence( h, label );
			}
	}
	if( duckUpper < 0 )
		for( int i = 0; i < h->numseq && duckUpper < 0; i++ )
			if( !Q_strnicmp( Seqs( h )[i].label, "crouch_aim_", 11 )) duckUpper = i;

	int standGait = FindFirst( h, kStandGaitNames );
	int duckGait = FindFirst( h, kDuckGaitNames );
	int jumpGait = FindFirst( h, kJumpGaitNames );
	int swim = FindFirst( h, kSwimNames );

	struct Req { int state; int upper, gait; bool upperMid, gaitMid; const char *noSeq; } req[tf_eye::kStateCount] =
	{
		{ tf_eye::kStand, standUpper, standGait, false, false, standUpper < 0 ? "ref_aim" : "idle1" },
		{ tf_eye::kDuck, duckUpper, duckGait, false, false, duckUpper < 0 ? "crouch_aim" : "crouch_idle" },
		{ tf_eye::kSwim, swim, -1, true, true, "treadwater" },
		{ tf_eye::kJump, standUpper, jumpGait, false, true, standUpper < 0 ? "ref_aim" : "jump" },
	};
	for( int s = 0; s < tf_eye::kStateCount; s++ )
	{
		StateResult &r = out.state[s];
		const Req &q = req[s];
		if( q.upper < 0 || ( s != tf_eye::kSwim && q.gait < 0 ))
		{
			SetReason( r, "no-seq:%s", q.noSeq );
			NotComputed( r, s );
			continue;
		}
		CopyLabel( r.upper, sizeof( r.upper ), Seqs( h )[q.upper].label );
		CopyLabel( r.gait, sizeof( r.gait ), q.gait >= 0 ? Seqs( h )[q.gait].label : "" );
		EvalState( h, size, s, head, eyeOffset, q.upper, q.upperMid, q.gait, q.gaitMid, r );
		out.heights.h[s] = r.height;
	}
	for( int s = 0; s < tf_eye::kStateCount; s++ ) out.heights.h[s] = out.state[s].height;
	tf_eye::Format( out.heights, out.key, sizeof( out.key ));
	return true;
}
}
