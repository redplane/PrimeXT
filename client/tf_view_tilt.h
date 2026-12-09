/*
tf_view_tilt.h - view model camera tilt (Tactical Force P15r)

A v_ model may carry a camera bone, "target_view" (also accepted: "view_target"), a root bone that rests at the model origin looking
along the model forward (the QC adds three helper attachments on it: the eye, 10 units forward and 10 units up). While the view model
plays a draw, reload, holster (or a grenade's pullpin or throw) sequence, the rendered first-person view turns by that bone's rotation relative to the model root, so
the player looks through the animated camera. Only the rendered view turns: the aim (cl_viewangles), the crosshair and the view
model's own placement are unchanged. A v_ model without the bone does not tilt. When the tilt sequence ends (or the bone is no longer
seen) the tilt fades back to none over kFadeOutTime instead of snapping.

The renderer captures the bone (StudioCalcAttachments, view model only); r_view.cpp applies it after the punch angle.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "mathlib.h"
#include "matrix.h"
#include "studio.h"
#include "stringlib.h"
#include <string.h>

namespace tf_view_tilt
{
constexpr float kFadeOutTime = 0.15f;	// seconds from the last captured tilt back to none

inline bool IsCameraBoneName( const char *name )
{
	return name && ( !Q_stricmp( name, "target_view" ) || !Q_stricmp( name, "view_target" ));
}

// the camera bone's index, or -1 when the model has none
inline int FindCameraBone( const studiohdr_t *hdr )
{
	if( !hdr || hdr->numbones <= 0 )
		return -1;
	const mstudiobone_t *bones = (const mstudiobone_t *)((const byte *)hdr + hdr->boneindex );
	for( int i = 0; i < hdr->numbones; i++ )
	{
		if( IsCameraBoneName( bones[i].name ))
			return i;
	}
	return -1;
}

// the sequences that tilt the view: draw, draw_initial, draw_empty, reload, reload_empty, holster, holster_empty (by name prefix), the grenade set's pullpin and throw (P15ac) and the knife's stab_start and stab_release (P15as.2: the stab prefix; the reverse of a cancelled stab is stab_start)
inline bool IsTiltSequenceLabel( const char *label )
{
	return label && ( !Q_strnicmp( label, "draw", 4 ) || !Q_strnicmp( label, "reload", 6 ) || !Q_strnicmp( label, "holster", 7 ) || !Q_strnicmp( label, "pullpin", 7 ) || !Q_strnicmp( label, "throw", 5 ) || !Q_strnicmp( label, "stab", 4 ));
}

inline bool IsTiltSequence( const studiohdr_t *hdr, int sequence )
{
	if( !hdr || sequence < 0 || sequence >= hdr->numseq )
		return false;
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)((const byte *)hdr + hdr->seqindex ) + sequence;
	return IsTiltSequenceLabel( seq->label );
}

inline Vector4D Identity( void ) { return Vector4D( 0.0f, 0.0f, 0.0f, 1.0f ); }

// the bone's rotation in the model root's frame (x forward, y left, z up), as a quaternion. Scale in either matrix is removed.
inline Vector4D RelativeRotation( const matrix3x4 &root, const matrix3x4 &bone )
{
	matrix3x4 r = root;
	for( int i = 0; i < 3; i++ )
		r.mat[i] = Vector( r.mat[i] ).Normalize();
	Vector f = r.VectorIRotate( bone.GetForward()).Normalize();
	Vector u = r.VectorIRotate( bone.GetUp()).Normalize();
	Vector l = CrossProduct( u, f ).Normalize();	// right-handed: left = up x forward
	u = CrossProduct( f, l );
	matrix3x4 m( g_vecZero, g_vecZero );
	m.SetForward( f );
	m.SetRight( l );
	m.SetUp( u );
	return m.GetQuaternion();
}

// the view angles turned by the tilt, the tilt taken in the view's own frame
inline Vector ApplyTilt( const Vector &viewangles, const Vector4D &tilt )
{
	matrix3x4 view( g_vecZero, viewangles );
	matrix3x4 out = view.ConcatTransforms( matrix3x4( g_vecZero, tilt ));
	return out.GetAngles();
}

// holds the tilt applied to the view: follows a fresh tilt-sequence capture at once, fades back to none otherwise
struct Fader
{
	Vector4D last = Identity();	// the last captured tilt
	float weight = 0.0f;	// 1 = all of last, 0 = none

	Vector4D Step( bool haveCapture, const Vector4D &captured, float frametime )
	{
		if( haveCapture )
		{
			last = captured;
			weight = 1.0f;
			return last;
		}
		if( frametime > 0.0f )
			weight -= frametime / kFadeOutTime;
		if( weight <= 0.0f )
		{
			weight = 0.0f;
			return Identity();
		}
		Vector4D out;
		QuaternionSlerp( Identity(), last, weight, out );
		return out;
	}
};
}
