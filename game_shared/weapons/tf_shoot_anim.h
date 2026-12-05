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
// P15af: the frames per second of sequence `seq`; -1 for a null header, a wrong ident, seq < 0 or >= numseq, or fps <= 0
inline float SequenceFps( const studiohdr_t *hdr, int seq )
{
	if( !hdr || hdr->ident != IDSTUDIOHEADER || seq < 0 || seq >= hdr->numseq || hdr->seqindex <= 0 )
		return -1.0f;
	const mstudioseqdesc_t *desc = (const mstudioseqdesc_t *)( (const char *)hdr + hdr->seqindex ) + seq;
	return desc->fps > 0.0f ? desc->fps : -1.0f;
}
static_assert( sizeof( mstudioseqdesc_t ) == 176, "P12i: a v10 sequence description is 176 bytes" );

constexpr int kNoSequence = -1;

inline char LowerAscii( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

// P14i: the index of the sequence labelled `label` (case-insensitive, exact), kNoSequence for a null header, a wrong ident, a null label or no match
inline int FindSequenceByLabel( const studiohdr_t *hdr, const char *label )
{
	if( !hdr || !label || hdr->ident != IDSTUDIOHEADER || hdr->numseq <= 0 || hdr->seqindex <= 0 )
		return kNoSequence;
	const mstudioseqdesc_t *desc = (const mstudioseqdesc_t *)( (const char *)hdr + hdr->seqindex );
	for( int i = 0; i < hdr->numseq; i++ )
	{
		const char *a = desc[i].label;
		const char *b = label;
		while( *a && *b && LowerAscii( *a ) == LowerAscii( *b ))
		{
			a++;
			b++;
		}
		if( !*a && !*b )
			return i;
	}
	return kNoSequence;
}

// P14i: the model's last-shot sequence by name; the first name of the list that exists wins. kNoSequence when the model has none.
inline int FindLastShotSequence( const studiohdr_t *hdr )
{
	static const char *const kNames[] = { "shoot_empty", "shootempty", "shoot_last", "shootlast", "fire_empty", "fire_last", "lastshot", "shoot_lastround" };
	for( const char *name : kNames )
	{
		const int seq = FindSequenceByLabel( hdr, name );
		if( seq >= 0 )
			return seq;
	}
	return kNoSequence;
}

// P14i: the animation of a shot: the last-shot sequence on the round that empties the magazine (when the weapon has one), else the normal pick
constexpr int ChooseShootAnim( bool lastShot, int lastShotAnim, int normalAnim ) { return ( lastShot && lastShotAnim >= 0 ) ? lastShotAnim : normalAnim; }
}
