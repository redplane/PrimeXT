/*
tf_drawn_pose.cpp - Tactical Force P15ct.9: see tf_drawn_pose.h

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
#include "matrix.h"
#include "tf_gait_mask.h"
#include "tf_drawn_pose.h"
#include <string.h>
#include <math.h>

namespace tf_drawn_pose
{
static const mstudioseqdesc_t *Seqs( const studiohdr_t *h ) { return (const mstudioseqdesc_t *)( (const byte *)h + h->seqindex ); }

bool Supported( const studiohdr_t *hdr, int sequence, int gaitSequence )
{
	if( !hdr || hdr->numbones <= 0 || hdr->numbones > MAXSTUDIOBONES || hdr->numseq <= 0 || hdr->seqindex <= 0 || hdr->boneindex <= 0 )
		return false;
	if( sequence < 0 || sequence >= hdr->numseq || gaitSequence < 0 || gaitSequence >= hdr->numseq )
		return false;
	const mstudioseqdesc_t *sd = Seqs( hdr );
	if( sd[sequence].seqgroup != 0 || ( gaitSequence > 0 && sd[gaitSequence].seqgroup != 0 ))
		return false;
	if( hdr->studiohdr2index > 0 && hdr->studiohdr2index < hdr->length )
	{
		const studiohdr2_t *h2 = (const studiohdr2_t *)( (const byte *)hdr + hdr->studiohdr2index );
		if( h2->numikchains > 0 )
			return false;
	}
	for( int i = 0; i < hdr->numseq; i++ )
		if( FBitSet( sd[i].flags, STUDIO_AUTOPLAY ))
			return false;
	if( FBitSet( hdr->flags, STUDIO_HAS_BONEINFO ))
	{
		const mstudiobone_t *bn = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
		for( int i = 0; i < hdr->numbones; i++ )
			if( FBitSet( bn[i].flags, BONE_JIGGLE_PROCEDURAL ))
				return false;
	}
	return true;
}

bool Build( const studiohdr_t *hdr, CStudioBoneSetup &bs, const Inputs &in, matrix3x4 *world, int maxBones )
{
	if( !Supported( hdr, in.sequence, in.gaitSequence ) || !world || maxBones < hdr->numbones )
		return false;
	studiohdr_t *h = (studiohdr_t *)hdr;
	static Vector pos[MAXSTUDIOBONES];	// the arrays are large; the game is single threaded
	static Vector4D q[MAXSTUDIOBONES];
	static float poseParams[MAXSTUDIOPOSEPARAM];
	static float gaitWeights[MAXSTUDIOBONES], blendWeights[MAXSTUDIOBONES];
	float adj[MAXSTUDIOCONTROLLERS];
	memcpy( poseParams, in.poseParams, sizeof( poseParams ));
	memset( adj, 0, sizeof( adj ));
	bs.SetStudioPointers( h, poseParams );
	bs.SetBoneControllers( NULL );
	bs.SetBoneWeights( NULL );
	bs.SetBoneMask( 0 );
	byte ctrl[MAXSTUDIOCONTROLLERS];
	for( int i = 0; i < MAXSTUDIOCONTROLLERS; i++ )
		ctrl[i] = i < 4 ? in.controllers[i] : 127;
	bs.InitPose( pos, q );
	bs.CalcBoneAdj( adj, ctrl, 0 );	// r_studio_compatible 1: the controllers adjust the animation values (sets the bone controllers to adj)
	bs.AccumulatePose( NULL, pos, q, in.sequence, in.cycle, 1.0f );
	const mstudiobone_t *bones = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	const bool hasGait = in.gaitSequence != 0;
	tf_gait::BuildGaitWeights( bones, hdr->numbones, gaitWeights, 1.0f );
	if( hasGait )
	{
		bs.SetBoneWeights( gaitWeights );
		bs.AccumulatePose( NULL, pos, q, in.gaitSequence, in.gaitCycle, 1.0f );
		bs.SetBoneWeights( NULL );
	}
	for( int i = 0; i < in.blendCount && i < kMaxBlends; i++ )
	{
		const SeqBlend &b = in.blends[i];
		if( b.sequence < 0 || b.sequence >= hdr->numseq || b.weight <= 0.0f )
			continue;
		if( tf_gait::BlendWeights( b.gaitSeq, hasGait, gaitWeights, hdr->numbones, blendWeights ))
			bs.SetBoneWeights( blendWeights );
		bs.AccumulatePose( NULL, pos, q, b.sequence, b.cycle, b.weight );
		bs.SetBoneWeights( NULL );
	}
	float angles[3] = { 0.0f, in.angles[1], in.angles[2] };	// don't rotate clients, only aim
	const matrix3x4 root( Vector( in.origin[0], in.origin[1], in.origin[2] ), Vector( angles[0], angles[1], angles[2] ), 1.0f );
	for( int i = 0; i < hdr->numbones; i++ )
	{
		const matrix3x4 local( pos[i], q[i] );
		world[i] = bones[i].parent < 0 ? root.ConcatTransforms( local ) : world[bones[i].parent].ConcatTransforms( local );
	}
	bs.SetBoneControllers( NULL );
	return true;
}

Reach ComputeReach( const studiohdr_t *hdr, CStudioBoneSetup &bs )
{
	Reach r = { 0.0f, 0.0f, 0.0f };
	if( !hdr || hdr->numhitboxes <= 0 || hdr->hitboxindex <= 0 || !Supported( hdr, 0, 0 ))
		return r;
	static matrix3x4 world[MAXSTUDIOBONES];
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	const mstudioseqdesc_t *sd = Seqs( hdr );
	Inputs in;
	memset( &in, 0, sizeof( in ));
	static float defaults[MAXSTUDIOPOSEPARAM];
	studiohdr_t *h = (studiohdr_t *)hdr;
	bs.SetStudioPointers( h, defaults );
	bs.CalcDefaultPoseParameters( defaults );
	memcpy( in.poseParams, defaults, sizeof( in.poseParams ));
	for( int k = 0; k < 4; k++ ) in.controllers[k] = 127;
	const bool noPose = bs.CountPoseParameters() == 0;
	const int corners[5][2] = { { 0, 0 }, { 255, 0 }, { 0, 255 }, { 255, 255 }, { 128, 128 } };
	float maxH2 = 0.0f, zMin = 0.0f, zMax = 0.0f;
	for( int s = 0; s < hdr->numseq; s++ )
	{
		if( sd[s].seqgroup != 0 )
			continue;
		const int ncorner = sd[s].numblends > 1 ? 5 : 1;
		for( int c = 0; c < ncorner; c++ )
			for( int fr = 0; fr < 8; fr++ )
			{
				if( noPose )
				{
					in.poseParams[0] = corners[c][0] / 255.0f;
					in.poseParams[1] = corners[c][1] / 255.0f;
				}
				else
				{
					const float lo = c == 0 ? 0.0f : ( c == 1 ? 1.0f : 0.5f );
					for( int p = 0; p < 12; p++ ) in.poseParams[p] = lo;
				}
				in.sequence = s;
				in.cycle = fr / 8.0f;
				in.gaitSequence = 0;
				if( Build( hdr, bs, in, world, MAXSTUDIOBONES ))
				{
					for( int i = 0; i < hdr->numhitboxes; i++ )
					{
						if( hb[i].bone < 0 || hb[i].bone >= hdr->numbones )
							continue;
						for( int k = 0; k < 8; k++ )
						{
							const Vector p( ( k & 1 ) ? hb[i].bbmax[0] : hb[i].bbmin[0], ( k & 2 ) ? hb[i].bbmax[1] : hb[i].bbmin[1], ( k & 4 ) ? hb[i].bbmax[2] : hb[i].bbmin[2] );
							const Vector w = world[hb[i].bone].VectorTransform( p );
							const float h2 = w.x * w.x + w.y * w.y;
							if( h2 > maxH2 ) maxH2 = h2;
							if( w.z < zMin ) zMin = w.z;
							if( w.z > zMax ) zMax = w.z;
						}
					}
				}
			}
	}
	r.horizontal = sqrtf( maxH2 ) + 2.0f;
	r.zMin = zMin - 2.0f;
	r.zMax = zMax + 2.0f;
	return r;
}
}
