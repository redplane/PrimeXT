/*
tf_overhead_draw.h - Tactical Force P15cu.1: the two painters the overhead teammate tags (P15ca.20) and the hostage health bar (P15cu.1) share
HeadClear: one point trace from the camera to a head point (the world and brush entities block, glass and players do not).
DrawBar: a bar with a 1 px dark outline and a dark empty part, filled in the given colour for percent of its width.
Include after hud.h, event_api.h, pmtrace.h and tf_name_tags.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_overhead_draw
{
static inline bool HeadClear( const Vector &eye, const Vector &head )
{
	pmtrace_t tr;
	memset( &tr, 0, sizeof( tr ));
	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( const_cast<float *>( &eye.x ), const_cast<float *>( &head.x ), PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &tr );
	gEngfuncs.pEventAPI->EV_PopPMStates();
	return tr.fraction >= 1.0f && !tr.startsolid && !tr.allsolid;
}

static inline void DrawBar( int x, int y, int w, int h, int percent, int r, int g, int b )
{
	// pfnFillRGBABlend: alpha blended (the plain FillRGBA adds, so a dark part would vanish and a colour would wash out on a bright wall)
	gEngfuncs.pfnFillRGBABlend( x - 1, y - 1, w + 2, h + 2, 0, 0, 0, 200 );	// the dark outline
	gEngfuncs.pfnFillRGBABlend( x, y, w, h, 28, 28, 28, 230 );	// the dark empty part
	const int f = tf_name_tags::FilledPx( percent, w );
	if( f > 0 ) gEngfuncs.pfnFillRGBABlend( x, y, f, h, r, g, b, 255 );
}
}
