/*
tf_view_frame.cpp - the view model drawn at a frame the weapon code chooses (see tf_view_frame.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include <math.h>
#include "tf_view_frame.h"

namespace
{
struct Note
{
	bool active = false;
	float frame = 0.0f;
	int numFrames = 0;
	double time = -1000.0;
} g_note;
bool g_applied = false;	// the previous frame was held
}

float tf_view_frame::CurstateFrame( float frame, int numFrames )
{
	if( numFrames < 2 )
		return 0.0f;
	if( frame < 0.0f )
		frame = 0.0f;
	if( frame > (float)( numFrames - 1 ))
		frame = (float)( numFrames - 1 );
	float f = frame * 256.0f / (float)( numFrames - 1 );
	return f > 255.99f ? 255.99f : f;
}

void TF_NoteViewFrameOverride( bool active, float frame, int numFrames )
{
	g_note.active = active;
	g_note.frame = frame;
	g_note.numFrames = numFrames;
	g_note.time = gEngfuncs.GetClientTime();
}

void TF_ApplyViewFrameOverride( cl_entity_t *view )
{
	if( !view )
		return;
	const bool hold = g_note.active && g_note.numFrames >= 2 && fabs( gEngfuncs.GetClientTime() - g_note.time ) < tf_view_frame::kMaxNoteAge;
	if( hold )
	{
		view->curstate.frame = tf_view_frame::CurstateFrame( g_note.frame, g_note.numFrames );
		view->curstate.framerate = 0.0f;
		g_applied = true;
#ifdef TF_DEV_TESTS
		static double s_next = 0.0;
		if( gEngfuncs.pfnGetCvarFloat( "tf_view_tilt_debug" ) >= 1.0f && gEngfuncs.GetClientTime() >= s_next )
		{
			s_next = gEngfuncs.GetClientTime() + 0.05;
			gEngfuncs.Con_Printf( "TFViewFrame hold frame=%.2f of %d curstate.frame=%.2f seq=%d\n", g_note.frame, g_note.numFrames, view->curstate.frame, view->curstate.sequence );
		}
#endif
	}
	else if( g_applied )
	{
		view->curstate.framerate = 1.0f;	// the engine animates it again
		g_applied = false;
	}
}
