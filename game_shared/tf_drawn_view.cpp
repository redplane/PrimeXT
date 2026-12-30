/*
tf_drawn_view.cpp - Tactical Force P15ct.9: see tf_drawn_view.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_drawn_view.h"
#include <string.h>
#include <math.h>

namespace tf_drawn_view
{
namespace
{
float Bound( float lo, float v, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

float LoopLerp( float t, float from, float to )	// mathlib LoopingLerp
{
	if( fabsf( to - from ) >= 0.5f )
	{
		if( from < to ) from += 1.0f;
		else to += 1.0f;
	}
	float s = to * t + from * ( 1.0f - t );
	s = s - (int)s;
	if( s < 0.0f ) s += 1.0f;
	return s;
}

const SeqInfo *Seq( const ModelInfo &m, int s ) { return ( s >= 0 && s < m.numSeq ) ? &m.seqs[s] : nullptr; }

float ShortestYaw( float a, float b, float t )	// a -> b the short way
{
	float d = fmodf( b - a, 360.0f );
	if( d > 180.0f ) d -= 360.0f;
	if( d < -180.0f ) d += 360.0f;
	return a + d * t;
}

void SetPoseParams( const ModelInfo &m, const Received &cur, const Received &prev, float dadt, float *pp )
{
	if( !m.hasPoseParams )
	{
		pp[0] = ( cur.blending[0] * dadt + prev.blending[0] * ( 1.0f - dadt )) / 255.0f;
		pp[1] = ( cur.blending[1] * dadt + prev.blending[1] * ( 1.0f - dadt )) / 255.0f;
	}
	else
		for( int i = 0; i < 12; i++ )
			pp[i] = cur.poseParams[i] * dadt + prev.poseParams[i] * ( 1.0f - dadt );
}

void SetControllers( const ModelInfo &m, const Received &cur, const Received &prev, float dadt, unsigned char *out )
{
	for( int c = 0; c < m.numCtrls; c++ )
	{
		const int i = m.ctrls[c].index, j = m.ctrls[c].j;
		if( i < 0 || i > 3 )
			continue;
		float value;
		if( m.ctrls[c].rloop )
		{
			if( abs( (int)cur.controller[i] - (int)prev.controller[i] ) > 128 )
			{
				const int jj = j & 3;	// the renderer indexes the controller with the table position here (a quirk kept: the same value for the usual j == i)
				const int a = ( cur.controller[jj] + 128 ) % 256;
				const int b = ( prev.controller[jj] + 128 ) % 256;
				value = ( a * dadt ) + ( b * ( 1.0f - dadt )) - 128;
			}
			else
				value = cur.controller[i] * dadt + prev.controller[i] * ( 1.0f - dadt );
		}
		else
			value = cur.controller[i] * dadt + prev.controller[i] * ( 1.0f - dadt );
		const float r = floorf( value + 0.5f );
		out[i] = (unsigned char)Bound( 0.0f, r, 255.0f );
	}
}
}

float EstimateFrame( const Received &cur, const SeqInfo &s, double clientTime )
{
	const int numframes = s.maxFrame;
	double dfdt = 0.0, f = 0.0;
	if( clientTime >= cur.animtime )
		dfdt = ( clientTime - cur.animtime ) * cur.framerate * s.fps;
	if( numframes > 1 )
		f = ( cur.frame * numframes ) / 256.0;
	f += dfdt;
	if( s.looping )
	{
		if( numframes > 1 )
			f -= (int)( f / numframes ) * numframes;
		if( f < 0.0 )
			f += numframes;
	}
	else
	{
		if( f >= numframes )
			f = numframes;
		if( f < 0.0 )
			f = 0.0;
	}
	return (float)f;
}

float Interpolant( const Received &cur, const Received *prev, double clientTime )
{
	double dadt = 1.0;
	const double interval = 0.1;
	const float prevAnim = prev ? prev->animtime : cur.animtime;
	if( cur.animtime >= prevAnim + 0.01f )
	{
		dadt = ( clientTime - cur.animtime ) / interval;
		dadt = dadt < 0.0 ? 0.0 : ( dadt > 2.0 ? 2.0 : dadt );
	}
	return (float)dadt;
}

float EstimateGaitFrame( const Received &cur, float prevDistinctGaitFrame, const SeqInfo &g, float dadt )
{
	double f;
	const int numframes = g.maxFrame;
	if( numframes > 1 )
	{
		const float normCurr = cur.gaitFrame / (float)numframes;
		const float normPrev = prevDistinctGaitFrame / (float)numframes;
		f = LoopLerp( dadt, normPrev, normCurr ) * numframes;
	}
	else
		f = 0.0;
	if( g.looping )
	{
		if( numframes > 1 )
			f -= (int)( f / numframes ) * numframes;
		if( f < 0.0 )
			f += numframes;
	}
	else
	{
		if( f >= numframes - 1.001 )
			f = numframes - 1.001;
		if( f < 0.0 )
			f = 0.0;
	}
	return (float)f;
}

float SplineWeight( double now, double blendTime, float fade )
{
	if( fade <= 0.0f )
		fade = 0.2f;
	if( blendTime <= 0.0 || blendTime + fade <= now )
		return 0.0f;
	float s = 1.0f - (float)( now - blendTime ) / fade;
	if( s > 0.0f && s <= 1.0f )
		return 3.0f * s * s - 2.0f * s * s * s;
	if( s > 1.0f )
		return 1.0f;
	return 0.0f;
}

bool FromCurrent( const Received &now, const ModelInfo &m, tf_drawn_pose::Inputs &out )
{
	memset( &out, 0, sizeof( out ));
	const SeqInfo *u = Seq( m, now.sequence );
	if( !u )
		return false;
	// the Now context: dadt 1, so the frame is what the server holds (the animtime of a state is the time of its frame)
	float f = now.frame * ( u->maxFrame > 1 ? u->maxFrame : 0 ) / 256.0f;
	if( u->maxFrame <= 1 )
		f = 0.0f;
	out.sequence = now.sequence;
	out.cycle = u->maxFrame > 0 ? Bound( 0.0f, f / u->maxFrame, 1.0f ) : 0.0f;
	SetPoseParams( m, now, now, 1.0f, out.poseParams );
	SetControllers( m, now, now, 1.0f, out.controllers );
	const SeqInfo *g = Seq( m, now.gaitSequence );
	out.gaitSequence = ( g && now.gaitSequence > 0 ) ? now.gaitSequence : 0;
	if( out.gaitSequence )
	{
		float gc = g->maxFrame > 0 ? now.gaitFrame / g->maxFrame : 0.0f;
		out.gaitCycle = Bound( 0.0f, gc, 1.0f );
	}
	out.blendCount = 0;
	for( int k = 0; k < 3; k++ ) { out.origin[k] = now.origin[k]; out.angles[k] = now.angles[k]; }
	out.angles[0] = 0.0f;
	return true;
}

bool Reconstruct( const Received *r, int n, double clientTime, double rootTime, const ModelInfo &m, tf_drawn_pose::Inputs &out )
{
	memset( &out, 0, sizeof( out ));
	if( !r || n <= 0 )
		return false;
	const Received &cur = r[n - 1];
	const Received &prev = n >= 2 ? r[n - 2] : cur;
	const SeqInfo *u = Seq( m, cur.sequence );
	if( !u )
		return false;
	const float dadt = Interpolant( cur, n >= 2 ? &prev : nullptr, clientTime );
	const float f = EstimateFrame( cur, *u, clientTime );
	out.sequence = cur.sequence;
	out.cycle = u->maxFrame > 0 ? f / u->maxFrame : 0.0f;
	SetPoseParams( m, cur, prev, dadt, out.poseParams );
	SetControllers( m, cur, prev, dadt, out.controllers );

	// the gait layer: the previous DISTINCT gait frame the renderer saw
	const SeqInfo *g = Seq( m, cur.gaitSequence );
	out.gaitSequence = ( g && cur.gaitSequence > 0 ) ? cur.gaitSequence : 0;
	if( out.gaitSequence )
	{
		float prevGait = cur.gaitFrame;
		for( int i = n - 2; i >= 0; i-- )
			if( fabsf( r[i].gaitFrame - cur.gaitFrame ) > 0.001f ) { prevGait = r[i].gaitFrame; break; }
		const float gf = EstimateGaitFrame( cur, prevGait, *g, dadt );
		out.gaitCycle = g->maxFrame > 0 ? gf / g->maxFrame : 0.0f;
	}

	// the cross-fades: every upper / gait sequence change among the received states, newest last
	struct Fade { int seq; float cycle; float fade; double time; bool gait; };
	Fade fades[tf_drawn_pose::kMaxBlends];
	int nf = 0;
	for( int i = 1; i < n; i++ )
	{
		const Received &a = r[i - 1], &b = r[i];
		if( b.noInterp )
			continue;
		auto add = [&]( int oldSeq, int newSeq, float oldCycle, bool gait )
		{
			const SeqInfo *so = Seq( m, oldSeq ), *sn = Seq( m, newSeq );
			if( !so || !sn || oldSeq == newSeq || sn->snap )
				return;
			Fade fd;
			fd.seq = oldSeq;
			fd.cycle = oldCycle;
			float fo = so->fadeOut / 100.0f, fi = sn->fadeIn / 100.0f;
			fd.fade = fo < fi ? fo : fi;
			if( fd.fade <= 0.0f )
				fd.fade = 0.2f;
			fd.time = b.time;
			fd.gait = gait;
			if( nf == tf_drawn_pose::kMaxBlends )	// the ring keeps the newest
			{
				memmove( &fades[0], &fades[1], sizeof( Fade ) * ( nf - 1 ));
				nf--;
			}
			fades[nf++] = fd;
		};
		if( a.sequence != b.sequence )
		{
			const SeqInfo *so = Seq( m, a.sequence );
			const float of = so ? EstimateFrame( a, *so, b.time ) : 0.0f;
			add( a.sequence, b.sequence, ( so && so->maxFrame > 0 ) ? of / so->maxFrame : 0.0f, false );
		}
		if( a.gaitSequence != b.gaitSequence )
		{
			const SeqInfo *sg = Seq( m, a.gaitSequence );
			add( a.gaitSequence, b.gaitSequence, ( sg && sg->maxFrame > 0 ) ? Bound( 0.0f, a.gaitFrame / sg->maxFrame, 1.0f ) : 0.0f, true );
		}
	}
	for( int i = 0; i < nf; i++ )
	{
		const float w = SplineWeight( clientTime, fades[i].time, fades[i].fade );
		if( w <= 0.0f )
			continue;
		tf_drawn_pose::SeqBlend &b = out.blends[out.blendCount++];
		b.sequence = fades[i].seq;
		b.cycle = fades[i].cycle;
		b.weight = w;
		b.gaitSeq = fades[i].gait;
	}

	// the root (CL_ComputePlayerOrigin / CL_PureOrigin): the client keeps a position history of the states whose animtime advanced by more than 1 ms and interpolates it, on the animtime axis, at
	// cl.time - cl_interp (rootTime); the newest two updates extrapolate up to 1.2 of their span. Origin and yaw (pitch is zeroed by the renderer for a player) come from it.
	const Received *hist[128];
	int nh = 0;
	for( int i = 0; i < n && nh < 128; i++ )
	{
		if( r[i].noInterp )
			nh = 0;	// a teleport / snap state resets the history (CL_ResetPositions): the older states are forgotten
		if( i == 0 || nh == 0 || (int)( r[i].animtime * 1000.0f ) - (int)( r[i - 1].animtime * 1000.0f ) > 1 )
			hist[nh++] = &r[i];
	}
	if( nh == 0 )
		hist[nh++] = &r[n - 1];
	const Received *p0 = hist[nh - 1], *p1 = nh >= 2 ? hist[nh - 2] : hist[nh - 1];
	for( int i = nh - 2; i >= 0; i-- )
		if( rootTime > hist[i]->animtime )
		{
			p1 = hist[i];
			p0 = hist[i + 1];
			break;
		}
	float frac = 1.0f;
	if( p0->animtime != p1->animtime && p0 != p1 )
		frac = (float)( ( rootTime - p1->animtime ) / ( p0->animtime - p1->animtime ));
	if( p0 == p1 )
		frac = 1.0f;
	frac = Bound( 0.0f, frac, 1.2f );
	for( int k = 0; k < 3; k++ )
		out.origin[k] = p1->origin[k] + frac * ( p0->origin[k] - p1->origin[k] );
	out.angles[0] = 0.0f;
	out.angles[1] = ShortestYaw( p1->angles[1], p0->angles[1], frac );
	out.angles[2] = 0.0f;
	return true;
}
}
