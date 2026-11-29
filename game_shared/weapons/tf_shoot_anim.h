/*
tf_shoot_anim.h - Tactical Force P12i: the length of a view-model shoot animation, read from the model
A non-looping view-model sequence is shown at frame ( t * fps ) clamped to numframes - 1, so it has played to its last frame at
( numframes - 1 ) / fps. Both DLLs read the same file with the same arithmetic.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "studio.h"

namespace tf_shoot_anim
{
constexpr float FrameLength( int numframes, float fps ) { return ( numframes - 1 ) / fps; }	// for the fallback constants
constexpr float kTimerStep = 0.001f;	// the weapon timers' network resolution (delta.lst x1000)

// Length of sequence `seq`. numframes <= 1 -> 0. Returns -1 ("unknown") for a null header, a wrong ident, seq < 0 or >= numseq, or fps <= 0.
inline float SequenceLength( const studiohdr_t *hdr, int seq )
{
	if( !hdr || hdr->ident != IDSTUDIOHEADER || seq < 0 || seq >= hdr->numseq || hdr->seqindex <= 0 )
		return -1.0f;
	// GoldSrc v10 sequence descriptions are 176 bytes: fps at 32 and numframes at 56, the same layout as mstudioseqdesc_t
	const mstudioseqdesc_t *desc = (const mstudioseqdesc_t *)( (const char *)hdr + hdr->seqindex ) + seq;
	if( desc->fps <= 0.0f )
		return -1.0f;
	if( desc->numframes <= 1 )
		return 0.0f;
	return FrameLength( desc->numframes, desc->fps );
}
static_assert( sizeof( mstudioseqdesc_t ) == 176, "P12i: a v10 sequence description is 176 bytes" );
}
